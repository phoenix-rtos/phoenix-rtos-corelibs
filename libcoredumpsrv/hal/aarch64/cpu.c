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
#include <string.h>


int hal_fillPrStatus(cpu_context_t *ctx, elf_prstatus *prstatus)
{
	memcpy(prstatus->pr_reg.x, ctx->x, sizeof(prstatus->pr_reg.x));
	prstatus->pr_reg.sp = ctx->sp;
	prstatus->pr_reg.pc = ctx->pc;
	prstatus->pr_reg.psr = ctx->psr;
	return 0;
}


void hal_createThreadFpNotes(cpu_context_t *ctx, elf_thread_fp *note)
{
	static const char FPREGSET_NAME[] = "CORE";
	note->nhdr.n_namesz = sizeof(FPREGSET_NAME);
	note->nhdr.n_descsz = sizeof(note->fpuContext);
	note->nhdr.n_type = NT_FPREGSET;
	memcpy(note->name, FPREGSET_NAME, sizeof(FPREGSET_NAME));

	memcpy(note->fpuContext.freg, &ctx->freg, sizeof(ctx->freg));
	note->fpuContext.fpsr = ctx->fpsr;
	note->fpuContext.fpcr = ctx->fpcr;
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
