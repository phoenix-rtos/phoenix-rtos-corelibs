/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Settings shared by the server and its clients
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _COREDUMPSRV_SETTINGS_H_
#define _COREDUMPSRV_SETTINGS_H_


/* Maximum length of output name, including terminating NUL */
#define COREDUMP_OUTPUT_NAME_SIZE 16


/* Dumped memory, value of coredumpSettingMemScope */
enum {
	COREDUMP_MEM_NONE,
	COREDUMP_MEM_EXC_STACK,
	COREDUMP_MEM_ALL_STACKS,
	COREDUMP_MEM_ALL
};


/* Settings of every output, changeable at runtime */
enum {
	coredumpSettingEnabled,      /* 0 or 1 */
	coredumpSettingMaxThreads,   /* zero for unlimited */
	coredumpSettingMaxStackSize, /* zero for unlimited */
	coredumpSettingMemScope,     /* COREDUMP_MEM_* */
	coredumpSettingFpContext,    /* 0 or 1 */
	coredumpSettingCount
};


/* Names of settings and their values in text form */
static const char *const coredump_settingNames[coredumpSettingCount] = {
	[coredumpSettingEnabled] = "ENABLED",
	[coredumpSettingMaxThreads] = "MAX_THREADS",
	[coredumpSettingMaxStackSize] = "MAX_STACK_SIZE",
	[coredumpSettingMemScope] = "MEM_SCOPE",
	[coredumpSettingFpContext] = "FP_CONTEXT",
};


static const char *const coredump_memScopeNames[COREDUMP_MEM_ALL + 1] = {
	[COREDUMP_MEM_NONE] = "NONE",
	[COREDUMP_MEM_EXC_STACK] = "EXC_STACK",
	[COREDUMP_MEM_ALL_STACKS] = "ALL_STACKS",
	[COREDUMP_MEM_ALL] = "ALL",
};


#endif /* _COREDUMPSRV_SETTINGS_H_ */
