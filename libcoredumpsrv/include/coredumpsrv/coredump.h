/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _COREDUMPSRV_COREDUMP_H_
#define _COREDUMPSRV_COREDUMP_H_

#include <stddef.h>
#include <coredumpsrv/codec.h>
#include <coredumpsrv/settings.h>

/* Server-wide options */
typedef struct {
	size_t maxMemChunk; /* size of a single memory mapping, zero for unlimited */
} coredump_opts_t;


extern const coredump_opts_t coredump_defaultOpts;


/* NULL opts selects coredump_defaultOpts */
int coredump_init(const coredump_opts_t *opts, const coredump_codec_t *codec);


int coredump_setSetting(const char *output, int setting, size_t value);


int coredump_getSetting(const char *output, int setting, size_t *value);


size_t coredump_getOutputNames(char (*names)[COREDUMP_OUTPUT_NAME_SIZE], size_t cnt);


int coredump_serverthr(void);


void coredump_printErr(const char *what, int err);


#endif /* _COREDUMPSRV_COREDUMP_H_ */
