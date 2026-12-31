/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Settings device - optional runtime configuration of the server
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _COREDUMPSRV_CTRL_H_
#define _COREDUMPSRV_CTRL_H_

#include <stddef.h>

#include <coredumpsrv/settings.h>

/*
 * Settings device of a running server, see coredump_setSetting():
 *   mtSetAttr    - i.attr.type: coredumpSetting*, i.attr.val: value, i.data: output name, none for all outputs
 *   mtGetAttr    - i.attr.type: coredumpSetting*, i.data: output name, o.attr.val: value
 *   mtGetAttrAll - without o.data: o.attr.val: number of outputs,
 *                  with o.data: output names, COREDUMP_OUTPUT_NAME_SIZE each
 *   mtDevCtl     - i.data: "<output>\0<path>\0" - resend saved dump through the output
 */
#define COREDUMP_SETTINGS_DEV "/dev/coredumpctrl"


/* Creates COREDUMP_SETTINGS_DEV and starts its thread, call after coredump_init(). */
int coredump_ctrlStart(int priority, void *stack, size_t stacksz);


void coredump_ctrlStop(void);


#endif /* _COREDUMPSRV_CTRL_H_ */
