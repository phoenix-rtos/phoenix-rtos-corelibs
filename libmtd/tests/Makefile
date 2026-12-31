#
# Makefile for libmtd unit tests
#
# Copyright 2026 Phoenix Systems
# Author: Marek Bialowas
#
# SPDX-License-Identifier: BSD-3-Clause
#

# the stand-ins in host/ would hide the real headers, so the tests run on the build host only
ifeq ($(TARGET_FAMILY), host)
LOCAL_DIR := $(call my-dir)
NAME := test-mtdcache
LOCAL_SRCS := test_mtdcache.c
LOCAL_HEADERS_DIR := nothing
LOCAL_CFLAGS := -I$(LOCAL_DIR)host -Ilibstorage/include
DEP_LIBS := libmtd libcache
LIBS := unity

include $(test-binary.mk)
endif
