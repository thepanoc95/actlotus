#include <actual/net.h>
#include <actual/mm.h>
#include <actual/string.h>
#include <actual/time.h>
#include <actual/kthread.h>
#include <actual/errno.h>

struct iphdr {
	u8 ver_ihl;
	u8 tos;
	u16 tot_len;
	u16 id;
	u16 frag_off;
	u8 ttl;
	u8 proto;
	u16 check;
	u32 saddr;
	u32 daddr;
} __packed;

struct icmphdr {
	u8 type;
	u8 code;
	u16 checksum;
	u16 id;
	u16 seq;
} __packed;

struct ethhdr_local {
	u8 dst[6];
	u8 src[6];
	u16 type;
} __packed;

static u16 ip_id_counter;
static u16 ping_id = 0x4c54;
static u16 ping_seq;
static u16 ping_wait_seq;
static volatile int ping_got;
static int ip_initialised;

void ipv4_init(void)
{
	ip_id_counter = 1;
	ping_got = 0;
	ip_initialised = 1;
}

u16 ip_checksum(const void *data, size_t len)
{
	return (u16)~net_checksum(data, len, 0);
}

static void ipv4_deliver_icmp(struct netif *nif, u32 src, u32 dst,
    const u8 *pkt, size_t len)
{
	const struct icmphdr *icmp = (const struct icmphdr *)pkt;
	if (len < sizeof(*icmp))
		return;
	if (net_checksum(pkt, len, 0) != 0xffff)
		return;
	if (icmp->type == 8) { /* echo request */
		u8 *reply = kmalloc(len);
		if (!reply)
			return;
		memcpy(reply, pkt, len);
		reply[0] = 0; /* echo reply */
		reply[2] = 0;
		reply[3] = 0;
		{
			u16 csum = ip_checksum(reply, len);
			reply[2] = (u8)(csum >> 8);
			reply[3] = (u8)csum;
		}
		ipv4_output(dst, src, IP_PROTO_ICMP, reply, len);
		kfree(reply);
	} else if (icmp->type == 0) { /* echo reply */
		if (ntohs(icmp->id) == ping_id && ntohs(icmp->seq) == ping_wait_seq)
			ping_got = 1;
	}
}

void ipv4_input(struct netif *nif, const void *pkt, size_t len)
{
	const u8 *p = pkt;
	const struct iphdr *ip;
	u16 ihl, tot, frag;
	if (len < sizeof(*ip))
		return;
	ip = (const struct iphdr *)p;
	if ((ip->ver_ihl >> 4) != 4)
		return;
	ihl = (u16)((ip->ver_ihl & 0x0f) * 4);
	if (ihl < 20 || len < ihl)
		return;
	tot = ntohs(ip->tot_len);
	if (tot < ihl || tot > len)
		return;
	if (ip_checksum(p, ihl) != 0)
		return;
	frag = ntohs(ip->frag_off);
	if ((frag & 0x1fff) || (frag & 0x2000))
		return; /* fragmentation not supported in this foundation */
	if (ip->daddr != nif->ip && ip->daddr != 0xffffffffu &&
	    !((nif->flags & NETIF_F_LOOPBACK) && (ntohl(ip->daddr) >> 24) == 127)) {
		nif->rx_dropped++;
		return;
	}
	{
		u32 src = ntohl(ip->saddr);
		u32 dst = ntohl(ip->daddr);
		const u8 *payload = p + ihl;
		size_t plen = (size_t)tot - ihl;
		switch (ip->proto) {
		case IP_PROTO_ICMP:
			ipv4_deliver_icmp(nif, src, dst, payload, plen);
			break;
		case IP_PROTO_UDP:
			udp_input(nif, payload, plen, src, dst);
			break;
		case IP_PROTO_TCP:
			tcp_input(nif, src, dst, payload, plen);
			break;
		default:
			break;
		}
	}
}

