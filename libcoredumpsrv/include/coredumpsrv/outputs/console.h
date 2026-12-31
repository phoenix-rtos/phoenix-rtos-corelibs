/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Console output - RLE + base64 encoded dump printed to the console device
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _COREDUMPSRV_OUTPUTS_CONSOLE_H_
#define _COREDUMPSRV_OUTPUTS_CONSOLE_H_

#include <coredumpsrv/output.h>

/*
 * NOTE: path has to be absolute and can't be a symlink. It's opened with a direct syscall
 * to save stack. A symlink is rejected with -ELOOP.
 */
typedef struct {
	unsigned long printSleepUs; /* delay after each printed line [us] */
	const char *path;           /* device to print to */
} coredump_console_opts_t;


extern const coredump_console_opts_t coredump_defaultConsoleOpts;


/* NULL opts selects coredump_defaultConsoleOpts, NULL content selects coredump_defaultContent */
int coredump_registerConsoleOutput(const coredump_console_opts_t *opts, const coredump_content_t *content);


#endif /* _COREDUMPSRV_OUTPUTS_CONSOLE_H_ */
