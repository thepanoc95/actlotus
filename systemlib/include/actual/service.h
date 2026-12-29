#ifndef _ACTUAL_SERVICE_H
#define _ACTUAL_SERVICE_H

#include <actual/ipc.h>

/*
 * Name-service helpers layered on the port namespace.  Names live in the
 * kernel (or backend) port registry so a program can find a service such
 * as a VFS, block device or network stack by name.
 */
actual_port_t actual_service_register(const char *name, uint32_t flags);
actual_port_t actual_service_lookup(const char *name);
long actual_service_call(const char *name,
    const struct actual_ipc_message *req, struct actual_ipc_message *reply,
    uint32_t timeout_ms);

#endif
