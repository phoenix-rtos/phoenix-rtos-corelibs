/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <errno.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/coredump.h>
#include <sys/minmax.h>

#include <coredumpsrv/coredump.h>
#include <coredumpsrv/phcd.h>

#include "cpu.h"
#include "outputs.h"

/* FP state ranges in cpu_context_t (see hal/<arch>/cpu.h), none if the context holds no FP state */
#ifndef HAL_FP_SIZE0
#define HAL_FP_OFFS0 0
#define HAL_FP_SIZE0 0
#endif
#ifndef HAL_FP_SIZE1
#define HAL_FP_OFFS1 sizeof(cpu_context_t)
#define HAL_FP_SIZE1 0
#endif


const coredump_opts_t coredump_defaultOpts = {
#ifdef NOMMU
	.maxMemChunk = 512,
#else
	.maxMemChunk = 0,
#endif
};


static struct {
	coredump_opts_t opts;
	coredump_general_t curCrash;
	coredump_thread_t thread;
	uint8_t threadFlags; /* PHCD_THR_* */
} coredump_common;


static int coredump_loadThread(int tid)
{
	int ret;

	coredump_common.thread.tid = -1;
	coredump_common.threadFlags = 0;
	ret = coredumpInfo(coredumpInfoThread, tid, &coredump_common.thread, sizeof(coredump_common.thread));
	if (coredump_common.thread.tid != tid) {
		return ret;
	}

	if (ret == -ENODATA) {
		coredump_common.threadFlags = PHCD_THR_NOCTX;
		return 0;
	}
	if (ret == -EFAULT) {
		coredump_common.threadFlags = PHCD_THR_PARTIAL;
		return 0;
	}
	return ret;
}


static int coredump_loadMemSeg(size_t idx, coredump_memseg_t *seg)
{
	int ret = coredumpInfo(coredumpInfoMemList, (int)idx, seg, sizeof(*seg));

	if (ret < 0) {
		return ret;
	}
	if ((size_t)ret != coredump_common.curCrash.memSegCnt) {
		return -EAGAIN;
	}
	return 0;
}


static void _coredump_writeRec(uint8_t type, uint8_t flags, size_t len)
{
	const phcd_rec_t rec = { .type = type, .flags = flags, .len = (uint32_t)len };

	_output_write(&rec, sizeof(rec));
}


static int _coredump_dumpRegion(const char *addr, size_t size, uint8_t flags)
{
	const phcd_mem_t mem = { .vaddr = (uintptr_t)addr };
	size_t chunkSize = coredump_common.opts.maxMemChunk, n;
	const void *mapped;
	int ret = 0;

	_coredump_writeRec(PHCD_MEM, flags, sizeof(mem) + size);
	_output_write(&mem, sizeof(mem));

	while (size > 0) {
		n = ((chunkSize != 0) && (chunkSize < size)) ? chunkSize : size;
		if (ret == 0) {
			ret = coredumpMap(addr, n, &mapped);
		}
		_output_writeRegion((ret == 0) ? mapped : NULL, n);
		addr += n;
		size -= n;
	}

	return ret;
}


__attribute__((noinline)) static int _coredump_dumpProc(void)
{
	const coredump_general_t *crash = &coredump_common.curCrash;
	const phcd_proc_t proc = { .pid = (uint32_t)crash->pid, .signo = crash->signo };
	size_t pathLen = strnlen(crash->path, sizeof(crash->path));
	coredump_reloc_t *relocs = _output_chunk();
	int cnt;

	_coredump_writeRec(PHCD_PROC, 0, sizeof(proc) + pathLen);
	_output_write(&proc, sizeof(proc));
	_output_write(crash->path, pathLen);

	/* NOMMU load addresses, none with MMU */
	cnt = coredumpInfo(coredumpInfoReloc, 0, relocs, OUTPUT_CHUNK_SIZE);
	if (cnt < 0) {
		return cnt;
	}
	if (cnt > 0) {
		_coredump_writeRec(PHCD_RELOC, 0, (size_t)cnt * sizeof(coredump_reloc_t));
		_output_write(relocs, (size_t)cnt * sizeof(coredump_reloc_t));
	}
	return 0;
}


