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
#include <coredumpsrv/codec.h>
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
} coredump_output_t;


/* Called by coredump_init(), -EALREADY if called again */
int output_init(const coredump_codec_t *codec);


/* Initializes enabled outputs */
int output_initAll(void);


/* Sends saved dump read from fd to output name as is (it already ends with CRC32), -ENODEV for unknown output */
int output_resend(const char *name, int fd);


/* Locks outputs and settings, which are changed by the settings thread. Functions below require the lock. */
void output_lock(void);


void output_unlock(void);


/* Sends dump saved in memory to output name as is, initializing the output first */
int _output_resendMem(const char *name, const volatile uint8_t *data, size_t len, int status);


/* Size of the chunk crashed process memory is copied through */
#define OUTPUT_CHUNK_SIZE 32


/* Chunk buffer, free while the records other than PHCD_MEM are written */
void *_output_chunk(void);


/* All registered outputs in registration order */
coredump_output_t *_output_list(void);


/* Starts dump on output with the PHCD header, false if it's disabled or skips this crash */
bool _output_begin(coredump_output_t *out, const coredump_general_t *crash);


/* Ends dump with PHCD_END record carrying status and CRC32 of the uncompressed stream */
void _output_end(coredump_output_t *out, int status);


/* Passes data to the output selected by _output_begin(), compressed by the codec */
void _output_write(const void *data, size_t len);


/* Passes crashed process memory to the same output, zeros if data is NULL */
void _output_writeRegion(const void *data, size_t len);


#endif /* _OUTPUTS_H_ */
