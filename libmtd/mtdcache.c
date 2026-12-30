/*
 * Phoenix-RTOS
 *
 * Page read cache for NAND flash MTD devices
 *
 * Copyright 2026 Phoenix Systems
 * Author: Marek Bialowas
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <errno.h>
#include <stdlib.h>
#include <sys/minmax.h>

#include <cache.h>

#include "include/mtd/mtdcache.h"

#define CACHE_WAYS 4U /* Lines per set in libcache */


typedef struct cache_devCtx_s {
	storage_mtdops_t ops;          /* Operations seen by the users of the device, has to be the first field */
	const storage_mtdops_t *flash; /* Operations of the driver */
	storage_t *strg;               /* Device used to fill the cache */
	cachectx_t *cache;
} mtdcache_t;


static int mtdcache_read(storage_t *strg, off_t offs, void *data, size_t len, size_t *retlen);


/* Returns NULL if the device has no cache */
static mtdcache_t *mtdcache_get(storage_t *strg)
{
	const storage_mtdops_t *ops = strg->dev->mtd->ops;

	return (ops->read == mtdcache_read) ? (mtdcache_t *)ops : NULL;
}


static ssize_t mtdcache_fill(uint64_t offs, void *buff, size_t count, cache_devCtx_t *mc)
{
	size_t retlen = 0;
	int err = mc->flash->read(mc->strg, (off_t)offs, buff, count, &retlen);

	/* Any other status (also -EUCLEAN with correct data) has to reach the reader each time */
	return ((err == EOK) && (retlen == count)) ? (ssize_t)count : -EIO;
}


static int mtdcache_read(storage_t *strg, off_t offs, void *data, size_t len, size_t *retlen)
{
	mtdcache_t *mc = mtdcache_get(strg);
	const size_t pagesz = strg->dev->mtd->writesz;
	size_t done = 0, rest = 0;
	int err = EOK;

	/* Page by page: libcache is locked while it reads the flash, a long request must not keep the others out */
	while (done < len) {
		size_t chunk = min(len - done, pagesz - (size_t)((offs + (off_t)done) % pagesz));
		if (cache_read(mc->cache, (uint64_t)offs + done, (char *)data + done, chunk) != (ssize_t)chunk) {
			break;
		}
		done += chunk;
	}

	if (done < len) {
		/* Error or bitflips, the driver returns the exact status */
		err = mc->flash->read(strg, offs + (off_t)done, (char *)data + done, len - done, &rest);
	}
	*retlen = done + rest;

	return err;
}


static int mtdcache_write(storage_t *strg, off_t offs, const void *data, size_t len, size_t *retlen)
{
	int err = mtdcache_get(strg)->flash->write(strg, offs, data, len, retlen);

	mtdcache_invalidate(strg, offs, len);

	return err;
}


static int mtdcache_erase(storage_t *strg, off_t offs, size_t size)
{
	int err = mtdcache_get(strg)->flash->erase(strg, offs, size);

	mtdcache_invalidate(strg, offs, size);

	return err;
}


static int mtdcache_blockMarkBad(storage_t *strg, off_t offs)
{
	int err = mtdcache_get(strg)->flash->block_markBad(strg, offs);

	mtdcache_invalidate(strg, offs, strg->dev->mtd->erasesz);

	return err;
}


void mtdcache_invalidate(storage_t *strg, off_t offs, size_t size)
{
	mtdcache_t *mc = mtdcache_get(strg);

	if (mc != NULL) {
		(void)cache_invalidate(mc->cache, (uint64_t)offs, (uint64_t)offs + size);
	}
}


static void mtdcache_setOps(storage_t *strg, const storage_mtdops_t *ops)
{
	storage_t *part = strg->parts;

	strg->dev->mtd->ops = ops;
	if (part != NULL) {
		do {
			part->dev->mtd->ops = ops;
			part = part->next;
		} while (part != strg->parts);
	}
}


void mtdcache_done(storage_t *strg)
{
	mtdcache_t *mc = mtdcache_get(strg);

	if (mc != NULL) {
		mtdcache_setOps(strg, mc->flash);
		(void)cache_deinit(mc->cache);
		free(mc);
	}
}


int mtdcache_init(storage_t *strg, size_t npages)
{
	storage_mtd_t *mtd = strg->dev->mtd;
	cache_ops_t ops = { .readCb = mtdcache_fill };
	size_t nsets = 1;
	mtdcache_t *mc;

	/* The page size is the line size, which has to be a power of two */
	if ((npages < CACHE_WAYS) || (mtd->type != mtd_nandFlash) || (mtd->ops->read == NULL) ||
			(mtd->writesz == 0U) || ((mtd->writesz & (mtd->writesz - 1U)) != 0U)) {
		return -EINVAL;
	}

	if (mtdcache_get(strg) != NULL) {
		return -EBUSY;
	}

	mc = malloc(sizeof(*mc));
	if (mc == NULL) {
		return -ENOMEM;
	}

	/* libcache needs a power of two number of sets */
	while (nsets * 2U <= npages / CACHE_WAYS) {
		nsets *= 2U;
	}

	ops.ctx = mc;
	mc->cache = cache_init(strg->size, mtd->writesz, nsets * CACHE_WAYS, &ops);
	if (mc->cache == NULL) {
		free(mc);
		return -ENOMEM;
	}

	mc->strg = strg;
	mc->flash = mtd->ops;
	mc->ops = *mtd->ops;
	mc->ops.read = mtdcache_read;
	mc->ops.write = (mtd->ops->write != NULL) ? mtdcache_write : NULL;
	mc->ops.erase = (mtd->ops->erase != NULL) ? mtdcache_erase : NULL;
	mc->ops.block_markBad = (mtd->ops->block_markBad != NULL) ? mtdcache_blockMarkBad : NULL;

	mtdcache_setOps(strg, &mc->ops);

	return EOK;
}
