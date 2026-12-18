/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Architecture specific definitions
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _HAL_H_
#define _HAL_H_

#include "cpu.h"
#include <coredumpsrv/output.h>


typedef struct elf_prstatus elf_prstatus;

typedef struct elf_thread_fp elf_thread_fp;

typedef struct elf_proc_fp elf_proc_fp;


int hal_fillPrStatus(cpu_context_t *ctx, elf_prstatus *prstatus);


void hal_createThreadFpNotes(cpu_context_t *ctx, elf_thread_fp *buff);


size_t hal_threadFpNotesSize(const coredump_content_t *opts);


void hal_createProcFpNotes(elf_proc_fp *buff);


size_t hal_procFpNotesSize(const coredump_content_t *opts);


void *hal_cpuGetUserSP(cpu_context_t *ctx);


#endif /* _HAL_H_ */
