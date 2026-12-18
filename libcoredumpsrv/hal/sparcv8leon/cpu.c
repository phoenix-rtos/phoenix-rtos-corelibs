/*
 * Phoenix-RTOS
 *
 * Coredump server library
 * Architecture specific functions
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "hal/hal.h"
#include "log.h"

#include <string.h>
#include <sys/coredump.h>

/* Beginning of the stack frame of the interrupted window (SPARC ABI) */
typedef struct {
	cpu_winContext_t win;
	__u32 structRet;
	__u32 args[6]; /* o0-o5 stored here by syscall entry */
} hal_stackFrame_t;


int hal_fillPrStatus(cpu_context_t *ctx, elf_prstatus *prstatus)
{
	hal_stackFrame_t frame;
	const void *mapped;
	size_t size;
	int ret;

	/* Kernel marks context saved on syscall entry with savesp == 0 */
	const int syscall = (ctx->savesp == 0u) ? 1 : 0;

	prstatus->pr_reg.g1 = ctx->g1;
	prstatus->pr_reg.g2 = ctx->g2;
	prstatus->pr_reg.g3 = ctx->g3;
	prstatus->pr_reg.g4 = ctx->g4;
	prstatus->pr_reg.g5 = ctx->g5;
	prstatus->pr_reg.g6 = ctx->g6;
	prstatus->pr_reg.g7 = ctx->g7;
	prstatus->pr_reg.o0 = ctx->o0;
	prstatus->pr_reg.o1 = ctx->o1;
	prstatus->pr_reg.o2 = ctx->o2;
	prstatus->pr_reg.o3 = ctx->o3;
	prstatus->pr_reg.o4 = ctx->o4;
	prstatus->pr_reg.o5 = ctx->o5;
	prstatus->pr_reg.sp = ctx->sp;
	prstatus->pr_reg.o7 = ctx->o7;

	prstatus->pr_reg.psr = ctx->psr;
	prstatus->pr_reg.pc = ctx->pc;
	prstatus->pr_reg.npc = ctx->npc;
	prstatus->pr_reg.y = ctx->y;

	if (syscall != 0) {
		/* Not saved and not recoverable - scratch registers clobbered by the syscall anyway */
		prstatus->pr_reg.y = 0;
		prstatus->pr_reg.g1 = 0;
		prstatus->pr_reg.g2 = 0;
		prstatus->pr_reg.g3 = 0;
		/* Fetched from user stack below, left zeroed if it's not available */
		prstatus->pr_reg.o0 = 0;
		prstatus->pr_reg.o1 = 0;
		prstatus->pr_reg.o2 = 0;
		prstatus->pr_reg.o3 = 0;
		prstatus->pr_reg.o4 = 0;
		prstatus->pr_reg.o5 = 0;
	}

	/*
	 * Fetch cpu_winContext_t (and syscall arguments) from user stack - it's not part of the kernel cpu_context_t.
	 * Thread without (valid) user context still gets dumped - local and in registers are left zeroed.
	 */
	if (ctx->sp == 0u) {
		return 0;
	}
	size = (syscall != 0) ? sizeof(hal_stackFrame_t) : sizeof(cpu_winContext_t);
	ret = coredumpMap((void *)ctx->sp, size, &mapped);
	if (ret != 0) {
		PRINT_ERR("Failed to retrieve win context from %p: %d, local and in registers not dumped\n", (void *)ctx->sp, ret);
		return 0;
	}
	memcpy(&frame, mapped, size);

	prstatus->pr_reg.l0 = frame.win.l0;
	prstatus->pr_reg.l1 = frame.win.l1;
	prstatus->pr_reg.l2 = frame.win.l2;
	prstatus->pr_reg.l3 = frame.win.l3;
	prstatus->pr_reg.l4 = frame.win.l4;
	prstatus->pr_reg.l5 = frame.win.l5;
	prstatus->pr_reg.l6 = frame.win.l6;
	prstatus->pr_reg.l7 = frame.win.l7;
	prstatus->pr_reg.i0 = frame.win.i0;
	prstatus->pr_reg.i1 = frame.win.i1;
	prstatus->pr_reg.i2 = frame.win.i2;
	prstatus->pr_reg.i3 = frame.win.i3;
	prstatus->pr_reg.i4 = frame.win.i4;
	prstatus->pr_reg.i5 = frame.win.i5;
	prstatus->pr_reg.fp = frame.win.fp;
	prstatus->pr_reg.i7 = frame.win.i7;

	if (syscall != 0) {
		prstatus->pr_reg.o0 = frame.args[0];
		prstatus->pr_reg.o1 = frame.args[1];
		prstatus->pr_reg.o2 = frame.args[2];
		prstatus->pr_reg.o3 = frame.args[3];
		prstatus->pr_reg.o4 = frame.args[4];
		prstatus->pr_reg.o5 = frame.args[5];
	}

	return 0;
}


