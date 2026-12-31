/*
 * Phoenix-RTOS
 *
 * libmtd unit tests - read cache
 *
 * Copyright 2026 Phoenix Systems
 * Author: Marek Bialowas
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include <unity_fixture.h>

#include <mtd/mtdcache.h>

#include <sys/minmax.h>

#define PAGE_LEN    512U
#define ERASE_LEN   (8U * PAGE_LEN)
#define PART_LEN    (16U * ERASE_LEN)
#define FLASH_LEN   (2U * PART_LEN)
#define FLASH_PAGES (FLASH_LEN / PAGE_LEN)

#define CACHE_PAGES   32U
#define THREADS_CNT   4U
#define THREADS_PAGES 24U


/* Flash device with two partitions, the operations take a lock as the drivers do */
static struct {
	unsigned char mem[FLASH_LEN];
	int status[FLASH_PAGES]; /* Result of reading the page */
	int failWrite;           /* Page which fails to be written, after a part of it is changed */
	unsigned int reads;      /* Pages read from the flash */
	bool readWhileChanged;   /* Somebody reads the first block just before it is written or erased */
	pthread_mutex_t lock;
} flash;


static struct {
	storage_t strg;
	storage_dev_t dev;
	storage_mtd_t mtd;
} devs[3];


static storage_t *const root = &devs[0].strg;
static storage_t *const part1 = &devs[1].strg;
static storage_t *const part2 = &devs[2].strg;

static unsigned char buff[8U * PAGE_LEN];
static unsigned char data[8U * PAGE_LEN];


static int flash_read(storage_t *strg, off_t offs, void *buf, size_t len, size_t *retlen)
{
	int ret = EOK;

	(void)strg;
	*retlen = 0;
	pthread_mutex_lock(&flash.lock);
	while (*retlen < len) {
		size_t pos = (size_t)offs + *retlen;
		size_t chunk = min(len - *retlen, PAGE_LEN - pos % PAGE_LEN);
		int status = flash.status[pos / PAGE_LEN];

		flash.reads++;
		if (status == -EIO) {
			ret = status;
			break;
		}
		if (status != EOK) {
			ret = status;
		}
		memcpy((unsigned char *)buf + *retlen, flash.mem + pos, chunk);
		*retlen += chunk;
	}
	pthread_mutex_unlock(&flash.lock);

	return ret;
}


static void flash_concurrentRead(void)
{
	unsigned char tmp[PAGE_LEN];
	size_t retlen;

	for (size_t offs = 0; flash.readWhileChanged && (offs < ERASE_LEN); offs += PAGE_LEN) {
		part1->dev->mtd->ops->read(part1, (off_t)offs, tmp, PAGE_LEN, &retlen);
	}
}


static int flash_write(storage_t *strg, off_t offs, const void *buf, size_t len, size_t *retlen)
{
	int ret = EOK;

	(void)strg;
	flash_concurrentRead();
	*retlen = 0;
	pthread_mutex_lock(&flash.lock);
	while ((ret == EOK) && (*retlen < len)) {
		size_t pos = (size_t)offs + *retlen;

		if ((int)(pos / PAGE_LEN) == flash.failWrite) {
			memcpy(flash.mem + pos, (const unsigned char *)buf + *retlen, PAGE_LEN / 2U);
			ret = -EIO;
		}
		else {
			size_t chunk = min(len - *retlen, PAGE_LEN);

			memcpy(flash.mem + pos, (const unsigned char *)buf + *retlen, chunk);
			*retlen += chunk;
		}
	}
	pthread_mutex_unlock(&flash.lock);

	return ret;
}


static int flash_erase(storage_t *strg, off_t offs, size_t size)
{
	(void)strg;
	flash_concurrentRead();
	pthread_mutex_lock(&flash.lock);
	/* As NOR does: the address selects a block */
	memset(flash.mem + (offs - offs % (off_t)ERASE_LEN), 0xff, size);
	pthread_mutex_unlock(&flash.lock);

	return (int)(size / ERASE_LEN);
}


