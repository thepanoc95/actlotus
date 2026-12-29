#include <actual/service.h>
#include <actual/kthread.h>
#include <actual/mm.h>
#include <actual/string.h>
#include <actual/console.h>
#include <actual/errno.h>

struct service {
	struct service *next;
	char name[IPC_NAME_MAX];
	int port;
	ipc_handler_t handler;
};

static struct service *services;
static int service_seq;

static void service_thread(void *arg)
{
	struct service *s = arg;
	struct ipc_message req, reply;
	for (;;) {
		int rv = ipc_recv(s->port, &req, 0);
		if (rv)
			continue;
		memset(&reply, 0, sizeof(reply));
		reply.type = req.type;
		reply.status = 0;
		if (s->handler)
			s->handler(&req, &reply);
		if (req.reply_port && !(req.flags & IPC_F_ASYNC) &&
		    !(reply.flags & IPC_F_NO_REPLY))
			ipc_reply(&req, &reply);
	}
}

static struct service *find_service(const char *name)
{
	struct service *s;
	for (s = services; s; s = s->next)
		if (strcmp(s->name, name) == 0)
			return s;
	return NULL;
}

int service_create(const char *name, ipc_handler_t handler)
{
	struct service *s;
	char portname[IPC_NAME_MAX];
	int port, tid;
	size_t n;
	if (!name || !handler)
		return -EINVAL;
	if (find_service(name))
		return -EEXIST;
	s = kzalloc(sizeof(*s));
	if (!s)
		return -ENOMEM;
	strlcpy(s->name, name, sizeof(s->name));
	s->handler = handler;
	n = strlcpy(portname, "svc.", sizeof(portname));
	strlcpy(portname + n, name, sizeof(portname) - n);
	port = ipc_port_create(portname, 0);
	if (port < 0) {
		kfree(s);
		return port;
	}
	{
		char tname[KTHREAD_NAME_MAX];
		size_t tn = strlcpy(tname, name, sizeof(tname));
		if (tn >= sizeof(tname))
			tname[sizeof(tname) - 1] = '\0';
		tid = kthread_create(tname, service_thread, s);
	}
	if (tid < 0) {
		ipc_port_destroy(port);
		kfree(s);
		return -ENOMEM;
	}
	s->port = port;
	s->next = services;
	services = s;
	(void)service_seq;
	return port;
}

int service_port(const char *name)
{
	struct service *s = find_service(name);
	return s ? s->port : -ENOENT;
}

int service_register_handler(const char *name, ipc_handler_t handler)
{
	struct service *s = find_service(name);
	if (!s)
		return -ENOENT;
	s->handler = handler;
	return 0;
}