void hal_createThreadFpNotes(cpu_context_t *ctx, elf_thread_fp *note)
{
	static const char FPREGSET_NAME[] = "CORE";
	note->nhdr.n_namesz = sizeof(FPREGSET_NAME);
	note->nhdr.n_descsz = sizeof(elf_thread_fp) - offsetof(elf_thread_fp, f0);
	note->nhdr.n_type = NT_FPREGSET;
	memcpy(&note->name, FPREGSET_NAME, sizeof(FPREGSET_NAME));

	note->f0 = ctx->fpCtx.f0;
	note->f1 = ctx->fpCtx.f1;
	note->f2 = ctx->fpCtx.f2;
	note->f3 = ctx->fpCtx.f3;
	note->f4 = ctx->fpCtx.f4;
	note->f5 = ctx->fpCtx.f5;
	note->f6 = ctx->fpCtx.f6;
	note->f7 = ctx->fpCtx.f7;
	note->f8 = ctx->fpCtx.f8;
	note->f9 = ctx->fpCtx.f9;
	note->f10 = ctx->fpCtx.f10;
	note->f11 = ctx->fpCtx.f11;
	note->f12 = ctx->fpCtx.f12;
	note->f13 = ctx->fpCtx.f13;
	note->f14 = ctx->fpCtx.f14;
	note->f15 = ctx->fpCtx.f15;
	note->f16 = ctx->fpCtx.f16;
	note->f17 = ctx->fpCtx.f17;
	note->f18 = ctx->fpCtx.f18;
	note->f19 = ctx->fpCtx.f19;
	note->f20 = ctx->fpCtx.f20;
	note->f21 = ctx->fpCtx.f21;
	note->f22 = ctx->fpCtx.f22;
	note->f23 = ctx->fpCtx.f23;
	note->f24 = ctx->fpCtx.f24;
	note->f25 = ctx->fpCtx.f25;
	note->f26 = ctx->fpCtx.f26;
	note->f27 = ctx->fpCtx.f27;
	note->f28 = ctx->fpCtx.f28;
	note->f29 = ctx->fpCtx.f29;
	note->f30 = ctx->fpCtx.f30;
	note->f31 = ctx->fpCtx.f31;
	note->pad = 0;
	note->fsr = ctx->fpCtx.fsr;
	note->ctrl = (__u32)((1 << 8) | (8 << 16));
	memset(note->pad1, 0, sizeof(note->pad1));
}


void hal_createProcFpNotes(elf_proc_fp *buff)
{
	return;
}


size_t hal_threadFpNotesSize(const coredump_content_t *opts)
{
	if (opts->fpContext) {
		return sizeof(elf_thread_fp);
	}
	return 0;
}


size_t hal_procFpNotesSize(const coredump_content_t *opts)
{
	return 0;
}


void *hal_cpuGetUserSP(cpu_context_t *ctx)
{
	return (void *)ctx->sp;
}
