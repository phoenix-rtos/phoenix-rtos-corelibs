/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Compression of dumps
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _COREDUMPSRV_CODEC_H_
#define _COREDUMPSRV_CODEC_H_

#include <stddef.h>
#include <stdint.h>


/* Takes compressed data, which may be passed in chunks of any size */
typedef void (*coredump_codecSink_t)(void *ctx, const uint8_t *data, size_t len);


typedef struct {
	uint8_t id;
	uint8_t param;

	/* Starts new stream passed to sink, state left by the previous one is discarded */
	void (*begin)(coredump_codecSink_t sink, void *ctx);

	/* Compresses data, which is valid only during the call */
	void (*write)(const uint8_t *data, size_t len);

	/* Passes the rest of the compressed stream to sink */
	void (*finish)(void);
} coredump_codec_t;


extern const coredump_codec_t coredump_noneCodec;


extern const coredump_codec_t coredump_rleCodec;


#endif /* _COREDUMPSRV_CODEC_H_ */
