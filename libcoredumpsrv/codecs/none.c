/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * No compression
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <coredumpsrv/codec.h>
#include <coredumpsrv/phcd.h>


static struct {
	coredump_codecSink_t sink;
	void *ctx;
} none_common;


static void none_begin(coredump_codecSink_t sink, void *ctx)
{
	none_common.sink = sink;
	none_common.ctx = ctx;
}


static void none_write(const uint8_t *data, size_t len)
{
	none_common.sink(none_common.ctx, data, len);
}


static void none_finish(void)
{
}


const coredump_codec_t coredump_noneCodec = {
	.id = PHCD_COMP_NONE,
	.begin = none_begin,
	.write = none_write,
	.finish = none_finish,
};
