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
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/coredump.h>
#include <sys/minmax.h>

#include <coredumpsrv/coredump.h>

#include "hal/hal.h"
#include "log.h"
#include "outputs.h"

#define PRSTATUS_NAME "CORE"

#define NT_LMA      0x00414D4C /* ASCII for "LMA" (load memory address) */
#define NT_LMA_NAME "PHOENIX"

#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define ELF_DATA ELFDATA2LSB
#else
#define ELF_DATA ELFDATA2MSB
#endif

/* Elf32 and Elf64 headers differ only in field sizes */
/* clang-format off */
#define ELF_EHDR(bits, segCnt) \
	{ \
		.e_ident = { \
			[0] = '\177', \
			[1] = 'E', \
			[2] = 'L', \
			[3] = 'F', \
			[EI_CLASS] = ELFCLASS##bits, \
			[EI_DATA] = ELF_DATA, \
			[EI_VERSION] = EV_CURRENT, \
			[EI_OSABI] = ELFOSABI_SYSV, \
		}, \
		.e_type = ET_CORE, \
		.e_machine = HAL_ELF_MACHINE, \
		.e_version = EV_CURRENT, \
		.e_phoff = sizeof(Elf##bits##_Ehdr), \
		.e_ehsize = sizeof(Elf##bits##_Ehdr), \
		.e_phentsize = sizeof(Elf##bits##_Phdr), \
		.e_phnum = 1 + (segCnt), \
	}

#define ELF_PHDR(bits, type, offset, vaddr, size) \
	{ \
		.p_type = (type), \
		.p_offset = (offset), \
		.p_vaddr = (Elf##bits##_Addr)(uintptr_t)(vaddr), \
		.p_filesz = (size), \
		.p_memsz = (size), \
	}
/* clang-format on */


const coredump_opts_t coredump_defaultOpts = {
#ifdef NOMMU
	.maxMemChunk = 512,
#else
	.maxMemChunk = 0,
#endif
};


/*
 * Dumping avoids heap allocations and keeps stack usage low, so that a crash can be dumped also in a heavily loaded
 * system or one that is out of memory:
 * - thread context and ELF notes are built in the static buffers below,
 * - memory segments and thread stacks aren't stored - they are queried from the kernel again in every pass,
 * - crashed process memory is mapped by the kernel and passed to all outputs through a small static chunk,
 *   part of a region wanted by multiple outputs is read once (see output_writeRegion())
 * Only the FILE output allocates (in libphoenix path and stdio functions) - if that fails, it skips the crash and
 * the other outputs still dump it. Some other allocations in kernel part might still happen.
 */
static struct {
	coredump_opts_t opts;
	coredump_output_t *outputs;

	coredump_general_t curCrash;

	coredump_reloc_t relocs[8];
	size_t relocCnt;
	bool elfclass32;

	coredump_thread_t thread;
	elf_prstatus prstatus;
	elf_thread_fp threadFp;
	elf_proc_fp procFp;
} coredump_common;


/* Loads thread tid into coredump_common.thread. Missing or partial user context of a valid thread is dumped as is */
static int coredump_loadThread(int tid)
{
	int ret;

	/* Kernel sets tid if thread info is filled, also when its user context is missing (-ENODATA) or partial (-EFAULT) */
	coredump_common.thread.tid = -1;
	ret = coredumpInfo(coredumpInfoThread, tid, &coredump_common.thread, sizeof(coredump_common.thread));
	if (((ret == -ENODATA) || (ret == -EFAULT)) && (coredump_common.thread.tid == tid)) {
		PRINT_ERR("thread %d: %s user context\n", tid, (ret == -ENODATA) ? "no" : "partial");
		return 0;
	}
	if (ret < 0) {
		PRINT_ERR("Failed to get thread %d: %s\n", tid, strerror(-ret));
		return ret;
	}
	return 0;
}


static int coredump_loadMemSeg(size_t idx, coredump_memseg_t *seg)
{
	int ret = coredumpInfo(coredumpInfoMemList, (int)idx, seg, sizeof(*seg));

	if (ret < 0) {
		PRINT_ERR("Failed to get memory segment %zu: %s\n", idx, strerror(-ret));
		return ret;
	}
	if ((size_t)ret != coredump_common.curCrash.memSegCnt) {
		PRINT_ERR("Memory segments changed during dump (%d, was %zu)\n", ret, coredump_common.curCrash.memSegCnt);
		return -EAGAIN;
	}
	return 0;
}


static int coredump_dumpMemory(const char *addr, size_t len)
{
	size_t chunkSize = (coredump_common.opts.maxMemChunk != 0) ? coredump_common.opts.maxMemChunk : len;
	const void *mapped;
	size_t n;
	int ret;

	while (len > 0) {
		n = min(len, chunkSize);
		ret = coredumpMap(addr, n, &mapped);
		if (ret != 0) {
			PRINT_ERR("Failed to map %p (%zu bytes): %s\n", (const void *)addr, n, strerror(-ret));
			return ret;
		}
		output_writeRegion(mapped, n);
		addr += n;
		len -= n;
	}

	return 0;
}


/* Dumps regionSize bytes from addr to each output with inRegion. */
static int coredump_dumpRegion(void *addr)
{
	coredump_output_t *out;
	size_t done = 0, commonChunkSize;
	int ret;

	for (;;) {
		/* Outputs leave the region once they got their part of it */
		commonChunkSize = SIZE_MAX;
		for (out = coredump_common.outputs; out != NULL; out = out->next) {
			out->inRegion = out->inRegion && (out->regionSize > done);
			if (out->inRegion) {
				commonChunkSize = min(commonChunkSize, out->regionSize);
			}
		}
		if (commonChunkSize == SIZE_MAX) {
			return 0;
		}

		ret = coredump_dumpMemory((char *)addr + done, commonChunkSize - done);
		if (ret != 0) {
			return ret;
		}
		done = commonChunkSize;
	}
}


static void coredump_dumpElfHeader(coredump_output_t *out, size_t segCnt)
{
	union {
		Elf32_Ehdr e32;
		Elf64_Ehdr e64;
	} hdr;

	if (coredump_common.elfclass32) {
		hdr.e32 = (Elf32_Ehdr)ELF_EHDR(32, segCnt);
		output_write(out, &hdr.e32, sizeof(hdr.e32));
	}
	else {
		hdr.e64 = (Elf64_Ehdr)ELF_EHDR(64, segCnt);
		output_write(out, &hdr.e64, sizeof(hdr.e64));
	}
}


static void coredump_dumpPhdr(coredump_output_t *out, uint32_t type, size_t offset, void *vaddr, size_t size)
{
	union {
		Elf32_Phdr p32;
		Elf64_Phdr p64;
	} phdr;

	if (coredump_common.elfclass32) {
		phdr.p32 = (Elf32_Phdr)ELF_PHDR(32, type, offset, vaddr, size);
		output_write(out, &phdr.p32, sizeof(phdr.p32));
	}
	else {
		phdr.p64 = (Elf64_Phdr)ELF_PHDR(64, type, offset, vaddr, size);
		output_write(out, &phdr.p64, sizeof(phdr.p64));
	}
}


/* Size of ELF header and program headers */
static size_t coredump_elfHdrsSize(size_t segCnt)
{
	if (coredump_common.elfclass32) {
		return sizeof(Elf32_Ehdr) + (1 + segCnt) * sizeof(Elf32_Phdr);
	}
	return sizeof(Elf64_Ehdr) + (1 + segCnt) * sizeof(Elf64_Phdr);
}


static size_t align4(size_t size)
{
	return (size + 3) & ~3;
}


/* Builds notes of thread loaded in coredump_common.thread - they are the same for all outputs */
static int coredump_buildThreadNotes(void)
{
	int ret;

	memset(&coredump_common.prstatus, 0, sizeof(coredump_common.prstatus));
	ret = hal_fillPrStatus(&coredump_common.thread.context, &coredump_common.prstatus);
	if (ret != 0) {
		PRINT_ERR("hal_fillPrStatus failed with %d\n", ret);
		return ret;
	}
	coredump_common.prstatus.pr_pid = coredump_common.thread.tid;
	hal_createThreadFpNotes(&coredump_common.thread.context, &coredump_common.threadFp);
	return 0;
}


/* Writes thread notes built by coredump_buildThreadNotes(), FP context only if the output wants it */
static void coredump_dumpThreadNotes(coredump_output_t *out)
{
	static const uint32_t zero = 0;
	/* Elf64_Nhdr is identical to Elf32_Nhdr */
	const Elf32_Nhdr nhdr = {
		.n_namesz = sizeof(PRSTATUS_NAME),
		.n_descsz = sizeof(elf_prstatus),
		.n_type = NT_PRSTATUS,
	};

	output_write(out, &nhdr, sizeof(nhdr));
	output_write(out, PRSTATUS_NAME, sizeof(PRSTATUS_NAME));
	output_write(out, &zero, align4(sizeof(PRSTATUS_NAME)) - sizeof(PRSTATUS_NAME));
	output_write(out, &coredump_common.prstatus, sizeof(coredump_common.prstatus));
	output_write(out, &coredump_common.threadFp, hal_threadFpNotesSize(&out->content));
}


static size_t coredump_LMANoteSize(void)
{
	size_t cnt = coredump_common.relocCnt;

	if (cnt == 0) {
		return 0;
	}
	return sizeof(Elf32_Nhdr) + sizeof(NT_LMA_NAME) + cnt * sizeof(Elf32_Addr);
}


static void coredump_dumpLMANote(coredump_output_t *out)
{
	size_t cnt = coredump_common.relocCnt;
	const Elf32_Nhdr nhdr = {
		.n_namesz = sizeof(NT_LMA_NAME),
		.n_descsz = cnt * sizeof(Elf32_Addr),
		.n_type = NT_LMA,
	};

	if (cnt == 0) {
		return;
	}
	output_write(out, &nhdr, sizeof(nhdr));
	output_write(out, NT_LMA_NAME, sizeof(NT_LMA_NAME));
	output_write(out, coredump_common.relocs, nhdr.n_descsz);
}


static size_t coredump_notesSize(const coredump_output_t *out)
{
	const size_t threadNotesSize = sizeof(Elf32_Nhdr) + align4(sizeof(PRSTATUS_NAME)) +
			sizeof(elf_prstatus) + hal_threadFpNotesSize(&out->content);

	return out->threadCnt * threadNotesSize + hal_procFpNotesSize(&out->content) + coredump_LMANoteSize();
}


static int coredump_dumpNotes(void)
{
	int tid = coredump_common.curCrash.tid;
	size_t threadCnt = 0, i;
	coredump_output_t *out;
	int ret;

	for (out = coredump_common.outputs; out != NULL; out = out->next) {
		threadCnt = max(threadCnt, out->threadCnt);
	}

	for (i = 0; i < threadCnt; i++) {
		ret = coredump_loadThread(tid);
		if (ret == 0) {
			ret = coredump_buildThreadNotes();
		}
		if (ret != 0) {
			return ret;
		}

		/* Outputs with fewer threads get notes of the first ones */
		for (out = coredump_common.outputs; out != NULL; out = out->next) {
			if (out->active && (i < out->threadCnt)) {
				coredump_dumpThreadNotes(out);
			}
		}

		tid = coredump_common.thread.nextTid;
	}

	hal_createProcFpNotes(&coredump_common.procFp);
	for (out = coredump_common.outputs; out != NULL; out = out->next) {
		if (out->active) {
			output_write(out, &coredump_common.procFp, hal_procFpNotesSize(&out->content));
			coredump_dumpLMANote(out);
		}
	}

	return 0;
}


/*
 * Loads thread tid into coredump_common.thread and finds its stack: from SP (or segment start) to the end of
 * its segment
 */
static int coredump_nextThreadStack(int *tid, void **addr, size_t *size)
{
	coredump_memseg_t seg;
	void *ustack;
	size_t i;
	int ret;

	ret = coredump_loadThread(*tid);
	if (ret != 0) {
		return ret;
	}
	*tid = coredump_common.thread.nextTid;
	ustack = coredump_common.thread.stackAddr;

	*addr = hal_cpuGetUserSP(&coredump_common.thread.context);
	*size = 0;
	for (i = 0; i < coredump_common.curCrash.memSegCnt; i++) {
		ret = coredump_loadMemSeg(i, &seg);
		if (ret != 0) {
			return ret;
		}
		if ((seg.startAddr <= ustack) && (seg.endAddr > ustack)) {
			if ((*addr < seg.startAddr) || (*addr >= seg.endAddr)) {
				*addr = seg.startAddr;
			}
			*size = (char *)seg.endAddr - (char *)*addr;
			break;
		}
	}
	return 0;
}


static bool coredump_wantsStack(const coredump_output_t *out, size_t i)
{
	if (!out->active) {
		return false;
	}
	switch (out->content.memScope) {
		case COREDUMP_MEM_ALL_STACKS:
			return i < out->threadCnt;
		case COREDUMP_MEM_EXC_STACK:
			return i == 0;
		default:
			return false;
	}
}


static bool coredump_wantsAllMem(const coredump_output_t *out)
{
	return out->active && (out->content.memScope == COREDUMP_MEM_ALL);
}


static size_t coredump_segCnt(const coredump_output_t *out)
{
	switch (out->content.memScope) {
		case COREDUMP_MEM_ALL:
			return coredump_common.curCrash.memSegCnt;
		case COREDUMP_MEM_ALL_STACKS:
			return out->threadCnt;
		case COREDUMP_MEM_EXC_STACK:
			return 1;
		default:
			return 0;
	}
}


/*
 * Calls fn for every memory region dumped by any active output, after setting inRegion and regionSize
 * of all outputs. Every output lays out its memory in the same order - thread stacks, then whole segments.
 */
static int coredump_forEachRegion(int (*fn)(void *addr))
{
	int tid = coredump_common.curCrash.tid;
	size_t stackCnt = 0, size, i;
	bool anyAllMem = false;
	coredump_output_t *out;
	coredump_memseg_t seg;
	void *addr;
	int ret;

	for (out = coredump_common.outputs; out != NULL; out = out->next) {
		if (coredump_wantsStack(out, 0)) {
			stackCnt = max(stackCnt, (out->content.memScope == COREDUMP_MEM_ALL_STACKS) ? out->threadCnt : 1);
		}
		anyAllMem = anyAllMem || coredump_wantsAllMem(out);
	}

	for (i = 0; i < stackCnt; i++) {
		ret = coredump_nextThreadStack(&tid, &addr, &size);
		if (ret != 0) {
			PRINT_ERR("Failed to get stack of %zu. thread\n", i);
			return ret;
		}
		for (out = coredump_common.outputs; out != NULL; out = out->next) {
			out->inRegion = coredump_wantsStack(out, i);
			out->regionSize = (out->content.maxStackSize != 0) ? min(size, out->content.maxStackSize) : size;
		}
		ret = fn(addr);
		if (ret != 0) {
			return ret;
		}
	}

	for (i = 0; anyAllMem && (i < coredump_common.curCrash.memSegCnt); i++) {
		ret = coredump_loadMemSeg(i, &seg);
		if (ret != 0) {
			return ret;
		}
		for (out = coredump_common.outputs; out != NULL; out = out->next) {
			out->inRegion = coredump_wantsAllMem(out);
			out->regionSize = (char *)seg.endAddr - (char *)seg.startAddr;
		}
		ret = fn(seg.startAddr);
		if (ret != 0) {
			return ret;
		}
	}

	return 0;
}


static int coredump_dumpRegionPhdr(void *addr)
{
	coredump_output_t *out;

	for (out = coredump_common.outputs; out != NULL; out = out->next) {
		if (out->inRegion) {
			coredump_dumpPhdr(out, PT_LOAD, out->currentOffset, addr, out->regionSize);
			out->currentOffset += out->regionSize;
		}
	}
	return 0;
}


static int coredump_dumpHeaders(void)
{
	size_t segCnt, offset, notesSize;
	coredump_output_t *out;

	for (out = coredump_common.outputs; out != NULL; out = out->next) {
		if (!out->active) {
			continue;
		}
		segCnt = coredump_segCnt(out);
		offset = coredump_elfHdrsSize(segCnt);
		notesSize = coredump_notesSize(out);

		coredump_dumpElfHeader(out, segCnt);
		coredump_dumpPhdr(out, PT_NOTE, offset, NULL, notesSize);
		out->currentOffset = offset + notesSize;
	}

	return coredump_forEachRegion(coredump_dumpRegionPhdr);
}


static void coredump_dump(void)
{
	int ret;

	if (!output_beginAll(&coredump_common.curCrash)) {
		PRINT_ERR("All output methods disabled!\n");
		return;
	}
	coredump_common.outputs = output_list();
	coredump_common.elfclass32 = (coredump_common.curCrash.type == coredumpType32);

	/* Returns number of relocations copied, zero with MMU */
	ret = coredumpInfo(coredumpInfoReloc, 0, coredump_common.relocs, sizeof(coredump_common.relocs));
	if (ret < 0) {
		PRINT_ERR("Failed to get relocations: %s\n", strerror(-ret));
	}
	else {
		coredump_common.relocCnt = (size_t)ret;
		ret = coredump_dumpHeaders();
		if (ret != 0) {
			PRINT_ERR("Failed to dump headers\n");
		}
		else if ((ret = coredump_dumpNotes()) != 0) {
			PRINT_ERR("Failed to dump notes\n");
		}
		else if ((ret = coredump_forEachRegion(coredump_dumpRegion)) != 0) {
			PRINT_ERR("Failed to dump memory\n");
		}
	}

	output_endAll(ret == 0);
	coredump_common.outputs = NULL;
}


/* Not inlined, so that its stack frame isn't kept during output initialization in coredump_serverthr() */
__attribute__((noinline)) static int coredump_handleCrash(void)
{
	int ret;

	do {
		ret = coredumpWait(&coredump_common.curCrash);
	} while (ret == -EINTR);
	if (ret != 0) {
		PRINT_ERR("coredumpWait failed with %d: %s\n", ret, strerror(-ret));
		return ret;
	}

	/* Thread contexts can be decoded only if the kernel cpu_context_t layout matches the one the server was built with */
	if (coredump_common.curCrash.cpuCtxSize != sizeof(cpu_context_t)) {
		PRINT_ERR("cpu_context_t size mismatch (kernel: %zu, server: %zu) - server built for a different kernel\n",
				coredump_common.curCrash.cpuCtxSize, sizeof(cpu_context_t));
	}
	else {
		output_lock();
		coredump_dump();
		output_unlock();
	}

	ret = coredumpDone(0);
	if (ret != 0) {
		PRINT_ERR("Failed to close crash: %s\n", strerror(-ret));
	}
	return 0;
}


int coredump_init(const coredump_opts_t *opts)
{
	int ret = output_init();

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

	while (coredump_handleCrash() == 0) {
	}

	return 0;
}