static int flash_blockMarkBad(storage_t *strg, off_t offs)
{
	(void)strg;
	flash.mem[offs] = 0;

	return EOK;
}


static int flash_blockIsBad(storage_t *strg, off_t offs)
{
	(void)strg;

	return (flash.mem[offs] == 0) ? 1 : 0;
}


static const storage_mtdops_t flashOps = {
	.read = flash_read,
	.write = flash_write,
	.erase = flash_erase,
	.block_markBad = flash_blockMarkBad,
	.block_isBad = flash_blockIsBad,
};


static void test_addDev(size_t idx, off_t start, size_t size)
{
	memset(&devs[idx], 0, sizeof(devs[idx]));
	devs[idx].mtd.ops = &flashOps;
	devs[idx].mtd.writesz = PAGE_LEN;
	devs[idx].mtd.erasesz = ERASE_LEN;
	devs[idx].dev.mtd = &devs[idx].mtd;
	devs[idx].strg.dev = &devs[idx].dev;
	devs[idx].strg.start = start;
	devs[idx].strg.size = size;
}


/* Reads through the operations of the device and compares the data with the flash */
static void test_read(storage_t *strg, off_t offs, size_t len, int expRet, size_t expLen)
{
	size_t retlen = 0;

	memset(buff, 0xa5, sizeof(buff));
	TEST_ASSERT_EQUAL_INT(expRet, strg->dev->mtd->ops->read(strg, offs, buff, len, &retlen));
	TEST_ASSERT_EQUAL_size_t(expLen, retlen);
	if (expLen > 0U) {
		TEST_ASSERT_EQUAL_MEMORY(flash.mem + offs, buff, expLen);
	}
}


TEST_GROUP(test_mtdcache);


TEST_SETUP(test_mtdcache)
{
	for (size_t i = 0; i < FLASH_LEN; ++i) {
		flash.mem[i] = (unsigned char)(i * 7U + i / PAGE_LEN + 1U);
	}
	memset(flash.status, 0, sizeof(flash.status));
	flash.failWrite = -1;
	flash.reads = 0;
	flash.readWhileChanged = false;
	pthread_mutex_init(&flash.lock, NULL);
	memset(data, 0x3c, sizeof(data));

	test_addDev(0, 0, FLASH_LEN);
	test_addDev(1, 0, PART_LEN);
	test_addDev(2, PART_LEN, PART_LEN);
	part1->next = part2;
	part1->prev = part2;
	part2->next = part1;
	part2->prev = part1;
	root->parts = part1;

	TEST_ASSERT_EQUAL_INT(EOK, mtdcache_init(root, PAGE_LEN, CACHE_PAGES));
}


TEST_TEAR_DOWN(test_mtdcache)
{
	mtdcache_done(root);
	for (size_t i = 0; i < 3U; ++i) {
		TEST_ASSERT_EQUAL_PTR(&flashOps, devs[i].mtd.ops);
	}
	pthread_mutex_destroy(&flash.lock);
}


TEST(test_mtdcache, init_badArguments)
{
	mtdcache_done(root);

	TEST_ASSERT_EQUAL_INT(-EINVAL, mtdcache_init(root, PAGE_LEN, 3));
	TEST_ASSERT_EQUAL_INT(-EINVAL, mtdcache_init(root, 0, CACHE_PAGES));
	TEST_ASSERT_EQUAL_INT(-EINVAL, mtdcache_init(root, PAGE_LEN / 2U, CACHE_PAGES));
	TEST_ASSERT_EQUAL_INT(-EINVAL, mtdcache_init(root, 3U * PAGE_LEN, CACHE_PAGES));
	root->dev->mtd->writesz = 0;
	TEST_ASSERT_EQUAL_INT(-EINVAL, mtdcache_init(root, PAGE_LEN, CACHE_PAGES));
	root->dev->mtd->writesz = PAGE_LEN;

	TEST_ASSERT_EQUAL_PTR(&flashOps, root->dev->mtd->ops);
}


