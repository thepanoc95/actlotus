#include <actual/net.h>
#include <actual/console.h>
#include <actual/string.h>
#include <actual/errno.h>
#include <actual/ctype.h>

static struct netif *netifs;
static struct netif *default_netif;
static struct netif *loopback_netif;
static int net_initialised;

struct ethhdr {
	u8 dst[6];
	u8 src[6];
	u16 type;
} __packed;

u16 net_checksum(const void *data, size_t len, u32 sum)
{
	const u8 *p = data;
	while (len > 1) {
		sum += ((u32)p[0] << 8) | p[1];
		p += 2;
		len -= 2;
	}
	if (len)
		sum += (u32)p[0] << 8;
	while (sum >> 16)
		sum = (sum & 0xffffu) + (sum >> 16);
	return (u16)sum;
}

int netif_register(struct netif *nif)
{
	struct netif *cur;
	if (!nif || !nif->ops)
		return -EINVAL;
	for (cur = netifs; cur; cur = cur->next) {
		if (strcmp(cur->name, nif->name) == 0)
			return -EEXIST;
	}
	if (nif->mtu == 0)
		nif->mtu = ETH_MTU;
	nif->next = NULL;
	if (!netifs) {
		netifs = nif;
	} else {
		cur = netifs;
		while (cur->next)
			cur = cur->next;
		cur->next = nif;
	}
	if ((nif->flags & NETIF_F_LOOPBACK) && !loopback_netif)
		loopback_netif = nif;
	if (!(nif->flags & NETIF_F_LOOPBACK) && !default_netif)
		default_netif = nif;
	return 0;
}

void netif_unregister(struct netif *nif)
{
	struct netif **pp = &netifs;
	while (*pp) {
		if (*pp == nif) {
			*pp = nif->next;
			break;
		}
		pp = &(*pp)->next;
	}
	if (default_netif == nif)
		default_netif = NULL;
	if (loopback_netif == nif)
		loopback_netif = NULL;
}

struct netif *netif_find(const char *name)
{
	struct netif *n;
	for (n = netifs; n; n = n->next)
		if (strcmp(n->name, name) == 0)
			return n;
	return NULL;
}

struct netif *netif_default(void)
{
	return default_netif;
}

void netif_set_default(struct netif *nif)
{
	if (!nif || !(nif->flags & NETIF_F_LOOPBACK))
		default_netif = nif;
}

struct netif *netif_loopback(void)
{
	return loopback_netif;
}

int netif_configure(struct netif *nif, u32 ip, u32 netmask, u32 gateway)
{
	if (!nif)
		return -ENODEV;
	nif->ip = ip;
	nif->netmask = netmask;
	nif->gateway = gateway;
	nif->flags |= NETIF_F_UP;
	return 0;
}

int netif_tx(struct netif *nif, const void *frame, size_t len)
{
	int rv;
	if (!nif || !nif->ops || !nif->ops->send)
		return -ENODEV;
	if (!(nif->flags & NETIF_F_UP))
		return -ENETDOWN;
	if (len > sizeof(struct ethhdr) + nif->mtu + 4)
		return -EMSGSIZE;
	rv = nif->ops->send(nif, frame, len);
	if (rv == 0)
		nif->tx_packets++;
	else
		nif->tx_errors++;
	return rv;
}

struct netif *netif_route(u32 dst, u32 *src_out, u32 *next_hop_out)
{
	struct netif *n;
	u32 src = 0, hop = dst;
	if ((dst >> 24) == 127) {
		n = loopback_netif;
		if (!n)
			return NULL;
		if (src_out)
			*src_out = IP4(127, 0, 0, 1);
		if (next_hop_out)
			*next_hop_out = dst;
		return n;
	}
	for (n = netifs; n; n = n->next) {
		if (!(n->flags & NETIF_F_UP) || (n->flags & NETIF_F_LOOPBACK))
			continue;
		if (n->netmask && (dst & n->netmask) == (n->ip & n->netmask)) {
			src = n->ip;
			hop = dst;
			goto found;
		}
	}
	n = default_netif;
	if (!n || !(n->flags & NETIF_F_UP))
		return NULL;
	src = n->ip;
	hop = n->gateway ? n->gateway : dst;
found:
	if (src_out)
		*src_out = src;
	if (next_hop_out)
		*next_hop_out = hop;
	return n;
}

