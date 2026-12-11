/*
 * Phoenix-RTOS
 *
 * libtinyaes internal configuration header
 *
 * Copyright 2026 by Phoenix Systems
 * Author: Andrzej Glowinski
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */


#ifndef _LIBTINYAES_INTERNAL_H_
#define _LIBTINYAES_INTERNAL_H_

/* This header is internal configuration of tinyaes compiled as a library */

#define CBC 1
#define ECB 1
#define CTR 1

#define AES128 1

/* Include external header to not deviate from original aes.c code */
#include "tinyaes/aes.h"

#endif
