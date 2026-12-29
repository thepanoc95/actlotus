#ifndef _ACTUAL_USER_IPC_H
#define _ACTUAL_USER_IPC_H

#include <stdint.h>
#include <stddef.h>

/*
 * Userspace message-passing interface.  It mirrors the kernel's
 * include/actual/ipc.h message layout but uses fixed-width types and a
 * stable ABI so programs and drivers built with rc scripts never depend
 * on kernel-internal names or headers.
 */
#define ACTUAL_IPC_DATA_MAX 512
#define ACTUAL_IPC_NAME_MAX 32

/* Message flags (kept in sync with the kernel IPC contract). */
#define ACTUAL_IPC_F_ASYNC    0x0001u
#define ACTUAL_IPC_F_NO_REPLY 0x0002u
#define ACTUAL_IPC_F_ONEWAY   0x0004u
#define ACTUAL_IPC_F_ERROR    0x0008u

/* Port creation flags. */
#define ACTUAL_PORT_CREATE    0x0001u

struct actual_ipc_message {
	uint32_t type;
	uint32_t flags;
	uint32_t sender_tid;
	uint32_t reply_port;
	uint32_t length;
	int32_t  status;
	uint8_t  data[ACTUAL_IPC_DATA_MAX];
};

typedef long actual_port_t;

/*
 * Port and message operations return a non-negative value on success or
 * a negative errno on failure (unlike the POSIX wrappers, which return
 * -1 and set errno).  timeout_ms == 0 waits indefinitely for recv/call.
 */
actual_port_t actual_port_create(const char *name, uint32_t flags);
actual_port_t actual_port_lookup(const char *name);
long actual_port_close(actual_port_t port);
long actual_port_send(actual_port_t port,
    const struct actual_ipc_message *msg, uint32_t timeout_ms);
long actual_port_recv(actual_port_t port, struct actual_ipc_message *msg,
    uint32_t timeout_ms);
long actual_port_call(actual_port_t port,
    const struct actual_ipc_message *req, struct actual_ipc_message *reply,
    uint32_t timeout_ms);
long actual_port_reply(const struct actual_ipc_message *req,
    const struct actual_ipc_message *reply);

#endif
