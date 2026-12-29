#include <actual/net.h>
#include <actual/mm.h>
#include <actual/string.h>
#include <actual/time.h>
#include <actual/kthread.h>
#include <actual/errno.h>

struct tcphdr {
	u16 sport;
	u16 dport;
	u32 seq;
	u32 ack;
	u8 off_flags;   /* data offset << 4 | reserved */
	u8 flags;
	u16 window;
	u16 check;
	u16 urg;
} __packed;

#define TH_FIN 0x01
#define TH_SYN 0x02
#define TH_RST 0x04
#define TH_PSH 0x08
#define TH_ACK 0x10

#define TCP_MAX_SOCKS 8
#define TCP_BUF_SIZE 16384
#define TCP_MSS 1460
#define TCP_RTO_MS 500
#define TCP_MAX_RETRIES 8

enum tcp_state {
	TCP_CLOSED = 0,
	TCP_SYN_SENT,
	TCP_ESTABLISHED,
	TCP_FIN_WAIT_1,
	TCP_FIN_WAIT_2,
	TCP_CLOSE_WAIT,
	TCP_TIME_WAIT,
};

struct tcp_sock {
	int used;
	enum tcp_state state;
	int error;
	u32 local_ip, remote_ip;
	u16 local_port, remote_port;
	u32 iss, snd_una, snd_nxt, snd_wnd;
	u32 irs, rcv_nxt;
	u16 peer_mss;
	u8 *tx_buf, *rx_buf;
	u16 tx_head, tx_len;
	u16 rx_head, rx_len;
	u64 rto_deadline;
	int rto_retries;
	u32 fin_seq;
	int fin_sent;
	int fin_acked;
	int peer_fin;
	u64 rx_packets, tx_packets, retransmits;
};

static struct tcp_sock tcp_socks[TCP_MAX_SOCKS];
static u16 tcp_next_port = 49152;

#define SEQ_LT(a, b) ((s32)((a) - (b)) < 0)
#define SEQ_LEQ(a, b) ((s32)((a) - (b)) <= 0)
#define SEQ_GT(a, b) ((s32)((a) - (b)) > 0)
#define SEQ_GEQ(a, b) ((s32)((a) - (b)) >= 0)

static u16 tcp_ephemeral_port(void)
{
	for (int tries = 0; tries < 16384; tries++) {
		u16 p = tcp_next_port++;
		int used = 0;
		if (tcp_next_port < 49152)
			tcp_next_port = 49152;
		for (int i = 0; i < TCP_MAX_SOCKS; i++)
			if (tcp_socks[i].used && tcp_socks[i].local_port == p)
				used = 1;
		if (!used)
			return p;
	}
	return 49152;
}

void tcp_init(void)
{
	for (int i = 0; i < TCP_MAX_SOCKS; i++) {
		if (tcp_socks[i].used) {
			if (tcp_socks[i].tx_buf)
				kfree(tcp_socks[i].tx_buf);
			if (tcp_socks[i].rx_buf)
				kfree(tcp_socks[i].rx_buf);
		}
	}
	memset(tcp_socks, 0, sizeof(tcp_socks));
	tcp_next_port = 49152;
}

static struct tcp_sock *tcp_find(u32 local_ip, u16 local_port, u32 remote_ip,
    u16 remote_port)
{
	for (int i = 0; i < TCP_MAX_SOCKS; i++) {
		struct tcp_sock *s = &tcp_socks[i];
		if (s->used && s->local_port == local_port &&
		    s->remote_port == remote_port && s->local_ip == local_ip &&
		    s->remote_ip == remote_ip)
			return s;
	}
	return NULL;
}

static u16 tcp_window(const struct tcp_sock *s)
{
	u16 free_space = (u16)(TCP_BUF_SIZE - s->rx_len);
	return free_space;
}

