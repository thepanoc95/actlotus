#include <actual/service.h>

actual_port_t actual_service_register(const char *name, uint32_t flags)
{
	return actual_port_create(name, ACTUAL_PORT_CREATE | flags);
}

actual_port_t actual_service_lookup(const char *name)
{
	return actual_port_lookup(name);
}

long actual_service_call(const char *name,
    const struct actual_ipc_message *req, struct actual_ipc_message *reply,
    uint32_t timeout_ms)
{
	actual_port_t port = actual_port_lookup(name);
	long rv;

	if (port < 0)
		return port;
	rv = actual_port_call(port, req, reply, timeout_ms);
	(void)actual_port_close(port);
	return rv;
}
