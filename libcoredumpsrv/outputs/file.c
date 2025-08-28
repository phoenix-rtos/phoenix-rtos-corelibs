/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * File output
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/msg.h>
#include <time.h>
#include <unistd.h>

#include <coredumpsrv/output.h>
#include <coredumpsrv/outputs/file.h>

#define OUTPUT_NAME "FILE"

#define FILE_PATH_SIZE 256

#define FILE_ROOTFS_WAIT_US    1000U
#define FILE_ROOTFS_TIMEOUT_US (10U * 1000U)

#define FILE_SAME_NAME_MAX 10U


typedef struct {
	const char *savepath;
	size_t maxFiles;

	/* Current dump */
	FILE *fp;
	int err;
	char path[FILE_PATH_SIZE];
} file_ctx_t;


static int file_makeDir(const char *path)
{
	return ((mkdir(path, 0) != 0) && (errno != EEXIST)) ? -errno : 0;
}


static int file_countFiles(const char *dirPath)
{
	struct dirent *entry;
	int fileCount = 0;
	DIR *dir;

	dir = opendir(dirPath);
	if (dir == NULL) {
		return -errno;
	}

	while ((entry = readdir(dir)) != NULL) {
		if (entry->d_type == DT_REG) {
			fileCount++;
		}
	}
	(void)closedir(dir);
	return fileCount;
}


/* Creates directory for dumps, waits for root filesystem first */
static int file_init(void *ctx)
{
	file_ctx_t *file = ctx;
	unsigned long waited = 0;
	oid_t oid;

	/* Wait for filesystem */
	while (lookup("/", NULL, &oid) < 0) {
		if (waited >= FILE_ROOTFS_TIMEOUT_US) {
			return -ETIMEDOUT;
		}
		(void)usleep(FILE_ROOTFS_WAIT_US);
		waited += FILE_ROOTFS_WAIT_US;
	}
	return file_makeDir(file->savepath);
}


/* Sets file->path to "<savepath>/<name>!<signo>@<time>[.n].core" */
static int file_makePath(file_ctx_t *file, const char *name, int signo, unsigned long long now)
{
	const size_t limit = (file->maxFiles != 0U) ? file->maxFiles : FILE_SAME_NAME_MAX;
	unsigned int n;
	int len;

	for (n = 0; n < limit; n++) {
		if (n == 0) {
			len = snprintf(file->path, sizeof(file->path), "%s/%s!%d@%llu.core", file->savepath, name, signo, now);
		}
		else {
			len = snprintf(file->path, sizeof(file->path), "%s/%s!%d@%llu.%u.core", file->savepath, name, signo, now, n);
		}
		if ((len < 0) || ((size_t)len >= sizeof(file->path))) {
			return -ENAMETOOLONG;
		}

		if (access(file->path, F_OK) != 0) {
			return (errno == ENOENT) ? 0 : -errno;
		}
	}

	return -EEXIST;
}


static int file_begin(void *ctx, const coredump_general_t *crash)
{
	file_ctx_t *file = ctx;
	const char *name;
	int ret, fileCount;

	ret = file_makeDir(file->savepath);
	if (ret != 0) {
		return ret;
	}

	fileCount = file_countFiles(file->savepath);
	if (fileCount < 0) {
		return fileCount;
	}
	if ((file->maxFiles > 0) && ((size_t)fileCount >= file->maxFiles)) {
		return -EMFILE;
	}

	name = strrchr(crash->path, '/');
	name = (name != NULL) ? (name + 1) : crash->path;

	ret = file_makePath(file, name, crash->signo, time(NULL));
	if (ret != 0) {
		return ret;
	}
	file->fp = fopen(file->path, "wb");
	if (file->fp == NULL) {
		return -errno;
	}
	file->err = 0;
	return 0;
}


static void file_write(void *ctx, const uint8_t *data, size_t len)
{
	file_ctx_t *file = ctx;

	if ((file->err == 0) && (fwrite(data, 1, len, file->fp) != len)) {
		file->err = -errno;
	}
}


static int file_end(void *ctx, int status)
{
	file_ctx_t *file = ctx;

	/* Kept in PHCD_END record of the dump */
	(void)status;

	if ((fclose(file->fp) != 0) && (file->err == 0)) {
		file->err = -errno;
	}
	file->fp = NULL;
	return file->err;
}


const coredump_file_opts_t coredump_defaultFileOpts = {
	.path = "/coredumps",
	.maxFiles = 0,
};


int coredump_registerFileOutput(const coredump_file_opts_t *opts, const coredump_content_t *content)
{
	static const coredump_output_ops_t ops = {
		.init = file_init,
		.begin = file_begin,
		.write = file_write,
		.end = file_end,
	};
	static file_ctx_t file;
	static bool registered;
	int ret;

	/* Single context - it's in use by the registered output */
	if (registered) {
		return -EEXIST;
	}
	if (opts == NULL) {
		opts = &coredump_defaultFileOpts;
	}

	if ((opts->path == NULL) || (*opts->path == '\0')) {
		return -EINVAL;
	}

	file.savepath = opts->path;
	file.maxFiles = opts->maxFiles;

	ret = coredump_registerOutput(OUTPUT_NAME, &ops, &file, content);
	registered = (ret == 0);
	return ret;
}
