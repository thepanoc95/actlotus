#ifndef ACTUAL_SERVICE_H
#define ACTUAL_SERVICE_H

#include <actual/types.h>
#include <actual/ipc.h>

/*
 * A service is an in-kernel thread that owns an IPC port.  New subsystems
 * can be moved out of the kernel later without changing this message ABI.
 */
typedef void (*ipc_handler_t)(const struct ipc_message *req,
    struct ipc_message *reply);

int service_create(const char *name, ipc_handler_t handler);
int service_port(const char *name);
int service_register_handler(const char *name, ipc_handler_t handler);

#endif
