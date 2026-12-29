#include <actual/ipc.h>
#include <actual/kthread.h>
#include <actual/time.h>
#include <actual/mm.h>
#include <actual/console.h>
#include <actual/string.h>
#include <actual/errno.h>
#include <actual/arch.h>

struct ipc_node {
	struct ipc_node *next;
	struct ipc_message msg;
};

struct ipc_port {
	int used;
	u32 flags;
	char name[IPC_NAME_MAX];
	struct ipc_node *head, *tail;
	u32 qlen;
	int waiters[IPC_MAX_WAITERS];
	int nwaiters;
	u32 rx_count, tx_count;
};

static struct ipc_port ports[IPC_MAX_PORTS];
static int reply_ports[KTHREAD_MAX];
static u32 total_messages;

void ipc_init(void)
{
	memset(ports, 0, sizeof(ports));
	memset(reply_ports, 0, sizeof(reply_ports));
	total_messages = 0;
	for (int i = 0; i < KTHREAD_MAX; i++)
		reply_ports[i] = -1;
}

static int valid_port_locked(int port)
{
	return port >= 0 && port < IPC_MAX_PORTS && ports[port].used;
}

static void wait_add_locked(struct ipc_port *p, int tid)
{
	for (int i = 0; i < p->nwaiters; i++)
		if (p->waiters[i] == tid)
			return;
	if (p->nwaiters < IPC_MAX_WAITERS)
		p->waiters[p->nwaiters++] = tid;
}

static void wait_remove_locked(struct ipc_port *p, int tid)
{
	for (int i = 0; i < p->nwaiters; i++) {
		if (p->waiters[i] == tid) {
			for (int j = i + 1; j < p->nwaiters; j++)
				p->waiters[j - 1] = p->waiters[j];
			p->nwaiters--;
			return;
		}
	}
}

static void wait_wake_one_locked(struct ipc_port *p)
{
	if (p->nwaiters > 0) {
		int tid = p->waiters[0];
		for (int i = 1; i < p->nwaiters; i++)
			p->waiters[i - 1] = p->waiters[i];
		p->nwaiters--;
		kthread_wake(tid);
	}
}

static int create_port_locked(const char *name, u32 flags)
{
	for (int i = 0; i < IPC_MAX_PORTS; i++) {
		if (!ports[i].used) {
			struct ipc_port *p = &ports[i];
			memset(p, 0, sizeof(*p));
			p->used = 1;
			p->flags = flags;
			if (name)
				strlcpy(p->name, name, IPC_NAME_MAX);
			for (int j = 0; j < KTHREAD_MAX; j++)
				if (reply_ports[j] == i)
					reply_ports[j] = -1;
			return i;
		}
	}
	return -ENOMEM;
}

int ipc_port_create(const char *name, u32 flags)
{
	arch_flags_t f = arch_irq_save();
	int rv = create_port_locked(name, flags);
	arch_irq_restore(f);
	return rv;
}

int ipc_port_destroy(int port)
{
	arch_flags_t f = arch_irq_save();
	struct ipc_port *p;
	struct ipc_node *n;
	if (!valid_port_locked(port)) {
		arch_irq_restore(f);
		return -EBADF;
	}
	p = &ports[port];
	if (p->nwaiters) {
		arch_irq_restore(f);
		return -EBUSY;
	}
	n = p->head;
	while (n) {
		struct ipc_node *next = n->next;
		kfree(n);
		n = next;
	}
	for (int i = 0; i < KTHREAD_MAX; i++)
		if (reply_ports[i] == port)
			reply_ports[i] = -1;
	memset(p, 0, sizeof(*p));
	arch_irq_restore(f);
	return 0;
}

int ipc_port_lookup(const char *name)
{
	arch_flags_t f;
	int rv = -ENOENT;
	if (!name)
		return -EINVAL;
	f = arch_irq_save();
	for (int i = 0; i < IPC_MAX_PORTS; i++) {
		if (ports[i].used && strcmp(ports[i].name, name) == 0) {
			rv = i;
			break;
		}
	}
	arch_irq_restore(f);
	return rv;
}

int ipc_port_name(int port, char *buf, size_t len)
{
	arch_flags_t f = arch_irq_save();
	if (!valid_port_locked(port)) {
		arch_irq_restore(f);
		return -EBADF;
	}
	if (buf && len)
		strlcpy(buf, ports[port].name, len);
	arch_irq_restore(f);
	return 0;
}

static int make_reply_port_locked(int tid)
{
	int port;
	char name[IPC_NAME_MAX];
	if (tid < 0 || tid >= KTHREAD_MAX)
		return -EINVAL;
	if (reply_ports[tid] >= 0)
		return reply_ports[tid];
	{
		const char *base = "reply.";
		size_t n = strlen(base);
		memcpy(name, base, n);
		if (tid >= 10) {
			name[n++] = (char)('0' + tid / 10);
			name[n++] = (char)('0' + tid % 10);
		} else {
			name[n++] = (char)('0' + tid);
		}
		name[n] = '\0';
	}
	port = create_port_locked(name, 0);
	if (port >= 0)
		reply_ports[tid] = port;
	return port;
}

