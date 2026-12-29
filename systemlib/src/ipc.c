#include "internal.h"
#include <actual/ipc.h>
#include <actual/service.h>

actual_port_t actual_port_create(const char *name, uint32_t flags)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->port_create == NULL)
		return -ENOSYS;
	return (actual_port_t)ops->port_create(name, flags);
}

actual_port_t actual_port_lookup(const char *name)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->port_lookup == NULL)
		return -ENOSYS;
	return (actual_port_t)ops->port_lookup(name);
}

long actual_port_close(actual_port_t port)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->port_close == NULL)
		return -ENOSYS;
	return ops->port_close((long)port);
}

long actual_port_send(actual_port_t port,
    const struct actual_ipc_message *msg, uint32_t timeout_ms)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->port_send == NULL)
		return -ENOSYS;
	return ops->port_send((long)port, msg, timeout_ms);
}

long actual_port_recv(actual_port_t port, struct actual_ipc_message *msg,
    uint32_t timeout_ms)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->port_recv == NULL)
		return -ENOSYS;
	return ops->port_recv((long)port, msg, timeout_ms);
}

long actual_port_call(actual_port_t port,
    const struct actual_ipc_message *req, struct actual_ipc_message *reply,
    uint32_t timeout_ms)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->port_call == NULL)
		return -ENOSYS;
	return ops->port_call((long)port, req, reply, timeout_ms);
}

long actual_port_reply(const struct actual_ipc_message *req,
    const struct actual_ipc_message *reply)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->port_reply == NULL)
		return -ENOSYS;
	return ops->port_reply(req, reply);
}
