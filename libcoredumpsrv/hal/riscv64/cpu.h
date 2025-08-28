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
#include <phoenix/arch/riscv64/context.h>

#define HAL_ELF_MACHINE 0xF3

struct pr_regs {
	__u64 sepc;
	__u64 ra;
	__u64 sp;
	__u64 gp;
	__u64 tp;
	__u64 t0;
	__u64 t1;
	__u64 t2;
	__u64 s0;
	__u64 s1;
	__u64 a0;
	__u64 a1;
	__u64 a2;
	__u64 a3;
	__u64 a4;
	__u64 a5;
	__u64 a6;
	__u64 a7;
	__u64 s2;
	__u64 s3;
	__u64 s4;
	__u64 s5;
	__u64 s6;
	__u64 s7;
	__u64 s8;
	__u64 s9;
	__u64 s10;
	__u64 s11;
	__u64 t3;
	__u64 t4;
	__u64 t5;
	__u64 t6;
} __attribute__((packed, aligned(8)));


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


/* FP context as stored in the note - at offset 20, so not 8-byte aligned */
typedef cpu_fpContext_t __attribute__((aligned(1))) note_fpContext_t;


struct elf_thread_fp {
	Elf32_Nhdr nhdr;
	char name[8];
	note_fpContext_t fpCtx;
} __attribute__((packed));


struct elf_proc_fp {
};

#endif /* _CPU_H_ */
