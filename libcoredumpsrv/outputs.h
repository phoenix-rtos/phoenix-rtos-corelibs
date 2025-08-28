/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Registered outputs and settings
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _OUTPUTS_H_
#define _OUTPUTS_H_

#include <stdbool.h>
#include <stddef.h>
#include <coredumpsrv/coredump.h>
#include <coredumpsrv/output.h>

#include "encoding.h"


typedef struct coredump_output {
	struct coredump_output *next;
	const char *name;
	const coredump_output_ops_t *ops;
	void *ctx;

	coredump_content_t content;
	bool enabled;

	/* Current dump */
	bool active;       /* Dumping current crash */
	bool inRegion;     /* Receives currently processed memory region - see output_writeRegion() */
	size_t regionSize; /* Part of the region dumped by this output */
	size_t threadCnt;
	size_t currentOffset;
	crc32_t crc32;
} coredump_output_t;


/* Called by coredump_init(), -EALREADY if called again */
int output_init(void);


/* Initializes enabled outputs, the ones that fail are disabled (can be enabled again with settings).
 * Fails if coredump_init() wasn't called or no output is registered. */
int output_initAll(void);


/* Sends saved dump read from fd to output name as is (it already ends with CRC32), -ENODEV for unknown output */
int output_resend(const char *name, const coredump_general_t *crash, int fd);


/* Locks outputs and settings, which are changed by the settings thread. Functions below require the lock. */
void output_lock(void);


void output_unlock(void);


/* All registered outputs in registration order */
coredump_output_t *output_list(void);


/* Starts all enabled outputs, returns false if none is active */
bool output_beginAll(const coredump_general_t *crash);


/* Ends all active outputs, complete dump is terminated with CRC32 of its content */
void output_endAll(bool complete);


/* Passes data to single output */
void output_write(coredump_output_t *out, const void *data, size_t len);


/* Passes crashed process memory to outputs with inRegion set */
void output_writeRegion(const void *data, size_t len);


#endif /* _OUTPUTS_H_ */
