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

#define HAL_ELF_MACHINE 0x03


#define HAL_FP_OFFS0 offsetof(cpu_context_t, fpuContext)
#define HAL_FP_SIZE0 sizeof(fpu_context_t)


static inline void *hal_cpuGetUserSP(cpu_context_t *ctx)
{
	return (void *)ctx->esp;
}

#endif /* _CPU_H_ */
