/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Binary data text encoding
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _ENCODING_H_
#define _ENCODING_H_

#include <stddef.h>
#include <stdint.h>

typedef uint32_t crc32_t;

#define LIB_CRC32_INIT 0xffffffff


crc32_t enc_crc32NextByte(crc32_t crc, uint8_t byte);


crc32_t enc_crc32Finalize(crc32_t crc);


typedef struct {
	uint32_t buf;
	int bits;
	char outBuf[3];
} lib_base64_ctx;


void enc_base64Init(lib_base64_ctx *ctx);


size_t enc_base64EncodeByte(lib_base64_ctx *ctx, const uint8_t byte);


size_t enc_base64Finalize(lib_base64_ctx *ctx);

#endif /* _ENCODING_H_ */
