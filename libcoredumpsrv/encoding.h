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

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint32_t crc32_t;

#define LIB_CRC32_INIT 0xffffffff


#define LIB_CRC32POLY_LE 0xedb88320


static inline crc32_t enc_crc32NextByte(crc32_t crc, uint8_t byte)
{
	int b;

	crc ^= byte;
	for (b = 0; b < 8; b++) {
		crc = (crc >> 1) ^ (((crc & 1u) != 0u) ? LIB_CRC32POLY_LE : 0u);
	}
	return crc;
}


static inline crc32_t enc_crc32Finalize(crc32_t crc)
{
	return ~crc;
}


typedef struct {
	uint32_t buf;
	int bits; /* not encoded yet, in the least significant bits of buf, negative while padding */
} enc_base64_t;


static inline char enc_base64Char(uint32_t val)
{
	static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

	return table[val & 0x3fu];
}


static inline void enc_base64Init(enc_base64_t *ctx)
{
	ctx->buf = 0;
	ctx->bits = 0;
}


static inline void enc_base64Put(enc_base64_t *ctx, uint8_t byte)
{
	ctx->buf = (ctx->buf << 8) | byte;
	ctx->bits += 8;
}


/* Gets next character, false if more data is needed */
static inline bool enc_base64Get(enc_base64_t *ctx, char *c)
{
	if (ctx->bits < 6) {
		return false;
	}
	ctx->bits -= 6;
	*c = enc_base64Char(ctx->buf >> ctx->bits);
	return true;
}


/* Gets next character of the ending (remaining bits and padding), false if there are no more */
static inline bool enc_base64Finish(enc_base64_t *ctx, char *c)
{
	if (ctx->bits == 0) {
		return false;
	}
	if (ctx->bits > 0) {
		*c = enc_base64Char(ctx->buf << (6 - ctx->bits));
		ctx->bits -= 6;
	}
	else {
		*c = '=';
		ctx->bits += 2;
	}
	return true;
}

#endif /* _ENCODING_H_ */
