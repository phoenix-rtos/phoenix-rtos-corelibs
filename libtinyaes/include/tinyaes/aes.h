/*
 * Phoenix-RTOS
 *
 * libtinyaes - main header file from tiny-AES-c, modified to fit Phoenix-RTOS
 *
 * repo: https://github.com/kokke/tiny-AES-c
 * commit: 23856752fbd139da0b8ca6e471a13d5bcc99a08d
 *
 * Copyright 2026 Phoenix Systems
 * Author: Andrzej Glowinski
 *
 * SPDX-License-Identifier: Unlicense AND BSD-3-Clause
 */

#ifndef _AES_H_
#define _AES_H_

#include <stdint.h>
#include <stddef.h>

#define AES_BLOCKLEN 16  // Block length in bytes - AES is 128b block only

enum AES_keyLen {
	AES_keyLen__128 = 16,
	AES_keyLen__192 = 24,
	AES_keyLen__256 = 32
};

/* AES 256 or any key len */
#define AES_keyExpSize 240

#if 0
/* AES 192 */
#define AES_keyExpSize 208

/* AES 128 */
#define AES_keyExpSize 176
#endif

struct AES_ctx {
	uint8_t RoundKey[AES_keyExpSize];
	uint8_t Iv[AES_BLOCKLEN]; /* Needed for CBC/CTR primitives */
	enum AES_keyLen keyLen;   /* Needed for any key len */
};

/* Phoenix addition: any key len */
int AES_init_ctx_keyLen(struct AES_ctx *ctx, const uint8_t *key, enum AES_keyLen keyLen);
int AES_init_ctx_iv_keyLen(struct AES_ctx *ctx, const uint8_t *key, enum AES_keyLen keyLen, const uint8_t *iv);


static inline void AES_init_ctx(struct AES_ctx *ctx, const uint8_t *key)
{
	(void)AES_init_ctx_keyLen(ctx, key, AES_keyLen__128);
}

static inline void AES_init_ctx_iv(struct AES_ctx *ctx, const uint8_t *key, const uint8_t *iv)
{
	(void)AES_init_ctx_iv_keyLen(ctx, key, AES_keyLen__128, iv);
}

void AES_ctx_set_iv(struct AES_ctx *ctx, const uint8_t *iv);

/* NOTE: upstream constify ctx, left non-const due to aes_hw_stm32l4 */
// buffer size is exactly AES_BLOCKLEN bytes;
// you need only AES_init_ctx as IV is not used in ECB
// NB: ECB is considered insecure for most uses
void AES_ECB_encrypt(struct AES_ctx *ctx, uint8_t *buf);
void AES_ECB_decrypt(struct AES_ctx *ctx, uint8_t *buf);


// buffer size MUST be mutile of AES_BLOCKLEN;
// Suggest https://en.wikipedia.org/wiki/Padding_(cryptography)#PKCS7 for padding scheme
// NOTES: you need to set IV in ctx via AES_init_ctx_iv() or AES_ctx_set_iv()
//        no IV should ever be reused with the same key
void AES_CBC_encrypt_buffer(struct AES_ctx *ctx, uint8_t *buf, size_t length);
void AES_CBC_decrypt_buffer(struct AES_ctx *ctx, uint8_t *buf, size_t length);


// Same function for encrypting as for decrypting.
// IV is incremented for every block, and used after encryption as XOR-compliment for output
// Suggesting https://en.wikipedia.org/wiki/Padding_(cryptography)#PKCS7 for padding scheme
// NOTES: you need to set IV in ctx with AES_init_ctx_iv() or AES_ctx_set_iv()
//        no IV should ever be reused with the same key
void AES_CTR_xcrypt_buffer(struct AES_ctx *ctx, uint8_t *buf, size_t length);


#endif  // _AES_H_
