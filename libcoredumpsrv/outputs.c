/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Registered outputs and settings
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/minmax.h>
#include <sys/threads.h>
#include <unistd.h>

#include <coredumpsrv/codec.h>
#include <coredumpsrv/phcd.h>

#include "cpu.h"
#include "outputs.h"


#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define PHCD_BYTE_ORDER 0
#else
#define PHCD_BYTE_ORDER PHCD_F_BE
#endif


const coredump_content_t coredump_defaultContent = {
	.maxThreads = 4,
	.maxStackSize = 0,
	.memScope = COREDUMP_MEM_ALL_STACKS,
	.fpContext = false,
};


static const coredump_general_t resendCrash = {
	.pid = -1,
	.tid = -1,
	.signo = 0,
	.path = "resend",
};


typedef struct {
	int fd;
	const volatile uint8_t *data;
	size_t len;
} resend_src_t;


/* Outputs and settings are changed by the settings thread - everything is done with mutex locked */
static struct {
	handle_t mutex;
	bool initialized;
	const coredump_codec_t *codec;
	coredump_output_t *outputs;       /* in registration order */
	uint8_t chunk[OUTPUT_CHUNK_SIZE]; /* kept off the thread stack */
	crc32_t crc32;
} output_common;


static void log_puts(const char *str)
{
	(void)write(STDERR_FILENO, str, strlen(str));
}


void coredump_printErr(const char *what, int err)
{
	log_puts("Coredump server: ");
	log_puts(what);
	log_puts(": ");
	log_puts(strerror(-err));
	log_puts("\n");
}


void output_lock(void)
{
	(void)mutexLock(output_common.mutex);
}


void output_unlock(void)
{
	(void)mutexUnlock(output_common.mutex);
}


void *_output_chunk(void)
{
	return output_common.chunk;
}


coredump_output_t *_output_list(void)
{
	return output_common.outputs;
}


/* Finds output named exactly as first len characters of name, which doesn't need to be terminated there */
static coredump_output_t *_output_find(const char *name, size_t len)
{
	coredump_output_t *out;

	for (out = output_common.outputs; out != NULL; out = out->next) {
		if ((strncmp(out->name, name, len) == 0) && (out->name[len] == '\0')) {
			return out;
		}
	}
	return NULL;
}


static int _output_add(const char *name, const coredump_output_ops_t *ops, void *ctx, const coredump_content_t *content)
{
	coredump_output_t *out, **last;

	if (_output_find(name, strlen(name)) != NULL) {
		return -EEXIST;
	}

	out = calloc(1, sizeof(*out));
	if (out == NULL) {
		return -ENOMEM;
	}
	out->name = name;
	out->ops = ops;
	out->ctx = ctx;
	out->content = *content;
	out->enabled = true;

	/* Appended to keep registration order */
	last = &output_common.outputs;
	while (*last != NULL) {
		last = &(*last)->next;
	}
	*last = out;
	return 0;
}


int coredump_registerOutput(const char *name, const coredump_output_ops_t *ops, void *ctx, const coredump_content_t *content)
{
	int ret;

	if (!output_common.initialized) {
		return -EPERM;
	}
	if (content == NULL) {
		content = &coredump_defaultContent;
	}
	if ((name == NULL) || (strlen(name) >= COREDUMP_OUTPUT_NAME_SIZE)) {
		return -EINVAL;
	}
	if ((ops == NULL) || (ops->begin == NULL) || (ops->write == NULL) || (ops->end == NULL) ||
			(content->memScope < COREDUMP_MEM_NONE) || (content->memScope > COREDUMP_MEM_ALL)) {
		return -EINVAL;
	}

	output_lock();
	ret = _output_add(name, ops, ctx, content);
	output_unlock();
	return ret;
}


/* Checks value of coredumpSetting*, -ENOSYS for unknown setting */
static int setting_check(int setting, size_t value)
{
	switch (setting) {
		case coredumpSettingEnabled:
		case coredumpSettingFpContext:
			return (value <= 1) ? 0 : -EINVAL;
		case coredumpSettingMaxThreads:
		case coredumpSettingMaxStackSize:
			return 0;
		case coredumpSettingMemScope:
			return (value <= COREDUMP_MEM_ALL) ? 0 : -EINVAL;
		default:
			return -ENOSYS;
	}
}


