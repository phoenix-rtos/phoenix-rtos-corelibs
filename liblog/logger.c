/*
 * Phoenix-RTOS
 *
 * Logging library
 *
 * Copyright 2026 Phoenix Systems
 * Author: Mikolaj Matalowski
 *
 * %LICENSE%
 */


#include "logger.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <errno.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>

#include <sys/threads.h>
#include <sys/time.h>

#define LOGGER_THREAD_PRIO       2
#define LOGGER_THREAD_STACK_SIZE _PAGE_SIZE

#define LOGGER_MAX_MSG_LEN   512
#define LOGGER_MAX_CALLBACKS 4

#define ANON_FD        -1
#define PAGE_MASK      (_PAGE_SIZE - 1ul)
#define PAGE_ROUND(sz) (sz & ~(PAGE_MASK))

/* Queue entry: [u32 len][text], padded so headers stay aligned; len != 0 marks it committed */
#define LOGGER_HDR      sizeof(uint32_t)
#define LOGGER_PAD(len) (((len) + LOGGER_HDR - 1) & ~(LOGGER_HDR - 1))

struct logger_stats_t {
	size_t file_dump_failures;
};

struct _logger_ctx_t {
	time_t delay_milis;
	handle_t dump_thread, lock, cond;
	volatile bool logger_exit;

	logger_write_callback_t callbacks[LOGGER_MAX_CALLBACKS];
	void *callback_data[LOGGER_MAX_CALLBACKS];
	size_t callback_count;

	size_t len, dropped_logs;
	volatile ssize_t wr_ptr, rd_ptr;
	char *queue;
};


static size_t logger_alloc_mirrored_buffer(size_t size, void **out_buf)
{
	if (size < _PAGE_SIZE) {
		LOG_ERR("Buffer has to be at least page size");
		return 0;
	}
	if (NULL == out_buf) {
		LOG_ERR("No buffer to allocate to");
		return 0;
	}

	size = PAGE_ROUND(size);
	void *buffer = mmap(NULL, size * 2, PROT_READ | PROT_WRITE,
			MAP_ANONYMOUS | MAP_PRIVATE, ANON_FD, (off_t)0ul);

	if (MAP_FAILED == buffer) {
		LOG_ERR("Failed to mmap buffer");
		return 0;
	}

	/*
	 mmap will first unmap provided virtual address and after
	 that map it again to physical memory we already have.
	 Mirror page by page: the buffer need not be physically contiguous.
	*/
	for (size_t off = 0; off < size; off += _PAGE_SIZE) {
		void *tmp = mmap((void *)((uintptr_t)buffer + size + off), _PAGE_SIZE, PROT_READ | PROT_WRITE,
				MAP_FIXED | MAP_PRIVATE | MAP_ANON | MAP_PHYSMEM, ANON_FD,
				va2pa((void *)((uintptr_t)buffer + off)));

		if (MAP_FAILED == tmp) {
			LOG_ERR("Failed to mirror mapping");
			munmap(buffer, size * 2);
			return 0;
		}
	}

	*out_buf = buffer;
	LOG_INFO("Allocated queue %p", (void *)*out_buf);
	return size;
}

static void logger_unmap_mirrored_buffer(logger_ctx_t ctx)
{
	/* Unmap mirror */
	munmap((void *)((uintptr_t)ctx->queue + ctx->len), ctx->len);
	/* Unmap buffer */
	munmap(ctx->queue, ctx->len);
}

static void logger_dump(logger_ctx_t ctx)
{
	uint32_t len;
	size_t i, size;
	char *entry;

	/* Writers commit out of order: stop at the first entry not written yet */
	while ((len = __atomic_load_n((uint32_t *)(ctx->queue + ctx->rd_ptr), __ATOMIC_ACQUIRE)) != 0) {
		entry = ctx->queue + ctx->rd_ptr;
		for (i = 0; i < ctx->callback_count; i++) {
			ctx->callbacks[i](ctx, entry + LOGGER_HDR, len, ctx->callback_data[i]);
		}

		/* Future headers may land anywhere in here, they must read 0 until committed */
		size = LOGGER_HDR + LOGGER_PAD(len);
		memset(entry, 0, size);
		__atomic_store_n(&ctx->rd_ptr, (ctx->rd_ptr + size) % ctx->len, __ATOMIC_RELEASE);
	}
}

