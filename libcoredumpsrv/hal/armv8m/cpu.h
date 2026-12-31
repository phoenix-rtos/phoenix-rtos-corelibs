/*
 * Phoenix-RTOS
 *
 * Coredump server library
 * Architecture specific definitions
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _CPU_H_
#define _CPU_H_

#include <stddef.h>
#include <phoenix/types.h>
#include <phoenix/context.h>

#define HAL_ELF_MACHINE 0x28

#define EXC_RETURN_FTYPE (1u << 4) /* 0 - extended frame with FPU state */
#define PSR_STKALIGN     (1u << 9) /* frame padded to 8 bytes on exception entry */

#define SIZE_HWCTX    (8u * 4u)
#define SIZE_HWFPUCTX (18u * 4u) /* s0-s15, fpscr, vpr */

#if defined(KERNEL_FPU_SUPPORT) && (KERNEL_FPU_SUPPORT != 0)
#define FPU_SUPPORT 1
#else
#define FPU_SUPPORT 0
#endif

#if FPU_SUPPORT
#define HAL_FP_OFFS0 offsetof(cpu_context_t, s16)
#define HAL_FP_SIZE0 (offsetof(cpu_context_t, hwctx) - offsetof(cpu_context_t, s16))
#define HAL_FP_OFFS1 offsetof(cpu_context_t, s0)
#define HAL_FP_SIZE1 (sizeof(cpu_context_t) - offsetof(cpu_context_t, s0))
#endif


static inline void *hal_cpuGetUserSP(cpu_context_t *ctx)
{
	__u32 sp = ctx->psp;

	if (sp == 0u) {
		/* Missing or corrupted stack pointer in context */
		return NULL;
	}

	/* psp points to the hw-saved frame on the user stack */
	sp += SIZE_HWCTX;

#if FPU_SUPPORT
	if ((ctx->irq_ret == 0u) || ((ctx->irq_ret & EXC_RETURN_FTYPE) == 0u)) {
		/* Syscall entry assumes extended frame */
		sp += SIZE_HWFPUCTX;
	}
#endif
	if ((ctx->hwctx.psr & PSR_STKALIGN) != 0u) {
		sp += 4u;
	}

	return (void *)sp;
}

#endif /* _CPU_H_ */
