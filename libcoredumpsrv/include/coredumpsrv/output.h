/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Output interface
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _COREDUMPSRV_OUTPUT_H_
#define _COREDUMPSRV_OUTPUT_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <phoenix/coredump.h>
#include <coredumpsrv/settings.h>


/* What gets dumped - configured separately for each output */
typedef struct {
	size_t maxThreads;   /* zero for unlimited */
	size_t maxStackSize; /* zero for unlimited */
	int memScope;        /* COREDUMP_MEM_* */
	bool fpContext;
} coredump_content_t;


extern const coredump_content_t coredump_defaultContent;


typedef struct {
	/* Optional. Called once for enabled output when server starts, nonzero return disables the output */
	int (*init)(void *ctx);

	/* Starts output of a new dump. Nonzero return skips the output for this crash */
	int (*begin)(void *ctx, const coredump_general_t *crash);

	/* Outputs next part of the dump */
	void (*write)(void *ctx, const uint8_t *data, size_t len);

	/* Ends dump started with successful begin(), complete is false if the dump was aborted */
	void (*end)(void *ctx, bool complete);
} coredump_output_ops_t;


/* NULL content selects coredump_defaultContent */
int coredump_registerOutput(const char *name, const coredump_output_ops_t *ops, void *ctx, const coredump_content_t *content);


#endif /* _COREDUMPSRV_OUTPUT_H_ */