static void logger_thread(void *arg)
{
	logger_ctx_t ctx = (logger_ctx_t)arg;
	int ret;

	*(volatile int *)&ctx->dump_thread = gettid();
	mutexLock(ctx->lock);

	do {
		/* Flush periodically, on exit make sure to flush */
		if ((ret = condWait(ctx->cond, ctx->lock, ctx->delay_milis * 1000)) < 0) {
			if (ret != -ETIME) {
				LOG_ERR("Logger thread failed (err=%d)", ret);
				break;
			}
		}
		logger_dump(ctx);
	} while (!ctx->logger_exit);
	mutexUnlock(ctx->lock);

	LOG_INFO("Logger thread exit");

	endthread();
}


logger_ctx_t logger_init(struct logger_options_t *options)
{
	if (NULL == options)
		return NULL;

	logger_ctx_t ctx = calloc(1, sizeof(*ctx));
	if (NULL == ctx)
		return NULL;

	ctx->len = logger_alloc_mirrored_buffer(options->queue_size, (void **)&ctx->queue);
	if (0 == ctx->len) {
		free(ctx);
		return NULL;
	}
	ctx->wr_ptr = ctx->rd_ptr = 0;
	ctx->delay_milis = options->delay_milis;

	void *logger_thread_stack = malloc(LOGGER_THREAD_STACK_SIZE);
	if (NULL == logger_thread_stack) {
		logger_unmap_mirrored_buffer(ctx);
		free(ctx);
		return NULL;
	}

	if (mutexCreate(&ctx->lock) < 0)
		LOG_ERR("Failed to create mutex");
	if (condCreate(&ctx->cond) < 0)
		LOG_ERR("Failed to create cond");

	beginthread(logger_thread, LOGGER_THREAD_PRIO,
			(void *)logger_thread_stack, LOGGER_THREAD_STACK_SIZE, ctx);

	return ctx;
}

void logger_exit(logger_ctx_t ctx)
{
	ctx->logger_exit = true;

	LOG_INFO("Waiting for thread to finish (tid=%d)", ctx->dump_thread);
	condSignal(ctx->cond);
	threadJoin(ctx->dump_thread, 0);

	LOG_INFO("Trying to unmap (mirror=%p), (queue=%p), (size=%lu)",
			(void *)((uintptr_t)ctx->queue + ctx->len),
			(void *)ctx->queue,
			ctx->len);
	logger_unmap_mirrored_buffer(ctx);
	LOG_INFO("Cleared resources");
}

int logger_push_callback(logger_ctx_t ctx, logger_write_callback_t callback, void *data)
{
	if (LOGGER_MAX_CALLBACKS == ctx->callback_count)
		return -ENOMEM;
	ctx->callbacks[ctx->callback_count] = callback;
	ctx->callback_data[ctx->callback_count] = data;
	return ++ctx->callback_count;
}

logger_write_callback_t logger_pop_callback(logger_ctx_t ctx)
{
	if (0 == ctx->callback_count)
		return NULL;
	return ctx->callbacks[--ctx->callback_count];
}


int logger_vlog(logger_ctx_t ctx, const char *fmt, va_list args)
{
	/* Cannot be static since shared between threads */
	char buffer[LOGGER_MAX_MSG_LEN];
	ssize_t len, size, diff;
	ssize_t wr_ptr;

	len = vsnprintf(buffer, LOGGER_MAX_MSG_LEN, fmt, args);
	if (len < 0)
		return -ENOMEM;
	/* vsnprintf returns the untruncated length */
	if (len >= LOGGER_MAX_MSG_LEN)
		len = LOGGER_MAX_MSG_LEN - 1;
	if (len == 0)
		return 0;
	size = LOGGER_HDR + LOGGER_PAD(len);

	/* Acuquire ring buffer space */
	do {
		wr_ptr = ctx->wr_ptr;
		diff = __atomic_load_n(&ctx->rd_ptr, __ATOMIC_ACQUIRE) - wr_ptr;
		/* Keep a gap: wr_ptr == rd_ptr must only mean empty */
		if ((diff > 0 ? diff : (ssize_t)ctx->len + diff) <= size) {
			ctx->dropped_logs++;
			return -EAGAIN;
		}
	} while (!atomic_compare_exchange_strong(
			&ctx->wr_ptr, &wr_ptr, (wr_ptr + size) % ctx->len));

	/* Write message - mirror mapping allows alias to 1st page */
	memcpy(ctx->queue + wr_ptr + LOGGER_HDR, buffer, len);
	/* Commit: the dump thread consumes the entry once its header is non-zero */
	__atomic_store_n((uint32_t *)(ctx->queue + wr_ptr), (uint32_t)len, __ATOMIC_RELEASE);

	return 0;
}

int logger_log(logger_ctx_t ctx, const char *fmt, ...)
{
	va_list args;
	int ret;

	va_start(args, fmt);
	ret = logger_vlog(ctx, fmt, args);
	va_end(args);
	return ret;
}
