/*
 * Phoenix-RTOS
 *
 * Coredump Server Library
 *
 * Settings device
 *
 * Copyright 2026 Phoenix Systems
 * Author: Jakub Klimek
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/msg.h>
#include <sys/threads.h>
#include <posix/utils.h>

#include <coredumpsrv/coredump.h>
#include <coredumpsrv/ctrl.h>

#include "outputs.h"
#include "sys.h"


static struct {
	oid_t dev;
	handle_t tid;
	bool started;
	volatile bool stopping;

	/* Settings thread buffers, kept off its stack */
	msg_t msg;
} ctrl_common;


/* Gets output name from message data, NULL if there is none */
static int ctrl_msgOutput(const msg_t *msg, const char **output)
{
	const char *data = msg->i.data;
	size_t size = msg->i.size;

	*output = NULL;
	if ((data == NULL) || (size == 0)) {
		return 0;
	}
	if (data[size - 1] != '\0') {
		return -EINVAL;
	}
	*output = data;
	return 0;
}


/*
 * Not inlined, to keep its stack frame separate.
 */
__attribute__((noinline)) static int ctrl_resend(const msg_t *msg)
{
	const char *data = msg->i.data, *outName, *path;
	size_t size = msg->i.size, outNameLen;
	int fd, ret;

	if ((data == NULL) || (size == 0) || (data[size - 1] != '\0')) {
		return -EINVAL;
	}
	outName = data;
	outNameLen = strlen(outName);
	if (outNameLen + 1 >= size) {
		return -EINVAL;
	}
	path = data + outNameLen + 1;

	do {
		fd = sys_open(path, O_RDONLY, 0);
	} while (fd == -EINTR);
	if (fd < 0) {
		return fd;
	}

	ret = output_resend(outName, fd);

	(void)close(fd);
	return ret;
}


static void ctrl_thread(void *arg)
{
	msg_t *msg = &ctrl_common.msg;
	const char *output;
	msg_rid_t rid;
	size_t val;
	int ret;

	(void)arg;

	for (;;) {
		ret = msgRecv(ctrl_common.dev.port, msg, &rid);
		if (ret < 0) {
			if (!ctrl_common.stopping) {
				coredump_printErr(COREDUMP_SETTINGS_DEV, ret);
			}
			break;
		}

		switch (msg->type) {
			case mtSetAttr:
				msg->o.err = ctrl_msgOutput(msg, &output);
				if ((msg->o.err == 0) && ((msg->i.attr.val < 0) || ((unsigned long long)msg->i.attr.val > SIZE_MAX))) {
					msg->o.err = -EINVAL;
				}
				if (msg->o.err == 0) {
					msg->o.err = coredump_setSetting(output, msg->i.attr.type, (size_t)msg->i.attr.val);
				}
				break;

			case mtGetAttr:
				msg->o.err = ctrl_msgOutput(msg, &output);
				if (msg->o.err == 0) {
					msg->o.err = coredump_getSetting(output, msg->i.attr.type, &val);
					msg->o.attr.val = (msg->o.err == 0) ? (long long)val : 0;
				}
				break;

			case mtGetAttrAll:
				/* Small o.data may be packed by the kernel to o.raw, which o.attr overlaps - it's set only without data */
				if (msg->o.data == NULL) {
					msg->o.attr.val = (long long)coredump_getOutputNames(NULL, 0);
				}
				else {
					(void)coredump_getOutputNames(msg->o.data, msg->o.size / COREDUMP_OUTPUT_NAME_SIZE);
				}
				msg->o.err = 0;
				break;

			case mtDevCtl:
				msg->o.err = ctrl_resend(msg);
				break;

			default:
				msg->o.err = -EOPNOTSUPP;
				break;
		}

		(void)msgRespond(ctrl_common.dev.port, msg, rid);
	}

	endthread();
}


static void ctrl_removeStaleDev(void)
{
	msg_t *msg = &ctrl_common.msg;
	oid_t oid;

	if (lookup(COREDUMP_SETTINGS_DEV, NULL, &oid) < 0) {
		return;
	}

	/* Live server responds with -EOPNOTSUPP, sending to a dead port fails */
	memset(msg, 0, sizeof(*msg));
	msg->type = mtStat;
	msg->oid = oid;
	if (msgSend(oid.port, msg) < 0) {
		(void)destroy_dev(COREDUMP_SETTINGS_DEV);
	}
}


int coredump_ctrlStart(int priority, void *stack, size_t stacksz)
{
	int ret;

	if (ctrl_common.started) {
		return -EALREADY;
	}
	ctrl_removeStaleDev();

	ret = portCreate(&ctrl_common.dev.port);
	if (ret < 0) {
		return ret;
	}
	ctrl_common.dev.id = 0;
	ret = create_dev(&ctrl_common.dev, COREDUMP_SETTINGS_DEV);
	if (ret < 0) {
		(void)portDestroy(ctrl_common.dev.port);
		return ret;
	}

	ctrl_common.stopping = false;
	ret = beginthreadex(ctrl_thread, priority, stack, stacksz, NULL, &ctrl_common.tid);
	if (ret < 0) {
		(void)portDestroy(ctrl_common.dev.port);
		(void)destroy_dev(COREDUMP_SETTINGS_DEV);
		return ret;
	}

	ctrl_common.started = true;
	return 0;
}


void coredump_ctrlStop(void)
{
	if (!ctrl_common.started) {
		return;
	}
	/* Thread exits when its port is destroyed */
	ctrl_common.stopping = true;
	(void)portDestroy(ctrl_common.dev.port);
	(void)threadJoin(ctrl_common.tid, 0);
	(void)destroy_dev(COREDUMP_SETTINGS_DEV);
	ctrl_common.started = false;
}
