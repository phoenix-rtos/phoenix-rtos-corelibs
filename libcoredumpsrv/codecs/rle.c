/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * RLE compression
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <coredumpsrv/codec.h>
#include <coredumpsrv/phcd.h>

#define RLE_MARKER  0xfe
#define RLE_MIN_RUN 4

/* Run length is encoded in 7-bit groups, least significant first, high bit set when more groups follow */
#define RLE_LEN_BITS 7
#define RLE_LEN_MASK 0x7f
#define RLE_LEN_MORE 0x80


static struct {
	coredump_codecSink_t sink;
	void *ctx;
	size_t count;
	uint8_t last; /* byte of the current run, any value is valid with count 0 */
} rle_common;


/* Emits run of cnt bytes in one write */
static void rle_flush(size_t cnt, uint8_t byte)
{
	uint8_t buf[2 + ((sizeof(size_t) * 8 + RLE_LEN_BITS - 1) / RLE_LEN_BITS)]; /* marker, length, byte */
	uint8_t *p = buf;

	if ((cnt >= RLE_MIN_RUN) || ((byte == RLE_MARKER) && (cnt != 0))) {
		*p++ = RLE_MARKER;
		for (; cnt > RLE_LEN_MASK; cnt >>= RLE_LEN_BITS) {
			*p++ = (uint8_t)cnt | RLE_LEN_MORE;
		}
		*p++ = (uint8_t)cnt;
		cnt = 1; /* byte of the run follows its length */
	}
	for (; cnt != 0; cnt--) {
		*p++ = byte; /* shorter runs (up to RLE_MIN_RUN - 1) are copied */
	}
	if (p != buf) {
		rle_common.sink(rle_common.ctx, buf, (size_t)(p - buf));
	}
}


static void rle_begin(coredump_codecSink_t sink, void *ctx)
{
	rle_common.sink = sink;
	rle_common.ctx = ctx;
	rle_common.count = 0;
}


static void rle_write(const uint8_t *data, size_t len)
{
	size_t cnt = rle_common.count, i;
	uint8_t last = rle_common.last;

	for (i = 0; i < len; i++) {
		if (data[i] != last) {
			rle_flush(cnt, last);
			cnt = 0;
			last = data[i];
		}
		cnt++;
	}
	rle_common.count = cnt;
	rle_common.last = last;
}


static void rle_finish(void)
{
	rle_flush(rle_common.count, rle_common.last);
}


const coredump_codec_t coredump_rleCodec = {
	.id = PHCD_COMP_RLE,
	.begin = rle_begin,
	.write = rle_write,
	.finish = rle_finish,
};