static int _setting_store(coredump_output_t *out, int setting, size_t value)
{
	switch (setting) {
		case coredumpSettingEnabled:
			out->enabled = (value != 0);
			break;
		case coredumpSettingMaxThreads:
			out->content.maxThreads = value;
			break;
		case coredumpSettingMaxStackSize:
			out->content.maxStackSize = value;
			break;
		case coredumpSettingMemScope:
			out->content.memScope = (int)value;
			break;
		case coredumpSettingFpContext:
			out->content.fpContext = (value != 0);
			break;
		default:
			break;
	}
	return 0;
}


static size_t _setting_load(const coredump_output_t *out, int setting)
{
	switch (setting) {
		case coredumpSettingEnabled:
			return out->enabled ? 1 : 0;
		case coredumpSettingMaxThreads:
			return out->content.maxThreads;
		case coredumpSettingMaxStackSize:
			return out->content.maxStackSize;
		case coredumpSettingMemScope:
			return (size_t)out->content.memScope;
		case coredumpSettingFpContext:
			return out->content.fpContext ? 1 : 0;
		default:
			return 0;
	}
}


static bool output_check(const coredump_output_t *out, int err)
{
	if (err != 0) {
		coredump_printErr(out->name, err);
	}
	return err == 0;
}


int output_initAll(void)
{
	coredump_output_t *out;
	int ret;

	if (!output_common.initialized) {
		return -EPERM;
	}

	output_lock();
	ret = (output_common.outputs != NULL) ? 0 : -ENODEV;
	for (out = output_common.outputs; out != NULL; out = out->next) {
		if (out->enabled && (out->ops->init != NULL)) {
			out->enabled = output_check(out, out->ops->init(out->ctx));
		}
	}
	output_unlock();
	return ret;
}


static void _output_crc(const uint8_t *data, size_t len)
{
	crc32_t crc = output_common.crc32;
	size_t i;

	for (i = 0; i < len; i++) {
		crc = enc_crc32NextByte(crc, data[i]);
	}
	output_common.crc32 = crc;
}


void _output_write(const void *data, size_t len)
{
	_output_crc(data, len);
	output_common.codec->write(data, len);
}


void _output_writeRegion(const void *data, size_t len)
{
	const uint8_t *buf = data;
	size_t n;

	while (len > 0) {
		/* Copy first - CRC and compression must get the same data even if buf is written to by other process */
		n = min(len, sizeof(output_common.chunk));
		if (buf != NULL) {
			memcpy(output_common.chunk, buf, n);
			buf += n;
		}
		else {
			memset(output_common.chunk, 0, n);
		}
		_output_write(output_common.chunk, n);
		len -= n;
	}
}


bool _output_begin(coredump_output_t *out, const coredump_general_t *crash)
{
	const phcd_hdr_t hdr = {
		.magic = PHCD_MAGIC,
		.version = PHCD_VERSION,
		.flags = ((sizeof(void *) == 8) ? PHCD_F_64BIT : 0) | PHCD_BYTE_ORDER,
		.machine = HAL_ELF_MACHINE,
		.comp = output_common.codec->id,
		.compParam = output_common.codec->param,
	};

	if (!out->enabled || !output_check(out, out->ops->begin(out->ctx, crash))) {
		return false;
	}
	output_common.crc32 = LIB_CRC32_INIT;

	/* Tells how to decompress the rest, so it bypasses the codec */
	_output_crc((const uint8_t *)&hdr, sizeof(hdr));
	out->ops->write(out->ctx, (const uint8_t *)&hdr, sizeof(hdr));

	output_common.codec->begin(out->ops->write, out->ctx);
	return true;
}


void _output_end(coredump_output_t *out, int status)
{
	const phcd_rec_t rec = { .type = PHCD_END, .len = sizeof(phcd_end_t) };
	phcd_end_t end = { .status = status };

	_output_write(&rec, sizeof(rec));
	_output_write(&end.status, sizeof(end.status));
	end.crc32 = enc_crc32Finalize(output_common.crc32);
	_output_write(&end.crc32, sizeof(end.crc32));
	output_common.codec->finish();
	(void)output_check(out, out->ops->end(out->ctx, status));
}


