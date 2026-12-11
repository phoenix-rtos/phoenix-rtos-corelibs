/*
 * Phoenix-RTOS
 *
 * libtinyaes - main header file from tiny-AES-c, modified to fit Phoenix-RTOS
 *
 * repo: https://github.com/kokke/tiny-AES-c
 * commit: 23856752fbd139da0b8ca6e471a13d5bcc99a08d
 *
 * SPDX-License-Identifier: Unlicense
 */

#ifndef _AES_H_
#define _AES_H_

#include <stdint.h>
#include <stddef.h>

#define AES_BLOCKLEN 16  // Block length in bytes - AES is 128b block only

#if 0
/* AES 256 */
#define AES_KEYLEN     32
#define AES_keyExpSize 240
/* AES 192 */
#define AES_KEYLEN     24
#define AES_keyExpSize 208
#endif

/* AES 128 */
#define AES_KEYLEN     16  // Key length in bytes
#define AES_keyExpSize 176

struct AES_ctx {
	uint8_t RoundKey[AES_keyExpSize];
	uint8_t Iv[AES_BLOCKLEN]; /* Needed for CBC/CTR primitives */
};

void AES_init_ctx(struct AES_ctx *ctx, const uint8_t *key);
void AES_init_ctx_iv(struct AES_ctx *ctx, const uint8_t *key, const uint8_t *iv);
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
