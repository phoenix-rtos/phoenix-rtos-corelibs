/*
 * Phoenix-RTOS
 *
 * AES128-GCM encryption, decryption and signing
 *
 * Copyright 2023, 2026 Phoenix Systems
 * Authors: Jan Wiśniewski, Mateusz Kobak
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef AES_GCM_H
#define AES_GCM_H

#include <stdint.h>
#include <stddef.h>

#include <tinyaes/aes.h>


/* AES context initialization
 *
 * This calls AES_init_ctx_keyLen so aes_ctx can be uninitialized here.
 *
 * @param[in]     key              aes key
 * @param[in]     keyLen           enum for aes key len
 */
int AES_GCM_keyLen_init(struct AES_ctx *aes_ctx, const uint8_t *key, enum AES_keyLen keyLen);


/* AES context initialization
 *
 * This calls AES_init_ctx_keyLen so aes_ctx can be uninitialized here.
 *
 * @param[in]     key              16 byte (128 bit) aes key
 */
static inline void AES_GCM_init(struct AES_ctx *aes_ctx, const uint8_t key[16])
{
	AES_GCM_keyLen_init(aes_ctx, key, AES_keyLen__128);
}


/* Calculate GCM MAC
 *
 * @param[in]  aad,aad_len      additional data (authenticated not encrypted)
 * @param[in]  ctext,ctext_len  ciphertext (authenticated and encrypted)
 * @param[out] tag_out          16 byte tag
 */
void AES_GCM_mac(struct AES_ctx *aes_ctx, const uint8_t *iv12, const uint8_t *aad, size_t aad_len, const uint8_t *ctext, size_t ctext_len, uint8_t *tag_out);


/* Calculate GCM MAC with additional data given in chunks
 *
 * The additional data is the concatenation of all chunks, in order. Chunks may have
 * any length (no block alignment needed); an empty chunk (len 0) may be NULL.
 *
 * @param[in]  aad_chunks,aad_chunk_lens  additional data chunks and their lengths
 * @param[in]  aad_chunk_cnt              number of entries in aad_chunks/aad_chunk_lens
 * @param[in]  ctext,ctext_len            ciphertext (authenticated and encrypted)
 * @param[out] tag_out                    16 byte tag
 */
void AES_GCM_macChunked(struct AES_ctx *aes_ctx, const uint8_t *iv12, const uint8_t *const aad_chunks[], const size_t aad_chunk_lens[], size_t aad_chunk_cnt, const uint8_t *ctext, size_t ctext_len, uint8_t *tag_out);


/* Encrypt / Decrypt data inplace
 *
 * Maximum xtext length supported by this implementations is
 * (2^32 - 2) * 16 bytes
 *
 * @param[in]     iv12             12 byte (96 bit) initialization vector
 * @param[in,out] xtext,xtext_len  signed ciphertext
 */
void AES_GCM_crypt(struct AES_ctx *aes_ctx, const uint8_t *iv12, uint8_t *xtext, size_t xtext_len);


#endif /* end of AES_GCM_H */