static ssize_t _resend_read(resend_src_t *src)
{
	ssize_t n;
	size_t i;

	if (src->data == NULL) {
		do {
			n = read(src->fd, output_common.chunk, sizeof(output_common.chunk));
		} while ((n < 0) && (errno == EINTR));
		return (n < 0) ? -errno : n;
	}

	n = (ssize_t)min(src->len, sizeof(output_common.chunk));
	for (i = 0; i < (size_t)n; i++) {
		output_common.chunk[i] = src->data[i];
	}
	src->data += n;
	src->len -= (size_t)n;
	return n;
}


static int _resend_dump(coredump_output_t *out, resend_src_t *src, int status)
{
	ssize_t n;
	int ret;

	ret = out->ops->begin(out->ctx, &resendCrash);
	if (ret != 0) {
		return ret;
	}
	while ((n = _resend_read(src)) > 0) {
		out->ops->write(out->ctx, output_common.chunk, (size_t)n);
	}
	ret = out->ops->end(out->ctx, (n < 0) ? (int)n : status);
	return (n < 0) ? (int)n : ret;
}


int output_resend(const char *name, int fd)
{
	resend_src_t src = { .fd = fd };
	coredump_output_t *out;
	int ret;

	output_lock();
	out = _output_find(name, strlen(name));
	ret = (out != NULL) ? _resend_dump(out, &src, 0) : -ENODEV;
	output_unlock();
	return ret;
}


int _output_resendMem(const char *name, const volatile uint8_t *data, size_t len, int status)
{
	resend_src_t src = { .fd = -1, .data = data, .len = len };
	coredump_output_t *out = _output_find(name, strlen(name));
	int ret = 0;

	if (out == NULL) {
		return -ENODEV;
	}
	if (out->ops->init != NULL) {
		ret = out->ops->init(out->ctx);
	}
	return (ret == 0) ? _resend_dump(out, &src, status) : ret;
}


int output_init(const coredump_codec_t *codec)
{
	int err;

	if (codec == NULL) {
		return -EINVAL;
	}
	if (output_common.initialized) {
		return -EALREADY;
	}
	err = mutexCreate(&output_common.mutex);
	if (err < 0) {
		return err;
	}
	output_common.codec = codec;
	output_common.initialized = true;
	return 0;
}


int coredump_setSetting(const char *output, int setting, size_t value)
{
	coredump_output_t *out;
	int ret;

	if (!output_common.initialized) {
		return -EPERM;
	}
	/* Checked first, so that all outputs are changed or none */
	ret = setting_check(setting, value);
	if (ret != 0) {
		return ret;
	}

	output_lock();
	if ((output == NULL) || (*output == '\0')) {
		for (out = output_common.outputs; out != NULL; out = out->next) {
			ret = _setting_store(out, setting, value);
		}
	}
	else {
		out = _output_find(output, strlen(output));
		if (out != NULL) {
			ret = _setting_store(out, setting, value);
		}
		else {
			ret = -ENODEV;
		}
	}
	output_unlock();
	return ret;
}


int coredump_getSetting(const char *output, int setting, size_t *value)
{
	coredump_output_t *out;
	int ret = 0;

	if (!output_common.initialized) {
		return -EPERM;
	}
	if (setting_check(setting, 0) == -ENOSYS) {
		return -ENOSYS;
	}

	output_lock();
	out = (output != NULL) ? _output_find(output, strlen(output)) : NULL;
	if (out != NULL) {
		*value = _setting_load(out, setting);
	}
	else {
		ret = -ENODEV;
	}
	output_unlock();
	return ret;
}


size_t coredump_getOutputNames(char (*names)[COREDUMP_OUTPUT_NAME_SIZE], size_t cnt)
{
	coredump_output_t *out;
	size_t n = 0;

	if (!output_common.initialized) {
		return 0;
	}

	output_lock();
	for (out = output_common.outputs; out != NULL; out = out->next) {
		if (n < cnt) {
			/* Length is checked at registration */
			strcpy(names[n], out->name);
		}
		n++;
	}
	output_unlock();
	return n;
}