TEST(test_mtdcache, init_twice)
{
	TEST_ASSERT_EQUAL_INT(-EBUSY, mtdcache_init(root, PAGE_LEN, CACHE_PAGES));
	test_read(root, 0, PAGE_LEN, EOK, PAGE_LEN);
}


TEST(test_mtdcache, withoutCache_doNothing)
{
	mtdcache_done(root);
	mtdcache_invalidate(part1, 0, PAGE_LEN);
	mtdcache_done(root);
	test_read(part1, 0, PAGE_LEN, EOK, PAGE_LEN);
}


TEST(test_mtdcache, init_otherOperationsAreKept)
{
	TEST_ASSERT_EQUAL_PTR(flash_blockIsBad, part2->dev->mtd->ops->block_isBad);
	TEST_ASSERT_NULL(part2->dev->mtd->ops->meta_read);
}


TEST(test_mtdcache, read_pagesAreCached)
{
	/* Unaligned, over 4 pages */
	test_read(part1, 100, 3U * PAGE_LEN, EOK, 3U * PAGE_LEN);
	TEST_ASSERT_EQUAL_UINT(4, flash.reads);
	test_read(part1, 0, 4U * PAGE_LEN, EOK, 4U * PAGE_LEN);
	TEST_ASSERT_EQUAL_UINT(4, flash.reads);
}


TEST(test_mtdcache, read_cacheIsSharedByPartitions)
{
	test_read(part2, PART_LEN + PAGE_LEN, PAGE_LEN, EOK, PAGE_LEN);
	test_read(root, PART_LEN + PAGE_LEN, PAGE_LEN, EOK, PAGE_LEN);
	TEST_ASSERT_EQUAL_UINT(1, flash.reads);
}


TEST(test_mtdcache, read_bitflipsAreReportedEachTime)
{
	static const int statuses[] = { -EUCLEAN, -EBADMSG };

	for (size_t i = 0; i < sizeof(statuses) / sizeof(statuses[0]); ++i) {
		flash.status[2] = statuses[i];
		for (int j = 0; j < 3; ++j) {
			test_read(part1, 0, 4U * PAGE_LEN, statuses[i], 4U * PAGE_LEN);
		}
	}

	/* The page is not in the cache */
	flash.status[2] = EOK;
	flash.reads = 0;
	test_read(part1, 2U * PAGE_LEN, PAGE_LEN, EOK, PAGE_LEN);
	TEST_ASSERT_EQUAL_UINT(1, flash.reads);
}


TEST(test_mtdcache, read_errorReturnsPagesBeforeIt)
{
	flash.status[2] = -EIO;
	test_read(part1, 0, 4U * PAGE_LEN, -EIO, 2U * PAGE_LEN);
	flash.status[2] = EOK;
	test_read(part1, 0, 4U * PAGE_LEN, EOK, 4U * PAGE_LEN);
}


TEST(test_mtdcache, write_nextReadIsFromFlash)
{
	size_t retlen;

	test_read(root, 0, 4U * PAGE_LEN, EOK, 4U * PAGE_LEN);
	TEST_ASSERT_EQUAL_INT(EOK, part1->dev->mtd->ops->write(part1, PAGE_LEN, data, 2U * PAGE_LEN, &retlen));
	TEST_ASSERT_EQUAL_size_t(2U * PAGE_LEN, retlen);

	/* So a read-back checks what is on the flash */
	flash.reads = 0;
	test_read(root, 0, 4U * PAGE_LEN, EOK, 4U * PAGE_LEN);
	TEST_ASSERT_EQUAL_UINT(2, flash.reads);
}


TEST(test_mtdcache, write_failed)
{
	size_t retlen;

	test_read(part1, 0, 4U * PAGE_LEN, EOK, 4U * PAGE_LEN);
	flash.failWrite = 2;
	TEST_ASSERT_EQUAL_INT(-EIO, part1->dev->mtd->ops->write(part1, PAGE_LEN, data, 3U * PAGE_LEN, &retlen));
	TEST_ASSERT_EQUAL_size_t(PAGE_LEN, retlen);
	test_read(part1, 0, 4U * PAGE_LEN, EOK, 4U * PAGE_LEN);
}


