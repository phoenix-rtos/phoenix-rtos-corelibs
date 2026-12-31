/*
 * Phoenix-RTOS
 *
 * libmtd unit tests - stand-in for libphoenix <sys/minmax.h> on the build host
 *
 * Copyright 2026 Phoenix Systems
 * Author: Marek Bialowas
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _LIBMTD_HOST_SYS_MINMAX_H_
#define _LIBMTD_HOST_SYS_MINMAX_H_


/* clang-format off */
#define min(a, b) ({ __typeof__(a) a_ = (a); __typeof__(b) b_ = (b); (a_ < b_) ? a_ : b_; })
/* clang-format on */


#endif
