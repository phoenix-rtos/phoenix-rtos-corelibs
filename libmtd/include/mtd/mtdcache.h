/*
 * Phoenix-RTOS
 *
 * Read cache for MTD devices
 *
 * Copyright 2026 Phoenix Systems
 * Author: Marek Bialowas
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _LIBMTD_MTDCACHE_H_
#define _LIBMTD_MTDCACHE_H_

#include <sys/types.h>
#include <storage/storage.h>


/*
 * Puts a cache of linesCnt lines in front of the MTD operations of the device and its partitions, which have to be added
 * before and share the operations. A whole line is read at once: lineSize has to be a power of two and a multiple of the
 * write size, so it is the page size for NAND and any larger unit for NOR. Only lines read without any ECC issue are
 * cached. They are read through strg, so a long operation on it (not on a partition) makes the readers of all the
 * partitions wait.
 */
int mtdcache_init(storage_t *strg, size_t lineSize, size_t linesCnt);


/* Restores the MTD operations of the driver, nobody may use the devices meanwhile. Does nothing without a cache */
void mtdcache_done(storage_t *strg);


/*
 * Has to be called when the flash is changed in another way than by the MTD operations (e.g. a raw write devctl), after
 * the change and without the locks taken by the read operation. The offset is absolute. Does nothing without a cache.
 */
void mtdcache_invalidate(storage_t *strg, off_t offs, size_t size);


#endif
