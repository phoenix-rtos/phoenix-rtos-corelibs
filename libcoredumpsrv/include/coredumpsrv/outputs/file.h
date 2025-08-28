/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * File output - dump saved to a file
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _COREDUMPSRV_OUTPUTS_FILE_H_
#define _COREDUMPSRV_OUTPUTS_FILE_H_

#include <stddef.h>
#include <coredumpsrv/output.h>


typedef struct {
	const char *path; /* directory for dump files */
	size_t maxFiles;  /* zero for unlimited */
} coredump_file_opts_t;


extern const coredump_file_opts_t coredump_defaultFileOpts;


/* NULL opts selects coredump_defaultFileOpts, NULL content selects coredump_defaultContent */
int coredump_registerFileOutput(const coredump_file_opts_t *opts, const coredump_content_t *content);


#endif /* _COREDUMPSRV_OUTPUTS_FILE_H_ */
