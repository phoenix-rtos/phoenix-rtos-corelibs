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
#include <pthread.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/minmax.h>
#include <unistd.h>

#include "log.h"
#include "outputs.h"

#define OUTPUT_CHUNK_SIZE 32

const coredump_content_t coredump_defaultContent = {
	.maxThreads = 4,
	.maxStackSize = 0,
	.memScope = COREDUMP_MEM_ALL_STACKS,
	.fpContext = false,
};


/* Outputs and settings are changed by the settings thread - everything is done with mutex locked */
static struct {
	pthread_mutex_t mutex;
	bool initialized;
	coredump_output_t *outputs;       /* in registration order */
	uint8_t chunk[OUTPUT_CHUNK_SIZE]; /* kept off the thread stack */
} output_common;


void output_lock(void)
{
	(void)pthread_mutex_lock(&output_common.mutex);
}


void output_unlock(void)
{
	(void)pthread_mutex_unlock(&output_common.mutex);
}


coredump_output_t *output_list(void)
{
	return output_common.outputs;
}


/* Finds output named exactly as first len characters of name, which doesn't need to be terminated there */
static coredump_output_t *output_find(const char *name, size_t len)
{
	coredump_output_t *out;

	for (out = output_common.outputs; out != NULL; out = out->next) {
		if ((strncmp(out->name, name, len) == 0) && (out->name[len] == '\0')) {
			return out;
		}
	}
	return NULL;
}


static int output_add(const char *name, const coredump_output_ops_t *ops, void *ctx, const coredump_content_t *content)
{
	coredump_output_t *out, **last;

	if (output_find(name, strlen(name)) != NULL) {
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
	ret = output_add(name, ops, ctx, content);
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


static void setting_store(coredump_output_t *out, int setting, size_t value)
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
}


static size_t setting_load(const coredump_output_t *out, int setting)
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


int output_initAll(void)
{
	coredump_output_t *out;
	int ret;

	if (!output_common.initialized) {
		PRINT_ERR("coredump_init() not called\n");
		return -EPERM;
	}

	output_lock();
	ret = (output_common.outputs != NULL) ? 0 : -ENODEV;
	for (out = output_common.outputs; out != NULL; out = out->next) {
		if (out->enabled && (out->ops->init != NULL) && (out->ops->init(out->ctx) != 0)) {
			PRINT_ERR("Failed to initialize output %s, disabling it\n", out->name);
			out->enabled = false;
		}
	}
	output_unlock();

	if (ret != 0) {
		PRINT_ERR("No output registered\n");
	}
	return ret;
}


void output_write(coredump_output_t *out, const void *data, size_t len)
{
	const uint8_t *buf = data;
	size_t i;

	for (i = 0; i < len; i++) {
		out->crc32 = enc_crc32NextByte(out->crc32, buf[i]);
	}
	out->ops->write(out->ctx, buf, len);
}


void output_writeRegion(const void *data, size_t len)
{
	const uint8_t *buf = data;
	coredump_output_t *out;
	size_t n;

	while (len > 0) {
		/* Copy first - outputs and their CRCs must get the same data even if buf is written to by other process */
		n = min(len, sizeof(output_common.chunk));
		memcpy(output_common.chunk, buf, n);

		for (out = output_common.outputs; out != NULL; out = out->next) {
			if (out->inRegion) {
				output_write(out, output_common.chunk, n);
			}
		}
		buf += n;
		len -= n;
	}
}


bool output_beginAll(const coredump_general_t *crash)
{
	coredump_output_t *out;
	bool any = false;

	for (out = output_common.outputs; out != NULL; out = out->next) {
		out->active = false;
		out->inRegion = false;
		out->threadCnt = 0;
		if (!out->enabled || (out->ops->begin(out->ctx, crash) != 0)) {
			continue;
		}
		out->active = true;
		out->crc32 = LIB_CRC32_INIT;
		out->threadCnt = crash->threadCnt;
		if (out->content.maxThreads != 0) {
			out->threadCnt = min(out->threadCnt, out->content.maxThreads);
		}
		any = true;
	}
	return any;
}


/* CRC32 is verified when the dump is printed with "--print-elf" */
void output_endAll(bool complete)
{
	coredump_output_t *out;
	crc32_t crc;

	for (out = output_common.outputs; out != NULL; out = out->next) {
		if (!out->active) {
			continue;
		}
		if (complete) {
			crc = enc_crc32Finalize(out->crc32);
			output_write(out, &crc, sizeof(crc));
		}
		out->ops->end(out->ctx, complete);
		out->active = false;
		out->inRegion = false;
	}
}


int output_resend(const char *name, const coredump_general_t *crash, int fd)
{
	coredump_output_t *out;
	ssize_t n;
	int ret;

	output_lock();
	out = output_find(name, strlen(name));
	if (out == NULL) {
		ret = -ENODEV;
	}
	else {
		ret = out->ops->begin(out->ctx, crash);
		if (ret == 0) {
			while ((n = read(fd, output_common.chunk, sizeof(output_common.chunk))) != 0) {
				if (n > 0) {
					out->ops->write(out->ctx, output_common.chunk, n);
				}
				else if (errno != EINTR) {
					break;
				}
			}
			out->ops->end(out->ctx, n == 0);
			ret = (n == 0) ? 0 : -EIO;
		}
	}
	output_unlock();
	return ret;
}


int output_init(void)
{
	int err;

	if (output_common.initialized) {
		return -EALREADY;
	}
	err = pthread_mutex_init(&output_common.mutex, NULL);
	if (err != 0) {
		return -err;
	}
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
			setting_store(out, setting, value);
		}
	}
	else {
		out = output_find(output, strlen(output));
		if (out != NULL) {
			setting_store(out, setting, value);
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
	out = (output != NULL) ? output_find(output, strlen(output)) : NULL;
	if (out != NULL) {
		*value = setting_load(out, setting);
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