TEST(test_mtdcache, erase)
{
	test_read(part2, PART_LEN, 8U * PAGE_LEN, EOK, 8U * PAGE_LEN);
	TEST_ASSERT_EQUAL_INT(1, root->dev->mtd->ops->erase(root, PART_LEN, ERASE_LEN));
	test_read(part2, PART_LEN, 8U * PAGE_LEN, EOK, 8U * PAGE_LEN);
}


/* A page read while it is being changed must not stay in the cache */
TEST(test_mtdcache, change_concurrentReadIsDropped)
{
	size_t retlen;

	flash.readWhileChanged = true;
	TEST_ASSERT_EQUAL_INT(EOK, root->dev->mtd->ops->write(root, PAGE_LEN, data, PAGE_LEN, &retlen));
	test_read(part1, 0, 4U * PAGE_LEN, EOK, 4U * PAGE_LEN);
	TEST_ASSERT_EQUAL_INT(1, root->dev->mtd->ops->erase(root, 0, ERASE_LEN));
	test_read(part1, 0, 4U * PAGE_LEN, EOK, 4U * PAGE_LEN);
}


TEST(test_mtdcache, blockMarkBad)
{
	test_read(part1, ERASE_LEN, PAGE_LEN, EOK, PAGE_LEN);
	TEST_ASSERT_EQUAL_INT(EOK, part1->dev->mtd->ops->block_markBad(part1, ERASE_LEN));
	test_read(part1, ERASE_LEN, PAGE_LEN, EOK, PAGE_LEN);
}


/* E.g. a raw write devctl of the driver */
TEST(test_mtdcache, invalidate_flashChangedWithoutOperations)
{
	test_read(part1, 0, 4U * PAGE_LEN, EOK, 4U * PAGE_LEN);
	memcpy(flash.mem + PAGE_LEN, data, PAGE_LEN);
	mtdcache_invalidate(part1, PAGE_LEN, PAGE_LEN);

	flash.reads = 0;
	test_read(root, 0, 4U * PAGE_LEN, EOK, 4U * PAGE_LEN);
	TEST_ASSERT_EQUAL_UINT(1, flash.reads);
}


/* NOR is written by bytes, the line size is chosen by the driver */
static void test_initNor(size_t lineLen)
{
	mtdcache_done(root);
	for (size_t i = 0; i < 3U; ++i) {
		devs[i].mtd.type = mtd_norFlash;
		devs[i].mtd.writesz = 1;
	}
	TEST_ASSERT_EQUAL_INT(EOK, mtdcache_init(root, lineLen, CACHE_PAGES));
}


TEST(test_mtdcache, nor_smallWriteDropsItsLine)
{
	const size_t lineLen = PAGE_LEN / 2U;
	size_t retlen;

	test_initNor(lineLen);

	test_read(part1, 10, 3U * lineLen, EOK, 3U * lineLen);
	TEST_ASSERT_EQUAL_UINT(4, flash.reads);
	test_read(root, 0, 4U * lineLen, EOK, 4U * lineLen);
	TEST_ASSERT_EQUAL_UINT(4, flash.reads);

	TEST_ASSERT_EQUAL_INT(EOK, part1->dev->mtd->ops->write(part1, lineLen + 5, data, 3, &retlen));
	TEST_ASSERT_EQUAL_size_t(3, retlen);
	test_read(root, 0, 4U * lineLen, EOK, 4U * lineLen);
	TEST_ASSERT_EQUAL_UINT(5, flash.reads);
}


TEST(test_mtdcache, nor_unalignedEraseDropsWholeBlock)
{
	test_initNor(PAGE_LEN);

	test_read(part1, 0, 8U * PAGE_LEN, EOK, 8U * PAGE_LEN);
	TEST_ASSERT_EQUAL_INT(1, part1->dev->mtd->ops->erase(part1, 3U * PAGE_LEN + 5U, ERASE_LEN));
	test_read(root, 0, 8U * PAGE_LEN, EOK, 8U * PAGE_LEN);
}


static struct {
	bool stop;
	unsigned int torn;
} threads;