int ipc_send(int port, const struct ipc_message *msg)
{
	arch_flags_t flags;
	struct ipc_port *p;
	struct ipc_node *n;
	if (!msg)
		return -EINVAL;
	flags = arch_irq_save();
	if (!valid_port_locked(port) || msg->length > IPC_DATA_MAX) {
		arch_irq_restore(flags);
		return msg->length > IPC_DATA_MAX ? -EINVAL : -EBADF;
	}
	p = &ports[port];
	if (p->qlen >= IPC_MAX_QUEUE) {
		arch_irq_restore(flags);
		return -EAGAIN;
	}
	n = kmalloc(sizeof(*n));
	if (!n) {
		arch_irq_restore(flags);
		return -ENOMEM;
	}
	n->next = NULL;
	n->msg = *msg;
	n->msg.sender_tid = (u32)kthread_current_id();
	if (p->tail)
		p->tail->next = n;
	else
		p->head = n;
	p->tail = n;
	p->qlen++;
	p->tx_count++;
	total_messages++;
	wait_wake_one_locked(p);
	arch_irq_restore(flags);
	kthread_yield();
	return 0;
}

static int try_dequeue_locked(struct ipc_port *p, struct ipc_message *msg)
{
	struct ipc_node *n = p->head;
	if (!n)
		return 0;
	p->head = n->next;
	if (!p->head)
		p->tail = NULL;
	p->qlen--;
	p->rx_count++;
	*msg = n->msg;
	kfree(n);
	return 1;
}

int ipc_recv(int port, struct ipc_message *msg, u32 timeout_ms)
{
	struct ipc_port *p;
	int tid = kthread_current_id();
	u64 deadline;
	arch_flags_t flags;
	if (!msg)
		return -EINVAL;
	deadline = timeout_ms ? clock_ms() + timeout_ms : 0;
	flags = arch_irq_save();
	for (;;) {
		if (!valid_port_locked(port)) {
			arch_irq_restore(flags);
			return -EBADF;
		}
		p = &ports[port];
		if (try_dequeue_locked(p, msg)) {
			wait_remove_locked(p, tid);
			arch_irq_restore(flags);
			return 0;
		}
		if (timeout_ms && clock_ms() >= deadline) {
			wait_remove_locked(p, tid);
			arch_irq_restore(flags);
			return -ETIMEDOUT;
		}
		wait_add_locked(p, tid);
		if (timeout_ms) {
			u64 now = clock_ms();
			u32 rem = (deadline > now) ? (u32)(deadline - now) : 1;
			kthread_wake_after(tid, rem);
		}
		/* Keep interrupts disabled across state change and scheduling
		 * so a sender cannot wake us before we are actually blocked. */
		kthread_block();
	}
}

int ipc_call(int port, const struct ipc_message *req, struct ipc_message *reply,
    u32 timeout_ms)
{
	struct ipc_message out;
	arch_flags_t flags;
	int rp, rv;
	if (!req || !reply)
		return -EINVAL;
	flags = arch_irq_save();
	if (!valid_port_locked(port)) {
		arch_irq_restore(flags);
		return -EBADF;
	}
	rp = make_reply_port_locked(kthread_current_id());
	arch_irq_restore(flags);
	if (rp < 0)
		return rp;
	out = *req;
	out.reply_port = (u32)rp;
	out.flags &= ~IPC_F_ASYNC;
	rv = ipc_send(port, &out);
	if (rv)
		return rv;
	rv = ipc_recv(rp, reply, timeout_ms);
	if (rv)
		return rv;
	if (reply->flags & IPC_F_ERROR)
		return reply->status ? reply->status : -EIO;
	return 0;
}

int ipc_reply(const struct ipc_message *req, const struct ipc_message *reply)
{
	struct ipc_message out;
	if (!req || !reply)
		return -EINVAL;
	if (!req->reply_port)
		return 0;
	out = *reply;
	out.reply_port = 0;
	out.sender_tid = (u32)kthread_current_id();
	return ipc_send((int)req->reply_port, &out);
}

int ipc_pending(int port)
{
	arch_flags_t f = arch_irq_save();
	int rv = valid_port_locked(port) ? (int)ports[port].qlen : -EBADF;
	arch_irq_restore(f);
	return rv;
}

void ipc_stats(u32 *ports_out, u32 *messages, u32 *queued)
{
	arch_flags_t f = arch_irq_save();
	u32 np = 0, nq = 0;
	for (u32 i = 0; i < IPC_MAX_PORTS; i++) {
		if (ports[i].used) {
			np++;
			nq += ports[i].qlen;
		}
	}
	if (ports_out)
		*ports_out = np;
	if (messages)
		*messages = total_messages;
	if (queued)
		*queued = nq;
	arch_irq_restore(f);
}
