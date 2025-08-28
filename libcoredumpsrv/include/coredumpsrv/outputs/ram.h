/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * RAM output - last dump kept raw in memory
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _COREDUMPSRV_OUTPUTS_RAM_H_
#define _COREDUMPSRV_OUTPUTS_RAM_H_

#include <stddef.h>
#include <coredumpsrv/output.h>


typedef struct {
	/* Memory reserved for the dump. Recommended to be uncached (or written through) */
	void *mem;
	size_t size;

	const char *resendTo; /* registered output that gets the dump on init from memory if present */
	unsigned long resendDelayUs;
} coredump_ram_opts_t;


/* NULL content selects coredump_defaultContent, opts are required */
int coredump_registerRamOutput(const coredump_ram_opts_t *opts, const coredump_content_t *content);


#endif /* _COREDUMPSRV_OUTPUTS_RAM_H_ */