static int tcp_emit(struct tcp_sock *s, u8 flags, u32 seq, const u8 *data,
    size_t dlen, int include_mss)
{
	u8 seg[sizeof(struct tcphdr) + 4 + TCP_MSS];
	struct tcphdr *th = (struct tcphdr *)seg;
	size_t hlen = sizeof(struct tcphdr) + (include_mss ? 4 : 0);
	size_t total = hlen + dlen;
	u32 src = s->local_ip, dst = s->remote_ip;
	u32 pseudo;
	u16 csum;
	if (dlen > TCP_MSS)
		return -EMSGSIZE;
	memset(seg, 0, hlen);
	th->sport = htons(s->local_port);
	th->dport = htons(s->remote_port);
	th->seq = htonl(seq);
	th->ack = htonl((flags & TH_ACK) ? s->rcv_nxt : 0);
	th->off_flags = (u8)((hlen / 4) << 4);
	th->flags = flags;
	th->window = htons(tcp_window(s));
	th->urg = 0;
	if (include_mss) {
		seg[20] = 2;
		seg[21] = 4;
		seg[22] = (u8)(TCP_MSS >> 8);
		seg[23] = (u8)(TCP_MSS & 0xff);
	}
	if (dlen && data)
		memcpy(seg + hlen, data, dlen);
	pseudo = (src >> 16) + (src & 0xffff) + (dst >> 16) + (dst & 0xffff) +
	    IP_PROTO_TCP + (u32)total;
	csum = (u16)~net_checksum(seg, total, pseudo);
	th->check = htons(csum);
	s->tx_packets++;
	return ipv4_output(src, dst, IP_PROTO_TCP, seg, total);
}

static void tcp_send_ack(struct tcp_sock *s)
{
	tcp_emit(s, TH_ACK, s->snd_nxt, NULL, 0, 0);
}

static u16 tcp_ring_read(const u8 *buf, u16 head, u16 cap, u16 off, u8 *out,
    u16 len)
{
	u16 idx = (u16)((head + off) % cap);
	u16 first = (u16)(cap - idx);
	if (first > len)
		first = len;
	memcpy(out, buf + idx, first);
	if (first < len)
		memcpy(out + first, buf, len - first);
	return len;
}

static void tcp_ring_write(u8 *buf, u16 head, u16 cap, u16 off, u16 len,
    const u8 *in)
{
	u16 idx = (u16)((head + off) % cap);
	u16 first = (u16)(cap - idx);
	if (first > len)
		first = len;
	memcpy(buf + idx, in, first);
	if (first < len)
		memcpy(buf, in + first, len - first);
}

static void tcp_set_rto(struct tcp_sock *s)
{
	s->rto_deadline = clock_ms() + TCP_RTO_MS;
}

static void tcp_flush(struct tcp_sock *s)
{
	u8 payload[TCP_MSS];
	while ((s->state == TCP_ESTABLISHED || s->state == TCP_CLOSE_WAIT) &&
	    s->tx_len > 0) {
		s32 sent = (s32)(s->snd_nxt - s->snd_una);
		s32 avail;
		u16 chunk;
		if (sent >= (s32)s->tx_len)
			break;
		avail = (s32)s->snd_wnd - sent;
		if (avail <= 0)
			break;
		chunk = (u16)(s->tx_len - sent);
		if (chunk > s->peer_mss)
			chunk = s->peer_mss;
		if (chunk > TCP_MSS)
			chunk = TCP_MSS;
		if (chunk > avail)
			chunk = (u16)avail;
		if (chunk == 0)
			break;
		tcp_ring_read(s->tx_buf, s->tx_head, TCP_BUF_SIZE, (u16)sent,
		    payload, chunk);
		if (tcp_emit(s, TH_ACK | TH_PSH, s->snd_nxt, payload, chunk, 0) < 0)
			break;
		s->snd_nxt += chunk;
		if (s->rto_deadline == 0)
			tcp_set_rto(s);
	}
}

static void tcp_parse_options(struct tcp_sock *s, const u8 *opts, size_t len)
{
	size_t i = 0;
	while (i < len) {
		u8 kind = opts[i];
		if (kind == 0)
			break;
		if (kind == 1) {
			i++;
			continue;
		}
		if (i + 1 >= len)
			break;
		{
			u8 olen = opts[i + 1];
			if (olen < 2 || i + olen > len)
				break;
			if (kind == 2 && olen == 4) {
				u16 mss = (u16)((opts[i + 2] << 8) | opts[i + 3]);
				if (mss < 536)
					mss = 536;
				if (mss > TCP_MSS)
					mss = TCP_MSS;
				s->peer_mss = mss;
			}
			i += olen;
		}
	}
}

