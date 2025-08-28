/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Raw syscalls interface
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _SYS_H_
#define _SYS_H_

/* Used instead of open(), which resolves the path using a lot of stack */
extern int sys_open(const char *filename, int oflag, ...);


#endif /* _SYS_H_ */
