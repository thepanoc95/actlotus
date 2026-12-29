#ifndef ACTUAL_IPC_H
#define ACTUAL_IPC_H

#include <actual/types.h>

#define IPC_MAX_PORTS 64
#define IPC_MAX_QUEUE 32
#define IPC_DATA_MAX 512
#define IPC_NAME_MAX 32
#define IPC_MAX_WAITERS 8

/* Message flags */
#define IPC_F_ASYNC       0x0001u  /* sender does not expect a reply */
#define IPC_F_NO_REPLY    0x0002u  /* server should not send a reply */
#define IPC_F_ONEWAY      0x0004u
#define IPC_F_ERROR       0x0008u

struct ipc_message {
	u32 type;
	u32 flags;
	u32 sender_tid;
	u32 reply_port;
	u32 length;
	s32 status;              /* negative errno on error replies */
	u8 data[IPC_DATA_MAX];
};

void ipc_init(void);
int ipc_port_create(const char *name, u32 flags);
int ipc_port_destroy(int port);
int ipc_port_lookup(const char *name);
int ipc_port_name(int port, char *buf, size_t len);
int ipc_send(int port, const struct ipc_message *msg);
int ipc_recv(int port, struct ipc_message *msg, u32 timeout_ms);
int ipc_call(int port, const struct ipc_message *req, struct ipc_message *reply,
    u32 timeout_ms);
int ipc_reply(const struct ipc_message *req, const struct ipc_message *reply);
int ipc_pending(int port);
void ipc_stats(u32 *ports, u32 *messages, u32 *queued);

#endif
