/*
 * Phoenix-RTOS
 *
 * libmtd unit tests - stand-in for libphoenix <sys/msg.h> on the build host
 *
 * Copyright 2026 Phoenix Systems
 * Author: Marek Bialowas
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _LIBMTD_HOST_SYS_MSG_H_
#define _LIBMTD_HOST_SYS_MSG_H_

#include <stdint.h>
#include <sys/types.h>


#ifndef EOK
#define EOK 0
#endif


typedef uintptr_t addr_t;


typedef struct {
	uint32_t port;
	uint64_t id;
} oid_t;


typedef struct _msg_t msg_t;


struct _attrAll;


#endif