static void ipv4_emit(struct netif *nif, const u8 *dst_mac, const u8 *ip_pkt,
    size_t len)
{
	u8 frame[ETH_FRAME_MAX];
	struct ethhdr_local *eth = (struct ethhdr_local *)frame;
	if (len + sizeof(*eth) > sizeof(frame))
		return;
	memcpy(eth->dst, dst_mac, 6);
	memcpy(eth->src, nif->mac, 6);
	eth->type = htons(ETH_TYPE_IP);
	memcpy(frame + sizeof(*eth), ip_pkt, len);
	netif_tx(nif, frame, len + sizeof(*eth));
}

int ipv4_output(u32 src, u32 dst, u8 proto, const void *payload, size_t plen)
{
	struct netif *nif;
	u32 route_src = 0, hop = 0;
	struct iphdr *ip;
	u8 *pkt;
	size_t total = sizeof(struct iphdr) + plen;
	u8 mac[ETH_ALEN];
	int broadcast = 0;

	if (!ip_initialised)
		return -ENETDOWN;
	if (plen > ETH_MTU - sizeof(struct iphdr))
		return -EMSGSIZE;
	nif = netif_route(dst, &route_src, &hop);
	if (!nif)
		return -ENETUNREACH;
	if (src == 0) {
		src = route_src;
		if (src == 0 && (nif->flags & NETIF_F_LOOPBACK))
			src = IP4(127, 0, 0, 1);
	}
	if (dst == 0xffffffffu ||
	    ((nif->flags & NETIF_F_BROADCAST) && nif->netmask &&
	     dst == (nif->ip | ~nif->netmask))) {
		broadcast = 1;
	}
	pkt = kmalloc(total);
	if (!pkt)
		return -ENOMEM;
	memset(pkt, 0, sizeof(struct iphdr));
	ip = (struct iphdr *)pkt;
	ip->ver_ihl = 0x45;
	ip->tos = 0;
	ip->tot_len = htons((u16)total);
	ip->id = htons(ip_id_counter++);
	ip->frag_off = htons(0x4000); /* don't fragment */
	ip->ttl = 64;
	ip->proto = proto;
	ip->saddr = htonl(src);
	ip->daddr = htonl(dst);
	ip->check = htons(ip_checksum(ip, sizeof(*ip)));
	memcpy(pkt + sizeof(struct iphdr), payload, plen);

	if (nif->flags & NETIF_F_LOOPBACK) {
		memcpy(mac, nif->mac, ETH_ALEN);
		ipv4_emit(nif, mac, pkt, total);
		kfree(pkt);
		return 0;
	}
	if (broadcast) {
		memset(mac, 0xff, ETH_ALEN);
		ipv4_emit(nif, mac, pkt, total);
		kfree(pkt);
		return 0;
	}
	if (!(nif->flags & NETIF_F_ARP)) {
		kfree(pkt);
		return -ENETUNREACH;
	}
	if (arp_lookup(nif, hop, mac) == 0) {
		ipv4_emit(nif, mac, pkt, total);
		kfree(pkt);
		return 0;
	}
	/* arp_queue_packet takes ownership of pkt. */
	return arp_queue_packet(nif, hop, pkt, total);
}

int icmp_ping(u32 dst, u32 timeout_ms)
{
	u8 req[sizeof(struct icmphdr) + 32];
	struct icmphdr *icmp = (struct icmphdr *)req;
	u64 deadline;
	int i, rv;
	u16 seq = ++ping_seq;
	memset(req, 0, sizeof(req));
	icmp->type = 8;
	icmp->id = htons(ping_id);
	icmp->seq = htons(seq);
	for (i = 0; i < 32; i++)
		req[sizeof(*icmp) + i] = (u8)i;
	{
		u16 csum = ip_checksum(req, sizeof(req));
		icmp->checksum = htons(csum);
	}
	ping_wait_seq = seq;
	ping_got = 0;
	rv = ipv4_output(0, dst, IP_PROTO_ICMP, req, sizeof(req));
	if (rv)
		return rv;
	deadline = clock_ms() + timeout_ms;
	while (!ping_got) {
		if (clock_ms() >= deadline)
			return -ETIMEDOUT;
		net_poll_all();
		kthread_yield();
	}
	return 0;
}