static void tcp_ack_advance(struct tcp_sock *s, u32 ack)
{
	s32 diff;
	if (SEQ_LEQ(ack, s->snd_una) || SEQ_GT(ack, s->snd_nxt))
		return;
	diff = (s32)(ack - s->snd_una);
	/* tx_buf only contains data bytes, not the FIN sequence number. */
	if (diff > (s32)s->tx_len)
		diff = s->tx_len;
	if (diff > 0) {
		s->tx_head = (u16)((s->tx_head + (u16)diff) % TCP_BUF_SIZE);
		s->tx_len = (u16)(s->tx_len - (u16)diff);
	}
	s->snd_una = ack;
	if (SEQ_LT(s->snd_nxt, s->snd_una))
		s->snd_nxt = s->snd_una;
	if (s->tx_len == 0) {
		s->rto_deadline = 0;
		s->rto_retries = 0;
	} else {
		tcp_set_rto(s);
		s->rto_retries = 0;
	}
}

void tcp_input(struct netif *nif, u32 src_ip, u32 dst_ip, const void *pkt,
    size_t len)
{
	const u8 *p = pkt;
	const struct tcphdr *th;
	struct tcp_sock *s;
	size_t doff;
	u32 seq, ack;
	u16 win, sport, dport;
	u8 flags;
	u32 pseudo;
	const u8 *data;
	size_t dlen;
	(void)nif;

	if (len < sizeof(*th))
		return;
	th = (const struct tcphdr *)p;
	doff = (size_t)(th->off_flags >> 4) * 4;
	if (doff < sizeof(*th) || doff > len)
		return;
	pseudo = (src_ip >> 16) + (src_ip & 0xffff) + (dst_ip >> 16) +
	    (dst_ip & 0xffff) + IP_PROTO_TCP + (u32)len;
	if (net_checksum(p, len, pseudo) != 0xffff)
		return;
	sport = ntohs(th->sport);
	dport = ntohs(th->dport);
	seq = ntohl(th->seq);
	ack = ntohl(th->ack);
	win = ntohs(th->window);
	flags = th->flags;
	s = tcp_find(dst_ip, dport, src_ip, sport);
	if (!s)
		return;
	s->rx_packets++;

	if (flags & TH_RST) {
		if (!s->error)
			s->error = -ECONNRESET;
		s->state = TCP_CLOSED;
		return;
	}
	if (s->state == TCP_SYN_SENT) {
		if ((flags & (TH_SYN | TH_ACK)) == (TH_SYN | TH_ACK) &&
		    ack == s->iss + 1) {
			if (doff > sizeof(*th))
				tcp_parse_options(s, p + sizeof(*th), doff - sizeof(*th));
			if (s->peer_mss == 0)
				s->peer_mss = 536;
			s->irs = seq;
			s->rcv_nxt = seq + 1;
			s->snd_una = ack;
			s->snd_nxt = ack;
			s->snd_wnd = win;
			s->state = TCP_ESTABLISHED;
			s->rto_deadline = 0;
			s->rto_retries = 0;
			tcp_send_ack(s);
		}
		return;
	}
	if (s->state == TCP_CLOSED)
		return;

	data = p + doff;
	dlen = len - doff;

	/* ACK processing. */
	if (flags & TH_ACK) {
		s->snd_wnd = win;
		if (s->fin_sent && SEQ_GT(ack, s->fin_seq))
			s->fin_acked = 1;
		tcp_ack_advance(s, ack);
		if (s->fin_acked) {
			if (s->state == TCP_FIN_WAIT_1)
				s->state = TCP_FIN_WAIT_2;
		}
		tcp_flush(s);
	}

	/* Data processing (in-order only; duplicate/out-of-order data is
	 * answered with an ACK so the sender can retransmit). */
	{
	u32 orig_seq = seq;
	size_t orig_dlen = dlen;
	if (dlen > 0) {
		if (SEQ_LT(seq, s->rcv_nxt)) {
			u32 overlap = s->rcv_nxt - seq;
			if (overlap >= dlen) {
				dlen = 0;
			} else {
				data += overlap;
				dlen -= overlap;
				seq = s->rcv_nxt;
			}
		}
		if (dlen > 0 && seq == s->rcv_nxt) {
			u16 space = (u16)(TCP_BUF_SIZE - s->rx_len);
			u16 take = dlen < space ? (u16)dlen : space;
			if (take > 0) {
				tcp_ring_write(s->rx_buf, s->rx_head, TCP_BUF_SIZE,
				    s->rx_len, take, data);
				s->rx_len = (u16)(s->rx_len + take);
				s->rcv_nxt += take;
			}
			tcp_send_ack(s);
		} else if (dlen > 0) {
			tcp_send_ack(s);
		}
	}

	if (flags & TH_FIN) {
		/* The FIN consumes the sequence number immediately following
		 * the segment's data.  It is in order only if all preceding
		 * data has been accepted. */
		if (orig_seq + (u32)orig_dlen == s->rcv_nxt && !s->peer_fin) {
			s->peer_fin = 1;
			s->rcv_nxt++;
			if (s->state == TCP_ESTABLISHED)
				s->state = TCP_CLOSE_WAIT;
			else if (s->state == TCP_FIN_WAIT_1 ||
			    s->state == TCP_FIN_WAIT_2)
				s->state = TCP_TIME_WAIT;
			tcp_send_ack(s);
		}
	}
	}
}