static void _coredump_dumpThread(coredump_output_t *out)
{
	const char *thr = (const char *)&coredump_common.thread;
	const char *ctx = (const char *)&coredump_common.thread.context;
	const bool skipFp = !out->content.fpContext && (HAL_FP_SIZE0 != 0);

	if (skipFp) {
		_coredump_writeRec(PHCD_THREAD, coredump_common.threadFlags | PHCD_THR_NOFP,
				sizeof(coredump_common.thread) - (HAL_FP_SIZE0 + HAL_FP_SIZE1));
	}
	else {
		_coredump_writeRec(PHCD_THREAD, coredump_common.threadFlags, sizeof(coredump_common.thread));
		_output_write(thr, sizeof(coredump_common.thread));
		return;
	}
	_output_write(thr, offsetof(coredump_thread_t, context) + HAL_FP_OFFS0);
	_output_write(ctx + HAL_FP_OFFS0 + HAL_FP_SIZE0, HAL_FP_OFFS1 - HAL_FP_OFFS0 - HAL_FP_SIZE0);
	if (HAL_FP_SIZE1 != 0) {
		_output_write(ctx + HAL_FP_OFFS1 + HAL_FP_SIZE1, sizeof(cpu_context_t) - HAL_FP_OFFS1 - HAL_FP_SIZE1);
	}
}


static int _coredump_dumpStack(coredump_output_t *out)
{
	void *ustack = coredump_common.thread.stackAddr;
	void *sp = hal_cpuGetUserSP(&coredump_common.thread.context);
	size_t size, i, maxSize = out->content.maxStackSize;
	coredump_memseg_t seg;
	int ret;

	for (i = 0; i < coredump_common.curCrash.memSegCnt; i++) {
		ret = coredump_loadMemSeg(i, &seg);
		if (ret != 0) {
			return ret;
		}
		if ((seg.startAddr <= ustack) && (seg.endAddr > ustack)) {
			if ((sp < seg.startAddr) || (sp >= seg.endAddr)) {
				sp = seg.startAddr;
			}
			size = (char *)seg.endAddr - (char *)sp;
			if ((maxSize != 0) && (maxSize < size)) {
				return _coredump_dumpRegion(sp, maxSize, PHCD_MEM_STACK | PHCD_MEM_TRUNCATED);
			}
			return _coredump_dumpRegion(sp, size, PHCD_MEM_STACK);
		}
	}
	return 0;
}


static int _coredump_dumpThreads(coredump_output_t *out)
{
	const coredump_content_t *content = &out->content;
	size_t i, threadCnt = coredump_common.curCrash.threadCnt;
	int tid = coredump_common.curCrash.tid;
	int ret;

	if ((content->maxThreads != 0) && (content->maxThreads < threadCnt)) {
		threadCnt = content->maxThreads;
	}

	for (i = 0; i < threadCnt; i++) {
		ret = coredump_loadThread(tid);
		if (ret != 0) {
			return ret;
		}
		_coredump_dumpThread(out);

		if ((content->memScope == COREDUMP_MEM_ALL_STACKS) || ((content->memScope == COREDUMP_MEM_EXC_STACK) && (i == 0))) {
			ret = _coredump_dumpStack(out);
			if (ret != 0) {
				return ret;
			}
		}
		tid = coredump_common.thread.nextTid;
	}

	return 0;
}


static int _coredump_dumpSegments(coredump_output_t *out)
{
	coredump_memseg_t seg;
	size_t i;
	int ret;

	for (i = 0; i < coredump_common.curCrash.memSegCnt; i++) {
		ret = coredump_loadMemSeg(i, &seg);
		if (ret == 0) {
			ret = _coredump_dumpRegion(seg.startAddr, (char *)seg.endAddr - (char *)seg.startAddr, 0);
		}
		if (ret != 0) {
			return ret;
		}
	}

	return 0;
}


static void _coredump_dump(void)
{
	coredump_output_t *out;
	int ret, err;

	for (out = _output_list(); out != NULL; out = out->next) {
		if (!_output_begin(out, &coredump_common.curCrash)) {
			continue;
		}
		err = _coredump_dumpProc();
		ret = (coredump_common.curCrash.cpuCtxSize == sizeof(cpu_context_t)) ? _coredump_dumpThreads(out) : -EPROTO;
		if ((ret == 0) && (out->content.memScope == COREDUMP_MEM_ALL)) {
			ret = _coredump_dumpSegments(out);
		}
		_output_end(out, (ret != 0) ? ret : err);
	}
}


__attribute__((noinline)) static int coredump_handleCrash(void)
{
	int ret;

	do {
		ret = coredumpWait(&coredump_common.curCrash);
	} while (ret == -EINTR);
	if (ret != 0) {
		return ret;
	}

	output_lock();
	_coredump_dump();
	output_unlock();

	(void)coredumpDone(0);
	return 0;
}


int coredump_init(const coredump_opts_t *opts, const coredump_codec_t *codec)
{
	int ret = output_init(codec);

	if (ret == 0) {
		coredump_common.opts = (opts != NULL) ? *opts : coredump_defaultOpts;
	}
	return ret;
}


int coredump_serverthr(void)
{
	int ret = output_initAll();

	if (ret != 0) {
		return ret;
	}

	do {
		ret = coredump_handleCrash();
	} while (ret == 0);

	return ret;
}
