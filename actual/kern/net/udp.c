#include <actual/net.h>
#include <actual/mm.h>
#include <actual/string.h>
#include <actual/time.h>
#include <actual/kthread.h>
#include <actual/errno.h>

struct udphdr {
	u16 sport;
	u16 dport;
	u16 len;
	u16 check;
} __packed;

#define UDP_MAX_SOCKS 8
#define UDP_RXQ 8
#define UDP_MAX_PAYLOAD 1472

struct udp_packet {
	u32 src_ip;
	u16 src_port;
	u16 len;
	u8 *data;
};

struct udp_sock {
	int used;
	int bound;
	u16 port;
	struct udp_packet q[UDP_RXQ];
	int head, tail, qlen;
	u64 rx_packets, rx_dropped, tx_packets;
};

static struct udp_sock udp_socks[UDP_MAX_SOCKS];
static u16 udp_next_port = 49152;

void udp_init(void)
{
	memset(udp_socks, 0, sizeof(udp_socks));
	udp_next_port = 49152;
}

u16 udp_ephemeral_port(void)
{
	for (int tries = 0; tries < 16384; tries++) {
		u16 p = udp_next_port++;
		int used = 0;
		if (udp_next_port < 49152)
			udp_next_port = 49152;
		for (int i = 0; i < UDP_MAX_SOCKS; i++)
			if (udp_socks[i].used && udp_socks[i].bound &&
			    udp_socks[i].port == p)
				used = 1;
		if (!used)
			return p;
	}
	return 49152;
}

int udp_open(void)
{
	for (int i = 0; i < UDP_MAX_SOCKS; i++) {
		if (!udp_socks[i].used) {
			memset(&udp_socks[i], 0, sizeof(udp_socks[i]));
			udp_socks[i].used = 1;
			return i;
		}
	}
	return -EMFILE;
}

int udp_bind(int fd, u16 port)
{
	struct udp_sock *s;
	if (fd < 0 || fd >= UDP_MAX_SOCKS || !udp_socks[fd].used)
		return -EBADF;
	s = &udp_socks[fd];
	if (s->bound)
		return -EINVAL;
	if (port == 0)
		port = udp_ephemeral_port();
	for (int i = 0; i < UDP_MAX_SOCKS; i++) {
		if (i != fd && udp_socks[i].used && udp_socks[i].bound &&
		    udp_socks[i].port == port)
			return -EADDRINUSE;
	}
	s->port = port;
	s->bound = 1;
	return 0;
}

void udp_input(struct netif *nif, const void *pkt, size_t len, u32 src, u32 dst)
{
	const struct udphdr *uh = pkt;
	u16 sport, dport, ulen;
	u32 pseudo;
	(void)nif;
	if (len < sizeof(*uh))
		return;
	sport = ntohs(uh->sport);
	dport = ntohs(uh->dport);
	ulen = ntohs(uh->len);
	if (ulen < sizeof(*uh) || ulen > len)
		return;
	if (uh->check != 0) {
		pseudo = (src >> 16) + (src & 0xffff) + (dst >> 16) +
		    (dst & 0xffff) + IP_PROTO_UDP + ulen;
		if (net_checksum(pkt, ulen, pseudo) != 0xffff)
			return;
	}
	for (int i = 0; i < UDP_MAX_SOCKS; i++) {
		struct udp_sock *s = &udp_socks[i];
		struct udp_packet *p;
		if (!s->used || !s->bound || s->port != dport)
			continue;
		s->rx_packets++;
		if (s->qlen >= UDP_RXQ) {
			s->rx_dropped++;
			return;
		}
		p = &s->q[s->tail];
		p->len = (u16)(ulen - sizeof(*uh));
		p->data = kmalloc(p->len ? p->len : 1);
		if (!p->data) {
			s->rx_dropped++;
			return;
		}
		memcpy(p->data, (const u8 *)pkt + sizeof(*uh), p->len);
		p->src_ip = src;
		p->src_port = sport;
		s->tail = (s->tail + 1) % UDP_RXQ;
		s->qlen++;
		return;
	}
}

int udp_sendto(int fd, u32 dst, u16 port, const void *data, size_t len)
{
	struct udp_sock *s;
	struct udphdr *uh;
	u8 *pkt;
	u32 src = 0, hop = 0, pseudo;
	size_t ulen;
	int rv;
	if (fd < 0 || fd >= UDP_MAX_SOCKS || !udp_socks[fd].used)
		return -EBADF;
	if (len > UDP_MAX_PAYLOAD)
		return -EMSGSIZE;
	s = &udp_socks[fd];
	if (!s->bound) {
		rv = udp_bind(fd, 0);
		if (rv)
			return rv;
	}
	if (!netif_route(dst, &src, &hop))
		return -ENETUNREACH;
	ulen = sizeof(*uh) + len;
	pkt = kmalloc(ulen);
	if (!pkt)
		return -ENOMEM;
	uh = (struct udphdr *)pkt;
	uh->sport = htons(s->port);
	uh->dport = htons(port);
	uh->len = htons((u16)ulen);
	uh->check = 0;
	memcpy(pkt + sizeof(*uh), data, len);
	pseudo = (src >> 16) + (src & 0xffff) + (dst >> 16) + (dst & 0xffff) +
	    IP_PROTO_UDP + (u32)ulen;
	{
		u16 csum = (u16)~net_checksum(pkt, ulen, pseudo);
		if (csum == 0)
			csum = 0xffff;
		uh->check = htons(csum);
	}
	rv = ipv4_output(src, dst, IP_PROTO_UDP, pkt, ulen);
	kfree(pkt);
	if (rv == 0)
		s->tx_packets++;
	return rv;
}

int udp_recvfrom(int fd, void *buf, size_t maxlen, u32 *src, u16 *port,
    u32 timeout_ms)
{
	struct udp_sock *s;
	u64 deadline = timeout_ms ? clock_ms() + timeout_ms : clock_ms();
	if (fd < 0 || fd >= UDP_MAX_SOCKS || !udp_socks[fd].used)
		return -EBADF;
	s = &udp_socks[fd];
	for (;;) {
		if (s->qlen > 0) {
			struct udp_packet *p = &s->q[s->head];
			size_t n = p->len < maxlen ? p->len : maxlen;
			memcpy(buf, p->data, n);
			if (src)
				*src = p->src_ip;
			if (port)
				*port = p->src_port;
			kfree(p->data);
			p->data = NULL;
			s->head = (s->head + 1) % UDP_RXQ;
			s->qlen--;
			return (int)n;
		}
		if (timeout_ms == 0 || clock_ms() >= deadline)
			return -EAGAIN;
		net_poll_all();
		kthread_yield();
	}
}

void udp_close(int fd)
{
	struct udp_sock *s;
	if (fd < 0 || fd >= UDP_MAX_SOCKS || !udp_socks[fd].used)
		return;
	s = &udp_socks[fd];
	while (s->qlen > 0) {
		kfree(s->q[s->head].data);
		s->head = (s->head + 1) % UDP_RXQ;
		s->qlen--;
	}
	memset(s, 0, sizeof(*s));
}