int tcp_connect(u32 dst, u16 port, u32 timeout_ms)
{
	struct tcp_sock *s = NULL;
	u32 local = 0, hop = 0;
	u64 deadline;
	int fd = -1;
	u64 now;

	if (!netif_route(dst, &local, &hop))
		return -ENETUNREACH;
	for (int i = 0; i < TCP_MAX_SOCKS; i++) {
		if (!tcp_socks[i].used) {
			fd = i;
			s = &tcp_socks[i];
			break;
		}
	}
	if (!s)
		return -EMFILE;
	memset(s, 0, sizeof(*s));
	s->tx_buf = kmalloc(TCP_BUF_SIZE);
	s->rx_buf = kmalloc(TCP_BUF_SIZE);
	if (!s->tx_buf || !s->rx_buf) {
		kfree(s->tx_buf);
		kfree(s->rx_buf);
		memset(s, 0, sizeof(*s));
		return -ENOMEM;
	}
	s->used = 1;
	s->state = TCP_SYN_SENT;
	s->local_ip = local;
	s->remote_ip = dst;
	s->local_port = tcp_ephemeral_port();
	s->remote_port = port;
	s->iss = 0x10000000u + (u32)(clock_ms() * 2654435761u) +
	    ((u32)fd << 20) + s->local_port;
	s->snd_una = s->iss;
	s->snd_nxt = s->iss + 1;
	s->peer_mss = 536;
	s->fin_seq = 0;
	tcp_set_rto(s);
	if (tcp_emit(s, TH_SYN, s->iss, NULL, 0, 1) < 0) {
		s->used = 0;
		kfree(s->tx_buf);
		kfree(s->rx_buf);
		s->tx_buf = s->rx_buf = NULL;
		return -ENETUNREACH;
	}
	deadline = clock_ms() + timeout_ms;
	for (;;) {
		if (s->state == TCP_ESTABLISHED)
			return fd;
		if (s->error) {
			int err = s->error;
			s->used = 0;
			kfree(s->tx_buf);
			kfree(s->rx_buf);
			s->tx_buf = s->rx_buf = NULL;
			return err;
		}
		now = clock_ms();
		if (now >= deadline)
			break;
		net_poll_all();
		if (s->state == TCP_ESTABLISHED)
			return fd;
		kthread_yield();
	}
	s->used = 0;
	kfree(s->tx_buf);
	kfree(s->rx_buf);
	s->tx_buf = s->rx_buf = NULL;
	return -ETIMEDOUT;
}

int tcp_send(int fd, const void *data, size_t len, u32 timeout_ms)
{
	struct tcp_sock *s;
	const u8 *p = data;
	size_t off = 0;
	u64 deadline;
	if (fd < 0 || fd >= TCP_MAX_SOCKS || !tcp_socks[fd].used)
		return -EBADF;
	s = &tcp_socks[fd];
	deadline = clock_ms() + timeout_ms;
	while (off < len) {
		u16 space, n, idx;
		if (s->error)
			return s->error;
		if (s->state != TCP_ESTABLISHED && s->state != TCP_CLOSE_WAIT)
			return -ENOTCONN;
		space = (u16)(TCP_BUF_SIZE - s->tx_len);
		if (space > 0) {
			n = (u16)((len - off) < space ? (len - off) : space);
			idx = (u16)((s->tx_head + s->tx_len) % TCP_BUF_SIZE);
			{
				u16 first = (u16)(TCP_BUF_SIZE - idx);
				if (first > n)
					first = n;
				memcpy(s->tx_buf + idx, p + off, first);
				if (first < n)
					memcpy(s->tx_buf, p + off + first, n - first);
			}
			s->tx_len = (u16)(s->tx_len + n);
			off += n;
		}
		tcp_flush(s);
		if (off == len && s->tx_len == 0)
			return (int)len;
		if (clock_ms() >= deadline)
			return -ETIMEDOUT;
		net_poll_all();
		kthread_yield();
	}
	return (int)len;
}

