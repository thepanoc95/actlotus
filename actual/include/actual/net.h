#ifndef ACTUAL_NET_H
#define ACTUAL_NET_H

#include <actual/types.h>
#include <actual/pci.h>

#define ETH_ALEN 6
#define ETH_HLEN 14
#define ETH_MTU  1500
#define ETH_FRAME_MAX (ETH_HLEN + ETH_MTU + 4)

#define ETH_TYPE_IP  0x0800
#define ETH_TYPE_ARP 0x0806

#define IP_PROTO_ICMP 1
#define IP_PROTO_TCP  6
#define IP_PROTO_UDP  17

#define NETIF_F_UP        0x0001u
#define NETIF_F_LOOPBACK  0x0002u
#define NETIF_F_BROADCAST 0x0004u
#define NETIF_F_ARP       0x0008u

#define NET_MAX_NETIFS 8

static inline u16 bswap16(u16 x)
{
	return (u16)((x >> 8) | (x << 8));
}

static inline u32 bswap32(u32 x)
{
	return ((x & 0x000000ffu) << 24) | ((x & 0x0000ff00u) << 8) |
	       ((x & 0x00ff0000u) >> 8) | ((x & 0xff000000u) >> 24);
}

#define htons(x) bswap16((u16)(x))
#define ntohs(x) bswap16((u16)(x))
#define htonl(x) bswap32((u32)(x))
#define ntohl(x) bswap32((u32)(x))

#define IP4(a, b, c, d) \
	(((u32)(a) << 24) | ((u32)(b) << 16) | ((u32)(c) << 8) | (u32)(d))

struct netif;

struct netif_ops {
	int (*send)(struct netif *nif, const void *frame, size_t len);
	void (*poll)(struct netif *nif);
};

struct netif {
	struct netif *next;
	char name[8];
	u8 mac[ETH_ALEN];
	u32 ip;
	u32 netmask;
	u32 gateway;
	u16 mtu;
	u32 flags;
	const struct netif_ops *ops;
	void *priv;
	u64 rx_packets;
	u64 tx_packets;
	u64 rx_dropped;
	u64 tx_errors;
};

/* net.c */
void net_init(void);
void net_poll_all(void);
int netif_register(struct netif *nif);
void netif_unregister(struct netif *nif);
struct netif *netif_find(const char *name);
struct netif *netif_default(void);
void netif_set_default(struct netif *nif);
struct netif *netif_loopback(void);
int netif_configure(struct netif *nif, u32 ip, u32 netmask, u32 gateway);
int netif_tx(struct netif *nif, const void *frame, size_t len);
void netif_rx(struct netif *nif, const void *frame, size_t len);
struct netif *netif_route(u32 dst, u32 *src_out, u32 *next_hop_out);
int net_parse_ipv4(const char *s, u32 *out);
void net_format_ipv4(u32 ip, char *buf, size_t len);
void net_format_mac(const u8 mac[6], char *buf, size_t len);
u16 net_checksum(const void *data, size_t len, u32 sum);

/* arp.c */
void arp_init(void);
void arp_input(struct netif *nif, const void *pkt, size_t len);
int arp_resolve(struct netif *nif, u32 ip, u8 mac_out[ETH_ALEN]);
int arp_lookup(struct netif *nif, u32 ip, u8 mac_out[ETH_ALEN]);
int arp_queue_packet(struct netif *nif, u32 next_hop, u8 *ip_pkt, size_t len);
void arp_timer(void);

/* ipv4.c */
void ipv4_init(void);
void ipv4_input(struct netif *nif, const void *pkt, size_t len);
int ipv4_output(u32 src, u32 dst, u8 proto, const void *payload, size_t plen);
int icmp_ping(u32 dst, u32 timeout_ms);
u16 ip_checksum(const void *data, size_t len);

/* udp.c */
void udp_init(void);
void udp_input(struct netif *nif, const void *pkt, size_t len, u32 src, u32 dst);
int udp_open(void);
int udp_bind(int fd, u16 port);
int udp_sendto(int fd, u32 dst, u16 port, const void *data, size_t len);
int udp_recvfrom(int fd, void *buf, size_t maxlen, u32 *src, u16 *port,
    u32 timeout_ms);
void udp_close(int fd);
u16 udp_ephemeral_port(void);

/* tcp.c */
void tcp_init(void);
void tcp_input(struct netif *nif, u32 src, u32 dst, const void *seg, size_t len);
int tcp_connect(u32 dst, u16 port, u32 timeout_ms);
int tcp_send(int fd, const void *data, size_t len, u32 timeout_ms);
int tcp_recv(int fd, void *buf, size_t maxlen, u32 timeout_ms);
int tcp_close(int fd);
void tcp_timer(void);

/* drivers */
int loopback_init(void);
int e1000_init(void);

/* PCI helpers are declared in <actual/pci.h>. */

#endif
