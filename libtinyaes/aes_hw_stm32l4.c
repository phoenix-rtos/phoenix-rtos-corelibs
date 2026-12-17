/*
 * Phoenix-RTOS
 *
 * Non-thread safe implementation of libtinyaes API using hardware-assisted libaes
 *
 * Copyright 2020, 2022 Phoenix Systems
 * Author: Daniel Sawka
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>

#include "aes.h"

/* FIXME - unfortunate compiling order, corelibs depends on devices.
 * Just provide HW AES API directly for now */
// #include <libmulti/libaes.h>
#include "aes_hw_stm32l4.h"

/**************************** WARNING ******************************/
/* This implementation uses a hardware peripheral to perform       */
/* cryptographic operations and is NOT thread safe. Access is not  */
/* synchronized due to performance (avoiding locking/msg overhead) */
/* and compatibility (retaining the same libtinyaes API) reasons.  */
/* If used in a multi-threaded environment, be sure to use         */
/* application-level locking or other means of synchronization.    */
/*******************************************************************/


static unsigned int is_initialized = 0;

static void AES_init(void)
{
	if (!is_initialized) {
		is_initialized = 1;
		libaes_init();
	}
}

/* Save flag on the end of the RoundKey - it's unused after 2*keyByteLen */
#define keyDerivedFlagOffset (sizeof(((struct AES_ctx *)0)->RoundKey) - 1)


static inline void setIv(struct AES_ctx *ctx, const uint8_t *iv)
{
	memcpy(ctx->Iv, iv, AES_BLOCKLEN);
}


void AES_ctx_set_iv(struct AES_ctx *ctx, const uint8_t *iv)
{
	AES_init();
	setIv(ctx, iv);
}


int AES_init_ctx_keyLen(struct AES_ctx *ctx, const uint8_t *key, enum AES_keyLen keyLen)
{
	if (keyLen == AES_keyLen__192) {
		return -1;
	}

	AES_init();
	ctx->keyLen = keyLen;

	const int keyByteLen = keyLen == AES_keyLen__256 ? 32 : 16;
	memcpy(&ctx->RoundKey[0], key, keyByteLen);
	ctx->RoundKey[keyDerivedFlagOffset] = 0x0;
	return 0;
}


int AES_init_ctx_iv_keyLen(struct AES_ctx *ctx, const uint8_t *key, enum AES_keyLen keyLen, const uint8_t *iv)
{
	int ret = AES_init_ctx_keyLen(ctx, key, keyLen);
	setIv(ctx, iv);
	return ret;
}


void AES_init_ctx(struct AES_ctx *ctx, const uint8_t *key)
{
	(void)AES_init_ctx_keyLen(ctx, key, AES_keyLen__128);
}


void AES_init_ctx_iv(struct AES_ctx *ctx, const uint8_t *key, const uint8_t *iv)
{
	(void)AES_init_ctx_iv_keyLen(ctx, key, AES_keyLen__128, iv);
}


static int AESkeyLen2STMkeyLen(enum AES_keyLen keyLen)
{
	switch (keyLen) {
		case AES_keyLen__256:
			return aes_256;
		case AES_keyLen__128:
			return aes_128;
		case AES_keyLen__192:
		default:
			/* Should never happen, defaults to aes_128 */
			assert(0);
			return aes_128;
	}
}


static void process_buffer(struct AES_ctx *ctx, int mode, int dir, uint8_t *buf, uint32_t length)
{
	uintptr_t i;
	const int stmKeylen = AESkeyLen2STMkeyLen(ctx->keyLen);
	const int keyByteLen = stmKeylen == aes_256 ? 32 : 16;

	if (dir == aes_decrypt && mode != aes_ctr) {
		if (ctx->RoundKey[keyDerivedFlagOffset] == 0x0) {
			libaes_setKey(&ctx->RoundKey[0], stmKeylen);
			libaes_deriveDecryptionKey();
			libaes_getKey(&ctx->RoundKey[keyByteLen + 1], stmKeylen);
			ctx->RoundKey[keyDerivedFlagOffset] = 0x1;
		}
		else {
			libaes_setKey(&ctx->RoundKey[keyByteLen + 1], stmKeylen);
		}
	}
	else {
		libaes_setKey(&ctx->RoundKey[0], stmKeylen);
	}

	libaes_prepare(mode, dir);

	for (i = 0; i < length; i += AES_BLOCKLEN) {
		libaes_processBlock(buf, buf);
		buf += AES_BLOCKLEN;
	}

	libaes_unprepare();
}

#if defined(ECB) && (ECB == 1)

void AES_ECB_encrypt(struct AES_ctx *ctx, uint8_t *buf)
{
	process_buffer(ctx, aes_ecb, aes_encrypt, buf, AES_BLOCKLEN);
}

void AES_ECB_decrypt(struct AES_ctx *ctx, uint8_t *buf)
{
	process_buffer(ctx, aes_ecb, aes_decrypt, buf, AES_BLOCKLEN);
}

#endif  // #if defined(ECB) && (ECB == 1)


#if defined(CBC) && (CBC == 1)

void AES_CBC_encrypt_buffer(struct AES_ctx *ctx, uint8_t *buf, size_t length)
{
	libaes_setIv(ctx->Iv);
	process_buffer(ctx, aes_cbc, aes_encrypt, buf, length);
	libaes_getIv(ctx->Iv);
}

void AES_CBC_decrypt_buffer(struct AES_ctx *ctx, uint8_t *buf, size_t length)
{
	libaes_setIv(ctx->Iv);
	process_buffer(ctx, aes_cbc, aes_decrypt, buf, length);
	libaes_getIv(ctx->Iv);
}

#endif  // #if defined(CBC) && (CBC == 1)


#if defined(CTR) && (CTR == 1)

void AES_CTR_xcrypt_buffer(struct AES_ctx *ctx, uint8_t *buf, size_t length)
{
	libaes_setIv(ctx->Iv);
	process_buffer(ctx, aes_ctr, aes_encrypt, buf, length);
	libaes_getIv(ctx->Iv);
}

#endif  // #if defined(CTR) && (CTR == 1)