int tcp_recv(int fd, void *buf, size_t maxlen, u32 timeout_ms)
{
	struct tcp_sock *s;
	u64 deadline;
	if (fd < 0 || fd >= TCP_MAX_SOCKS || !tcp_socks[fd].used)
		return -EBADF;
	s = &tcp_socks[fd];
	deadline = clock_ms() + timeout_ms;
	for (;;) {
		if (s->rx_len > 0) {
			u16 n = (u16)(s->rx_len < maxlen ? s->rx_len : maxlen);
			u16 first = (u16)(TCP_BUF_SIZE - s->rx_head);
			if (first > n)
				first = n;
			memcpy(buf, s->rx_buf + s->rx_head, first);
			if (first < n)
				memcpy((u8 *)buf + first, s->rx_buf, n - first);
			s->rx_head = (u16)((s->rx_head + n) % TCP_BUF_SIZE);
			s->rx_len = (u16)(s->rx_len - n);
			return (int)n;
		}
		if (s->error)
			return s->error;
		if (s->peer_fin)
			return 0;
		if (timeout_ms == 0)
			return -EAGAIN;
		if (clock_ms() >= deadline)
			return -ETIMEDOUT;
		net_poll_all();
		kthread_yield();
	}
}

int tcp_close(int fd)
{
	struct tcp_sock *s;
	u64 deadline;
	if (fd < 0 || fd >= TCP_MAX_SOCKS || !tcp_socks[fd].used)
		return -EBADF;
	s = &tcp_socks[fd];
	if (s->state == TCP_ESTABLISHED || s->state == TCP_CLOSE_WAIT) {
		tcp_flush(s);
		s->fin_seq = s->snd_nxt;
		tcp_emit(s, TH_FIN | TH_ACK, s->snd_nxt, NULL, 0, 0);
		s->snd_nxt++;
		s->fin_sent = 1;
		s->state = TCP_FIN_WAIT_1;
		tcp_set_rto(s);
		deadline = clock_ms() + 1000;
		while (s->state == TCP_FIN_WAIT_1 || s->state == TCP_FIN_WAIT_2) {
			net_poll_all();
			if (s->state == TCP_TIME_WAIT)
				break;
			if (s->fin_acked && s->peer_fin)
				break;
			if (clock_ms() >= deadline)
				break;
			kthread_yield();
		}
	}
	kfree(s->tx_buf);
	kfree(s->rx_buf);
	memset(s, 0, sizeof(*s));
	return 0;
}

void tcp_timer(void)
{
	u64 now = clock_ms();
	for (int i = 0; i < TCP_MAX_SOCKS; i++) {
		struct tcp_sock *s = &tcp_socks[i];
		if (!s->used || s->state == TCP_CLOSED)
			continue;
		if (s->rto_deadline == 0 || now < s->rto_deadline)
			continue;
		if (s->state == TCP_SYN_SENT) {
			if (s->rto_retries >= TCP_MAX_RETRIES) {
				s->error = -ETIMEDOUT;
				s->state = TCP_CLOSED;
				continue;
			}
			s->rto_retries++;
			s->retransmits++;
			tcp_emit(s, TH_SYN, s->iss, NULL, 0, 1);
			tcp_set_rto(s);
			continue;
		}
		if (s->state == TCP_FIN_WAIT_1 && s->fin_sent && !s->fin_acked) {
			if (s->rto_retries >= TCP_MAX_RETRIES) {
				s->fin_acked = 1;
				continue;
			}
			s->rto_retries++;
			s->retransmits++;
			tcp_emit(s, TH_FIN | TH_ACK, s->fin_seq, NULL, 0, 0);
			tcp_set_rto(s);
			continue;
		}
		if (s->tx_len > 0) {
			if (s->rto_retries >= TCP_MAX_RETRIES) {
				s->error = -ETIMEDOUT;
				s->state = TCP_CLOSED;
				continue;
			}
			s->rto_retries++;
			s->retransmits++;
			/* Go-back-N: restart transmission from snd_una. */
			s->snd_nxt = s->snd_una;
			s->rto_deadline = 0;
			tcp_flush(s);
			tcp_set_rto(s);
		}
	}
}