/* Each page is filled with one value, so a mixture of the old and the new content is visible */
static void *test_readerThread(void *arg)
{
	unsigned char page[2U * PAGE_LEN];
	unsigned int seed = (unsigned int)(uintptr_t)arg;
	size_t retlen;

	while (!__atomic_load_n(&threads.stop, __ATOMIC_RELAXED)) {
		off_t offs = (off_t)((unsigned int)rand_r(&seed) % (THREADS_PAGES - 1U)) * PAGE_LEN;

		part1->dev->mtd->ops->read(part1, offs, page, sizeof(page), &retlen);
		for (size_t i = 0; i < sizeof(page); ++i) {
			if (page[i] != page[i - i % PAGE_LEN]) {
				__atomic_add_fetch(&threads.torn, 1, __ATOMIC_RELAXED);
				break;
			}
		}
	}

	return NULL;
}


TEST(test_mtdcache, threads_writerReadsItsData)
{
	pthread_t tids[THREADS_CNT];
	size_t retlen;

	for (size_t i = 0; i < THREADS_PAGES; ++i) {
		memset(flash.mem + i * PAGE_LEN, (int)i, PAGE_LEN);
	}
	threads.stop = false;
	threads.torn = 0;
	for (size_t i = 0; i < THREADS_CNT; ++i) {
		TEST_ASSERT_EQUAL_INT(0, pthread_create(&tids[i], NULL, test_readerThread, (void *)(uintptr_t)(i + 1U)));
	}

	bool stale = false;
	for (unsigned int i = 0; (i < 1000U) && !stale; ++i) {
		off_t offs = (off_t)(i % THREADS_PAGES) * PAGE_LEN;

		memset(data, (int)i, PAGE_LEN);
		root->dev->mtd->ops->write(root, offs, data, PAGE_LEN, &retlen);
		part1->dev->mtd->ops->read(part1, offs, buff, PAGE_LEN, &retlen);
		stale = (memcmp(data, buff, PAGE_LEN) != 0);
	}

	__atomic_store_n(&threads.stop, true, __ATOMIC_RELAXED);
	for (size_t i = 0; i < THREADS_CNT; ++i) {
		pthread_join(tids[i], NULL);
	}
	TEST_ASSERT_FALSE(stale);
	TEST_ASSERT_EQUAL_UINT(0, threads.torn);
}


TEST_GROUP_RUNNER(test_mtdcache)
{
	RUN_TEST_CASE(test_mtdcache, init_badArguments);
	RUN_TEST_CASE(test_mtdcache, init_twice);
	RUN_TEST_CASE(test_mtdcache, withoutCache_doNothing);
	RUN_TEST_CASE(test_mtdcache, init_otherOperationsAreKept);
	RUN_TEST_CASE(test_mtdcache, read_pagesAreCached);
	RUN_TEST_CASE(test_mtdcache, read_cacheIsSharedByPartitions);
	RUN_TEST_CASE(test_mtdcache, read_bitflipsAreReportedEachTime);
	RUN_TEST_CASE(test_mtdcache, read_errorReturnsPagesBeforeIt);
	RUN_TEST_CASE(test_mtdcache, write_nextReadIsFromFlash);
	RUN_TEST_CASE(test_mtdcache, write_failed);
	RUN_TEST_CASE(test_mtdcache, erase);
	RUN_TEST_CASE(test_mtdcache, change_concurrentReadIsDropped);
	RUN_TEST_CASE(test_mtdcache, blockMarkBad);
	RUN_TEST_CASE(test_mtdcache, invalidate_flashChangedWithoutOperations);
	RUN_TEST_CASE(test_mtdcache, nor_smallWriteDropsItsLine);
	RUN_TEST_CASE(test_mtdcache, nor_unalignedEraseDropsWholeBlock);
	RUN_TEST_CASE(test_mtdcache, threads_writerReadsItsData);
}


static void runner(void)
{
	RUN_TEST_GROUP(test_mtdcache);
}


int main(int argc, char *argv[])
{
	return (UnityMain(argc, (const char **)argv, runner) == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
