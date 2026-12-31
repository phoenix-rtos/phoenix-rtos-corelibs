#
# Makefile for mtd library
#
# Copyright 2022 Phoenix Systems
#
# This file is part of Phoenix-RTOS.
#
# %LICENSE%
#


LOCAL_DIR := $(call my-dir)
NAME := libmtd
DEPS := libstorage libcache
LOCAL_SRCS := mtd.c mtdcache.c
LOCAL_HEADERS_DIR := include

# the build host has no libphoenix: the unit tests bring stand-ins for its headers
ifeq ($(TARGET_FAMILY), host)
DEPS := libcache
LOCAL_CFLAGS := -I$(LOCAL_DIR)tests/host -Ilibstorage/include
endif

include $(static-lib.mk)
