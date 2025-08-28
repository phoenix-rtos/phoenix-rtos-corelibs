/*
 * Phoenix-RTOS
 *
 * Coredump server library
 * Architecture specific structures
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _CPU_H_
#define _CPU_H_

#include "elf.h"
#include <phoenix/types.h>
#include <phoenix/arch/aarch64/context.h>

#define HAL_ELF_MACHINE 0xB7

struct pr_regs {
	__u64 x[31]; /* General purpose registers */
	__u64 sp;
	__u64 pc;
	__u64 psr;
};


struct elf_prstatus {
	struct elf_siginfo {
		int si_signo;
		int si_code;
		int si_errno;
	} pr_info;
	short pr_cursig;
	unsigned long pr_sigpend;
	unsigned long pr_sighold;
	pid_t pr_pid;
	pid_t pr_ppid;
	pid_t pr_pgrp;
	pid_t pr_sid;
	struct timeval {
		long tv_sec;
		long tv_usec;
	} pr_utime;
	struct timeval pr_stime;
	struct timeval pr_cutime;
	struct timeval pr_cstime;
	struct pr_regs pr_reg;
	int pr_fpvalid;
};


struct elf_thread_fp {
	Elf32_Nhdr nhdr;
	char name[8];

	struct {
		__u64 freg[2 * 32];
		__u32 fpsr;
		__u32 fpcr;
		__u64 pad;
	} fpuContext;
} __attribute__((packed));


struct elf_proc_fp {
};

#endif /* _CPU_H_ */
