/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Phoenix Coredump format definitions
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _COREDUMPSRV_PHCD_H_
#define _COREDUMPSRV_PHCD_H_

#include <stdint.h>


#define PHCD_MAGIC   "PHCD"
#define PHCD_VERSION 1

/* phcd_hdr_t.comp */
#define PHCD_COMP_NONE 0
#define PHCD_COMP_RLE  1

/* phcd_hdr_t.flags */
#define PHCD_F_64BIT (1u << 0) /* addresses are 8 bytes, 4 bytes otherwise */
#define PHCD_F_BE    (1u << 1) /* big-endian, little-endian otherwise */


/* Coredump Header */
typedef struct {
	char magic[4];     /* PHCD_MAGIC */
	uint8_t version;   /* PHCD_VERSION */
	uint8_t flags;     /* PHCD_F_* */
	uint16_t machine;  /* ELF e_machine */
	uint8_t comp;      /* PHCD_COMP_*, applies to every byte after the header */
	uint8_t compParam; /* codec-specific, 0 if unused */
} __attribute__((packed)) phcd_hdr_t;


/* Record header */
typedef struct {
	uint32_t len;  /* payload length */
	uint8_t type;  /* PHCD_* */
	uint8_t flags; /* type-specific */
} __attribute__((packed)) phcd_rec_t;


/* clang-format off */
enum {
	PHCD_END = 0,    /* phcd_end_t */
	PHCD_PROC = 1,   /* phcd_proc_t */
	PHCD_RELOC = 2,  /* coredump_reloc_t[] - NOMMU load address of each PT_LOAD of the executable */
	PHCD_THREAD = 3, /* coredump_thread_t as provided by the kernel, FP state left out with PHCD_THR_NOFP */
	PHCD_MEM = 4,    /* phcd_mem_t */
};
/* clang-format on */


/* PHCD_END payload */
typedef struct {
	int32_t status; /* 0 or negative errno if the dump is incomplete */
	uint32_t crc32; /* of the uncompressed dump up to this field, including the header */
} __attribute__((packed)) phcd_end_t;


/* PHCD_PROC payload */
typedef struct {
	uint32_t pid;
	uint32_t signo;
	char path[]; /* up to the end of the record, no NUL */
} __attribute__((packed)) phcd_proc_t;


/* PHCD_MEM payload */
typedef struct {
	uintptr_t vaddr;
	uint8_t data[]; /* up to the end of the record */
} __attribute__((packed)) phcd_mem_t;


/* PHCD_THREAD flags */
#define PHCD_THR_NOCTX   (1u << 0) /* no user context (-ENODATA), registers are zero */
#define PHCD_THR_PARTIAL (1u << 1) /* partial user context (-EFAULT) */
#define PHCD_THR_NOFP    (1u << 2) /* FP state left out of cpu_context_t (FP context not dumped) */

/* PHCD_MEM flags */
#define PHCD_MEM_STACK     (1u << 0) /* stack memory */
#define PHCD_MEM_TRUNCATED (1u << 1) /* stack shortened by maxStackSize */


#endif /* _COREDUMPSRV_PHCD_H_ */
