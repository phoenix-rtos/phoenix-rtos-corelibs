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

#define HAL_ELF_MACHINE 0xB7


#ifndef __SOFTFP__
#define HAL_FP_OFFS0 offsetof(cpu_context_t, fpcr)
#define HAL_FP_SIZE0 (offsetof(cpu_context_t, psr) - offsetof(cpu_context_t, fpcr))
#endif


static inline void *hal_cpuGetUserSP(cpu_context_t *ctx)
{
	return (void *)ctx->sp;
}

#endif /* _CPU_H_ */
