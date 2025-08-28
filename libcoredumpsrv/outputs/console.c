/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Console output (RLE + base64 text encoding)
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <errno.h>
#include <fcntl.h>
#include <paths.h>
#include <string.h>
#include <unistd.h>

#include <coredumpsrv/output.h>
#include <coredumpsrv/outputs/console.h>

#include "encoding.h"
#include "log.h"

#define OUTPUT_NAME "CONSOLE"

#define CONSOLE_DEV_WAIT_US    1000U
#define CONSOLE_DEV_TIMEOUT_US (100U * 1000U)

#define CONSOLE_OUTBUF_SIZE 128

#define RLE_MARKER 0xFE

/* Run length is encoded in 7-bit groups, least significant first, high bit set when more groups follow */
#define RLE_LEN_BITS 7
#define RLE_LEN_MASK 0x7F
#define RLE_LEN_MORE 0x80

#define COREDUMP_START "\n_____________COREDUMP_START_____________\n"
#define COREDUMP_END   "\n______________COREDUMP_END______________\n"


typedef struct {
	useconds_t printSleepUs;
	const char *path;
	int fd; /* opened path or STDERR_FILENO */

	/* Current dump */
	char outBuf[CONSOLE_OUTBUF_SIZE];
	size_t outCur;

	uint8_t rleLast;
	size_t rleCount;

	lib_base64_ctx b64;
} console_ctx_t;


static void console_print(console_ctx_t *console, const char *data, size_t len)
{
	ssize_t n;

	while (len > 0) {
		n = write(console->fd, data, len);
		if (n < 0) {
			if (errno == EINTR) {
				continue;
			}
			if (console->fd != STDERR_FILENO) {
				/* Console device failed - print the rest of the dump to stderr */
				(void)close(console->fd);
				console->fd = STDERR_FILENO;
				continue;
			}
			break;
		}
		data += n;
		len -= n;
	}
	(void)usleep(console->printSleepUs);
}


static void console_writeBuf(console_ctx_t *console, const char *data, size_t len)
{
	size_t chunk;

	/* Last byte of outBuf is reserved for line break */
	while (console->outCur + len >= sizeof(console->outBuf) - 1) {
		chunk = sizeof(console->outBuf) - 1 - console->outCur;
		memcpy(console->outBuf + console->outCur, data, chunk);
		console->outBuf[sizeof(console->outBuf) - 1] = '\n';
		console_print(console, console->outBuf, sizeof(console->outBuf));
		data += chunk;
		len -= chunk;
		console->outCur = 0;
	}
	memcpy(console->outBuf + console->outCur, data, len);
	console->outCur += len;
}


static void console_encodeByte(console_ctx_t *console, const uint8_t byte)
{
	int n = enc_base64EncodeByte(&console->b64, byte);

	console_writeBuf(console, console->b64.outBuf, n);
}


static void console_encodeRleLength(console_ctx_t *console)
{
	uint8_t byte;

	while (console->rleCount > 0) {
		byte = console->rleCount & RLE_LEN_MASK;
		console->rleCount >>= RLE_LEN_BITS;
		if (console->rleCount > 0) {
			byte |= RLE_LEN_MORE;
		}
		console_encodeByte(console, byte);
	}
}


static void console_flushRun(console_ctx_t *console)
{
	if ((console->rleCount > 3) || ((console->rleLast == RLE_MARKER) && (console->rleCount > 0))) {
		console_encodeByte(console, RLE_MARKER);
		console_encodeRleLength(console);
		console_encodeByte(console, console->rleLast);
	}
	else {
		while (console->rleCount > 0) {
			console_encodeByte(console, console->rleLast);
			console->rleCount--;
		}
	}
}


static void console_putByte(console_ctx_t *console, uint8_t byte)
{
	if (console->rleLast == byte) {
		console->rleCount++;
		return;
	}
	console_flushRun(console);
	console->rleCount = 1;
	console->rleLast = byte;
}


static int console_init(void *ctx)
{
	console_ctx_t *console = ctx;
	unsigned long waited = 0;
	int fd;

	if (console->path == NULL) {
		return 0;
	}

	for (;;) {
		fd = open(console->path, O_WRONLY | O_NOCTTY);
		if (fd >= 0) {
			console->fd = fd;
			return 0;
		}
		if (errno == EINTR) {
			continue;
		}
		if ((errno != ENOENT) || (waited >= CONSOLE_DEV_TIMEOUT_US)) {
			break;
		}
		(void)usleep(CONSOLE_DEV_WAIT_US);
		waited += CONSOLE_DEV_WAIT_US;
	}

	PRINT_ERR("Can't open %s (%s)\n", console->path, strerror(errno));
	return 0;
}


static int console_begin(void *ctx, const coredump_general_t *crash)
{
	console_ctx_t *console = ctx;
	const char *sig = strsignal(crash->signo);
	int fd;

	/* Console device created after init() timeout, output enabled at runtime (without init()) or failed write */
	if ((console->fd == STDERR_FILENO) && (console->path != NULL)) {
		fd = open(console->path, O_WRONLY | O_NOCTTY);
		if (fd >= 0) {
			console->fd = fd;
		}
		else {
			PRINT_ERR("Can't open %s (%s)\n", console->path, strerror(errno));
		}
	}

	console->outCur = 0;
	console->rleLast = -1;
	console->rleCount = 0;
	enc_base64Init(&console->b64);

	console_print(console, COREDUMP_START, sizeof(COREDUMP_START) - 1);
	console_print(console, crash->path, strnlen(crash->path, sizeof(crash->path)));
	console_print(console, ": ", 2);
	console_print(console, sig, strlen(sig));
	console_print(console, ";\n", 2);
	return 0;
}


static void console_write(void *ctx, const uint8_t *data, size_t len)
{
	console_ctx_t *console = ctx;
	size_t i;

	for (i = 0; i < len; i++) {
		console_putByte(console, data[i]);
	}
}


static void console_end(void *ctx, bool complete)
{
	console_ctx_t *console = ctx;
	int n;

	/* Aborted dump is left without footer */
	if (!complete) {
		return;
	}

	console_flushRun(console);

	n = enc_base64Finalize(&console->b64);
	console_writeBuf(console, console->b64.outBuf, n);

	if (console->outCur > 0) {
		console->outBuf[console->outCur++] = '\n';
		console_print(console, console->outBuf, console->outCur);
	}

	console_print(console, COREDUMP_END, sizeof(COREDUMP_END) - 1);
}


const coredump_console_opts_t coredump_defaultConsoleOpts = {
	.printSleepUs = 10U * 1000U,
	.path = _PATH_CONSOLE,
};


int coredump_registerConsoleOutput(const coredump_console_opts_t *opts, const coredump_content_t *content)
{
	static const coredump_output_ops_t ops = {
		.init = console_init,
		.begin = console_begin,
		.write = console_write,
		.end = console_end,
	};
	static console_ctx_t console;
	static bool registered;
	int ret;

	/* Single context - it's in use by the registered output */
	if (registered) {
		return -EEXIST;
	}
	if (opts == NULL) {
		opts = &coredump_defaultConsoleOpts;
	}

	console.printSleepUs = opts->printSleepUs;
	console.path = opts->path;
	console.fd = STDERR_FILENO;

	ret = coredump_registerOutput(OUTPUT_NAME, &ops, &console, content);
	registered = (ret == 0);
	return ret;
}