static void eth_input(struct netif *nif, const u8 *frame, size_t len)
{
	const struct ethhdr *eth;
	u16 type;
	if (len < sizeof(*eth))
		return;
	eth = (const struct ethhdr *)frame;
	type = ntohs(eth->type);
	if (type == ETH_TYPE_ARP)
		arp_input(nif, frame + sizeof(*eth), len - sizeof(*eth));
	else if (type == ETH_TYPE_IP)
		ipv4_input(nif, frame + sizeof(*eth), len - sizeof(*eth));
}

void netif_rx(struct netif *nif, const void *frame, size_t len)
{
	if (!nif) {
		nif = loopback_netif ? loopback_netif : default_netif;
	}
	if (!nif || len < ETH_HLEN) {
		if (nif)
			nif->rx_dropped++;
		return;
	}
	nif->rx_packets++;
	eth_input(nif, frame, len);
}

void net_poll_all(void)
{
	struct netif *n;
	if (!net_initialised)
		return;
	for (n = netifs; n; n = n->next) {
		if (n->ops && n->ops->poll && (n->flags & NETIF_F_UP))
			n->ops->poll(n);
	}
	arp_timer();
	tcp_timer();
}

void net_init(void)
{
	if (net_initialised)
		return;
	netifs = NULL;
	default_netif = NULL;
	loopback_netif = NULL;
	arp_init();
	ipv4_init();
	udp_init();
	tcp_init();
	net_initialised = 1;
	loopback_init();
	e1000_init();
	{
		struct netif *n;
		console_puts("net:  interfaces:");
		for (n = netifs; n; n = n->next) {
			console_printf(" %s", n->name);
		}
		console_puts("\n");
	}
}

int net_parse_ipv4(const char *s, u32 *out)
{
	u32 parts[4];
	int p;
	if (!s || !out)
		return -EINVAL;
	for (p = 0; p < 4; p++) {
		u32 v = 0;
		int digits = 0;
		while (isdigit(*s)) {
			v = v * 10 + (u32)(*s - '0');
			digits++;
			if (v > 255)
				return -EINVAL;
			s++;
		}
		if (!digits)
			return -EINVAL;
		parts[p] = v;
		if (p < 3) {
			if (*s != '.')
				return -EINVAL;
			s++;
		}
	}
	if (*s != '\0')
		return -EINVAL;
	*out = IP4(parts[0], parts[1], parts[2], parts[3]);
	return 0;
}

void net_format_ipv4(u32 ip, char *buf, size_t len)
{
	/* Tiny local formatter; avoids a full snprintf dependency. */
	char tmp[16];
	int n = 0, i;
	u8 p[4];
	p[0] = (u8)(ip >> 24);
	p[1] = (u8)(ip >> 16);
	p[2] = (u8)(ip >> 8);
	p[3] = (u8)ip;
	for (i = 0; i < 4; i++) {
		char d[4];
		int dn = 0;
		u32 v = p[i];
		if (v == 0) {
			d[dn++] = '0';
		} else {
			while (v) {
				d[dn++] = (char)('0' + (v % 10));
				v /= 10;
			}
		}
		while (dn)
			tmp[n++] = d[--dn];
		if (i != 3)
			tmp[n++] = '.';
	}
	if (len) {
		size_t copy = (size_t)n < len - 1 ? (size_t)n : len - 1;
		memcpy(buf, tmp, copy);
		buf[copy] = '\0';
	}
}

void net_format_mac(const u8 mac[6], char *buf, size_t len)
{
	static const char hex[] = "0123456789abcdef";
	size_t n = 0;
	int i, j;
	if (!len)
		return;
	for (i = 0; i < 6 && n + 3 < len; i++) {
		for (j = 0; j < 2; j++) {
			u8 nib = j ? (mac[i] & 0xf) : (mac[i] >> 4);
			buf[n++] = hex[nib];
		}
		if (i != 5)
			buf[n++] = ':';
	}
	buf[n] = '\0';
}
