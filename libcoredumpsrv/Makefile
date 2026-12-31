#
# Makefile for Phoenix-RTOS coredump_server
#
# Copyright 2026 Phoenix Systems
#

LOCAL_PATH := $(call my-dir)

NAME := libcoredumpsrv
SRCS := $(filter-out $(LOCAL_PATH)srv.c, $(wildcard $(LOCAL_PATH)*.c))
LOCAL_SRCS := outputs/console.c outputs/file.c outputs/ram.c codecs/none.c codecs/rle.c
LOCAL_CFLAGS := -Ilibcoredumpsrv -Ilibcoredumpsrv/hal/$(TARGET_SUFF)

ifneq (, $(filter imxrt117x imxrt106x imxrt105x, $(TARGET_SUBFAMILY)))
	LOCAL_CFLAGS += -DCPU_IMXRT
endif

include $(static-lib.mk)
