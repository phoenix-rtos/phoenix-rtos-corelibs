/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * RAM output - last dump kept raw in memory
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include <coredumpsrv/output.h>
#include <coredumpsrv/outputs/ram.h>

#include "encoding.h"
#include "outputs.h"

#define OUTPUT_NAME "RAM"

#define RAM_MAGIC 0x52444350U


/* Followed by the dump. Dump is considered valid only if both magic and CRC32 match */
typedef struct {
	uint32_t magic;
	uint32_t len;
	int32_t status; /* of the dump, -ENOSPC if it was cut to fit */
	uint32_t crc32; /* of len, status and the dump as stored (compressed) */
} ram_hdr_t;


typedef struct {
	volatile ram_hdr_t *hdr;
	volatile uint8_t *data;
	size_t capacity;
	const char *resendTo;
	unsigned long resendDelayUs;

	/* Current dump */
	size_t len;
	crc32_t crc;
	bool full;
} ram_ctx_t;


static crc32_t ram_crc(crc32_t crc, const volatile uint8_t *data, size_t len)
{
	size_t i;

	for (i = 0; i < len; i++) {
		crc = enc_crc32NextByte(crc, data[i]);
	}
	return crc;
}


static crc32_t ram_crcFinish(crc32_t crc, uint32_t len, int32_t status)
{
	crc = ram_crc(crc, (const uint8_t *)&len, sizeof(len));
	crc = ram_crc(crc, (const uint8_t *)&status, sizeof(status));
	return enc_crc32Finalize(crc);
}


static void ram_setMagic(ram_ctx_t *ram, uint32_t magic)
{
	/* Dump has to be in memory before it's marked as valid and marked as invalid before it's overwritten */
	__sync_synchronize();
	ram->hdr->magic = magic;
	__sync_synchronize();
}


static bool ram_isValid(const ram_ctx_t *ram)
{
	uint32_t len = ram->hdr->len;

	if ((ram->hdr->magic != RAM_MAGIC) || (len == 0) || (len > ram->capacity)) {
		return false;
	}
	return ram_crcFinish(ram_crc(LIB_CRC32_INIT, ram->data, len), len, ram->hdr->status) == ram->hdr->crc32;
}


static int ram_init(void *ctx)
{
	ram_ctx_t *ram = ctx;
	int ret;

	if ((ram->resendTo == NULL) || !ram_isValid(ram)) {
		return 0;
	}

	if (ram->resendDelayUs != 0) {
		(void)usleep(ram->resendDelayUs);
	}

	ret = _output_resendMem(ram->resendTo, ram->data, ram->hdr->len, ram->hdr->status);
	if (ret != 0) {
		coredump_printErr(OUTPUT_NAME " resend", ret);
	}
	return 0;
}


static int ram_begin(void *ctx, const coredump_general_t *crash)
{
	ram_ctx_t *ram = ctx;

	/* Kept in PHCD_PROC record of the dump */
	(void)crash;

	ram_setMagic(ram, 0);
	ram->len = 0;
	ram->crc = LIB_CRC32_INIT;
	ram->full = false;
	return 0;
}


static void ram_write(void *ctx, const uint8_t *data, size_t len)
{
	ram_ctx_t *ram = ctx;
	size_t i;

	if (len > ram->capacity - ram->len) {
		len = ram->capacity - ram->len;
		ram->full = true;
	}

	for (i = 0; i < len; i++) {
		ram->data[ram->len + i] = data[i];
	}
	ram->crc = ram_crc(ram->crc, data, len);
	ram->len += len;
}


static int ram_end(void *ctx, int status)
{
	ram_ctx_t *ram = ctx;

	if (ram->full) {
		status = -ENOSPC;
	}

	ram->hdr->len = (uint32_t)ram->len;
	ram->hdr->status = status;
	ram->hdr->crc32 = ram_crcFinish(ram->crc, (uint32_t)ram->len, status);
	ram_setMagic(ram, RAM_MAGIC);

	return ram->full ? -ENOSPC : 0;
}


int coredump_registerRamOutput(const coredump_ram_opts_t *opts, const coredump_content_t *content)
{
	static const coredump_output_ops_t ops = {
		.init = ram_init,
		.begin = ram_begin,
		.write = ram_write,
		.end = ram_end,
	};
	static ram_ctx_t ram;
	static bool registered;
	int ret;

	/* Single context - it's in use by the registered output */
	if (registered) {
		return -EEXIST;
	}

	if ((opts == NULL) || (opts->mem == NULL) || (opts->size <= sizeof(ram_hdr_t))) {
		return -EINVAL;
	}

	if ((opts->resendTo != NULL) && (strcmp(opts->resendTo, OUTPUT_NAME) == 0)) {
		return -EINVAL;
	}

	ram.hdr = opts->mem;
	ram.data = (volatile uint8_t *)opts->mem + sizeof(ram_hdr_t);
	ram.capacity = opts->size - sizeof(ram_hdr_t);
	ram.resendTo = opts->resendTo;
	ram.resendDelayUs = opts->resendDelayUs;

	ret = coredump_registerOutput(OUTPUT_NAME, &ops, &ram, content);
	registered = (ret == 0);
	return ret;
}
