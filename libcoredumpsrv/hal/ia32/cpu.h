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
#include <phoenix/arch/ia32/context.h>

#define HAL_ELF_MACHINE 0x03

struct pr_regs {
	__u32 ebx;
	__u32 ecx;
	__u32 edx;
	__u32 esi;
	__u32 edi;
	__u32 ebp;
	__u32 eax;
	__u32 ds;
	__u32 es;
	__u32 fs;
	__u32 gs;
	__u32 pad;
	__u32 eip;
	__u32 cs;
	__u32 eflags;
	__u32 esp;
	__u32 ss;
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
	fpu_context_t fpuContext;
};


struct elf_proc_fp {
};

#endif /* _CPU_H_ */
