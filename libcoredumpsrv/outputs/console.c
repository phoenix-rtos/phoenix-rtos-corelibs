/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Console output (base64 text encoding)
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
#include <sys/stat.h>

#include <coredumpsrv/coredump.h>
#include <coredumpsrv/output.h>
#include <coredumpsrv/outputs/console.h>

#include "encoding.h"
#include "sys.h"

#define OUTPUT_NAME "CONSOLE"

#define CONSOLE_DEV_WAIT_US    1000U
#define CONSOLE_DEV_TIMEOUT_US (100U * 1000U)

#define CONSOLE_OUTBUF_SIZE 128

#define COREDUMP_START      "\n_____________COREDUMP_START_____________\n"
#define COREDUMP_INCOMPLETE "\tincomplete: "
#define COREDUMP_END        "\n______________COREDUMP_END______________\n"


typedef struct {
	useconds_t printSleepUs;
	const char *path;
	int fd; /* opened path or STDERR_FILENO */

	/* Current dump */
	char outBuf[CONSOLE_OUTBUF_SIZE];
	size_t outCur;

	enc_base64_t b64;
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


static void console_putChar(console_ctx_t *console, char c)
{
	console->outBuf[console->outCur++] = c;
	if (console->outCur == sizeof(console->outBuf) - 1) {
		console->outBuf[console->outCur] = '\n';
		console->outCur = 0;
		console_print(console, console->outBuf, sizeof(console->outBuf));
	}
}


static bool console_isSymlink(int fd)
{
	struct stat st;

	return (fstat(fd, &st) == 0) && S_ISLNK(st.st_mode);
}


static int console_open(console_ctx_t *console, unsigned long timeoutUs)
{
	unsigned long waited = 0;
	int fd = 0;

	while (fd == 0) {
		/* Symlinks and relative paths aren't resolved to save stack */
		fd = sys_open(console->path, O_WRONLY | O_NOCTTY, 0);
		if ((fd == -EINTR) || ((fd == -ENOENT) && (waited < timeoutUs))) {
			fd = 0;
			(void)usleep(CONSOLE_DEV_WAIT_US);
			waited += CONSOLE_DEV_WAIT_US;
		}
	}

	if (fd < 0) {
		return fd;
	}

	if (console_isSymlink(fd)) {
		(void)close(fd);
		return -ELOOP;
	}

	console->fd = fd;
	return 0;
}


static int console_init(void *ctx)
{
	console_ctx_t *console = ctx;

	if ((console->path != NULL) && (console->fd == STDERR_FILENO)) {
		return console_open(console, CONSOLE_DEV_TIMEOUT_US);
	}
	return 0;
}


static int console_begin(void *ctx, const coredump_general_t *crash)
{
	console_ctx_t *console = ctx;
	unsigned int signo = crash->signo;
	char tail[16];
	size_t n = sizeof(tail) - 2;
	int ret;

	if ((console->fd == STDERR_FILENO) && (console->path != NULL)) {
		/* Console device created after init(), output enabled at runtime or failed write */
		ret = console_open(console, 0);
		if (ret < 0) {
			coredump_printErr(console->path, ret);
			/* The dump is printed to stderr */
		}
	}

	console->outCur = 0;
	enc_base64Init(&console->b64);

	tail[sizeof(tail) - 2] = ';';
	tail[sizeof(tail) - 1] = '\n';
	do {
		tail[--n] = (char)('0' + (signo % 10U));
		signo /= 10U;
	} while (signo != 0U);
	tail[--n] = ' ';
	tail[--n] = ':';

	console_print(console, COREDUMP_START, sizeof(COREDUMP_START) - 1);
	console_print(console, crash->path, strnlen(crash->path, sizeof(crash->path)));
	console_print(console, tail + n, sizeof(tail) - n);
	return 0;
}


static void console_write(void *ctx, const uint8_t *data, size_t len)
{
	console_ctx_t *console = ctx;
	size_t i;
	char c;

	for (i = 0; i < len; i++) {
		enc_base64Put(&console->b64, data[i]);
		while (enc_base64Get(&console->b64, &c)) {
			console_putChar(console, c);
		}
	}
}


static int console_end(void *ctx, int status)
{
	console_ctx_t *console = ctx;
	const char *err;
	char c;

	while (enc_base64Finish(&console->b64, &c)) {
		console_putChar(console, c);
	}

	if (console->outCur > 0) {
		console->outBuf[console->outCur++] = '\n';
		console_print(console, console->outBuf, console->outCur);
	}

	if (status != 0) {
		err = strerror(-status);
		console_print(console, COREDUMP_INCOMPLETE, sizeof(COREDUMP_INCOMPLETE) - 1);
		console_print(console, err, strlen(err));
	}

	console_print(console, COREDUMP_END, sizeof(COREDUMP_END) - 1);
	return 0;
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
