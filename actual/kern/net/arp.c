#include <actual/net.h>
#include <actual/mm.h>
#include <actual/string.h>
#include <actual/time.h>
#include <actual/errno.h>

struct ethhdr_local {
	u8 dst[6];
	u8 src[6];
	u16 type;
} __packed;

struct arphdr {
	u16 htype;
	u16 ptype;
	u8 hlen;
	u8 plen;
	u16 oper;
	u8 sha[6];
	u32 spa;
	u8 tha[6];
	u32 tpa;
} __packed;

#define ARP_ENTRIES 16
#define ARP_PENDING 16
#define ARP_TIMEOUT_MS 1000
#define ARP_MAX_RETRIES 5
#define ARP_EXPIRE_MS 600000

enum arp_state { ARP_ST_FREE = 0, ARP_ST_PENDING, ARP_ST_RESOLVED };

struct arp_entry {
	enum arp_state state;
	struct netif *nif;
	u32 ip;
	u8 mac[6];
	u64 expire_ms;
	u64 retry_ms;
	int retries;
};

struct arp_pending_pkt {
	int used;
	struct netif *nif;
	u32 next_hop;
	u8 *data;
	size_t len;
};

static struct arp_entry table[ARP_ENTRIES];
static struct arp_pending_pkt pending[ARP_PENDING];

void arp_init(void)
{
	memset(table, 0, sizeof(table));
	memset(pending, 0, sizeof(pending));
}

static struct arp_entry *arp_find(struct netif *nif, u32 ip)
{
	int i;
	for (i = 0; i < ARP_ENTRIES; i++) {
		if (table[i].state != ARP_ST_FREE && table[i].nif == nif &&
		    table[i].ip == ip)
			return &table[i];
	}
	return NULL;
}

static struct arp_entry *arp_alloc(struct netif *nif, u32 ip)
{
	int i, oldest = -1;
	u64 oldest_exp = ~0ULL;
	struct arp_entry *e = arp_find(nif, ip);
	if (e)
		return e;
	for (i = 0; i < ARP_ENTRIES; i++) {
		if (table[i].state == ARP_ST_FREE) {
			e = &table[i];
			break;
		}
		if (table[i].expire_ms < oldest_exp) {
			oldest_exp = table[i].expire_ms;
			oldest = i;
		}
	}
	if (!e) {
		if (oldest < 0)
			return NULL;
		e = &table[oldest];
	}
	memset(e, 0, sizeof(*e));
	e->nif = nif;
	e->ip = ip;
	e->state = ARP_ST_PENDING;
	e->retry_ms = clock_ms();
	e->expire_ms = ~0ULL;
	return e;
}

static void arp_send_packet(struct netif *nif, const u8 dst_mac[6],
    const u8 *ip_pkt, size_t len)
{
	u8 frame[ETH_FRAME_MAX];
	struct ethhdr_local *eth = (struct ethhdr_local *)frame;
	if (len + sizeof(*eth) > sizeof(frame))
		return;
	memcpy(eth->dst, dst_mac, 6);
	memcpy(eth->src, nif->mac, 6);
	eth->type = htons(ETH_TYPE_ARP); /* overwritten below */
	eth->type = htons(ETH_TYPE_IP);
	memcpy(frame + sizeof(*eth), ip_pkt, len);
	netif_tx(nif, frame, len + sizeof(*eth));
}

static void arp_send_request(struct netif *nif, u32 target_ip)
{
	u8 frame[sizeof(struct ethhdr_local) + sizeof(struct arphdr)];
	struct ethhdr_local *eth = (struct ethhdr_local *)frame;
	struct arphdr *arp = (struct arphdr *)(frame + sizeof(*eth));
	memset(frame, 0, sizeof(frame));
	memset(eth->dst, 0xff, 6);
	memcpy(eth->src, nif->mac, 6);
	eth->type = htons(ETH_TYPE_ARP);
	arp->htype = htons(1);
	arp->ptype = htons(ETH_TYPE_IP);
	arp->hlen = 6;
	arp->plen = 4;
	arp->oper = htons(1);
	memcpy(arp->sha, nif->mac, 6);
	arp->spa = htonl(nif->ip);
	memset(arp->tha, 0, 6);
	arp->tpa = htonl(target_ip);
	netif_tx(nif, frame, sizeof(frame));
}

static void arp_flush_pending(struct netif *nif, u32 ip, const u8 mac[6])
{
	int i;
	for (i = 0; i < ARP_PENDING; i++) {
		if (!pending[i].used || pending[i].nif != nif ||
		    pending[i].next_hop != ip)
			continue;
		arp_send_packet(nif, mac, pending[i].data, pending[i].len);
		kfree(pending[i].data);
		memset(&pending[i], 0, sizeof(pending[i]));
	}
}

void arp_input(struct netif *nif, const void *pkt, size_t len)
{
	const struct arphdr *arp = pkt;
	struct arp_entry *e;
	u32 spa, tpa;
	u8 sha[6];
	if (len < sizeof(*arp))
		return;
	if (ntohs(arp->htype) != 1 || ntohs(arp->ptype) != ETH_TYPE_IP ||
	    arp->hlen != 6 || arp->plen != 4)
		return;
	spa = ntohl(arp->spa);
	tpa = ntohl(arp->tpa);
	memcpy(sha, arp->sha, 6);
	if (spa != 0) {
		e = arp_alloc(nif, spa);
		if (e) {
			memcpy(e->mac, sha, 6);
			e->state = ARP_ST_RESOLVED;
			e->expire_ms = clock_ms() + ARP_EXPIRE_MS;
			e->retries = 0;
			arp_flush_pending(nif, spa, sha);
		}
	}
	if (ntohs(arp->oper) == 1 && (tpa == nif->ip || tpa == 0xffffffffu)) {
		u8 frame[sizeof(struct ethhdr_local) + sizeof(struct arphdr)];
		struct ethhdr_local *eth = (struct ethhdr_local *)frame;
		struct arphdr *rep = (struct arphdr *)(frame + sizeof(*eth));
		memset(frame, 0, sizeof(frame));
		memcpy(eth->dst, sha, 6);
		memcpy(eth->src, nif->mac, 6);
		eth->type = htons(ETH_TYPE_ARP);
		rep->htype = htons(1);
		rep->ptype = htons(ETH_TYPE_IP);
		rep->hlen = 6;
		rep->plen = 4;
		rep->oper = htons(2);
		memcpy(rep->sha, nif->mac, 6);
		rep->spa = htonl(nif->ip);
		memcpy(rep->tha, sha, 6);
		rep->tpa = htonl(spa);
		netif_tx(nif, frame, sizeof(frame));
	}
}

int arp_lookup(struct netif *nif, u32 ip, u8 mac_out[ETH_ALEN])
{
	struct arp_entry *e = arp_find(nif, ip);
	if (!e || e->state != ARP_ST_RESOLVED)
		return -EAGAIN;
	memcpy(mac_out, e->mac, 6);
	return 0;
}

int arp_resolve(struct netif *nif, u32 ip, u8 mac_out[ETH_ALEN])
{
	struct arp_entry *e;
	u64 now = clock_ms();
	if (arp_lookup(nif, ip, mac_out) == 0)
		return 0;
	if (!nif || !(nif->flags & NETIF_F_ARP) || ip == 0 ||
	    ip == 0xffffffffu)
		return -ENETUNREACH;
	e = arp_alloc(nif, ip);
	if (!e)
		return -ENOMEM;
	if (now >= e->retry_ms) {
		arp_send_request(nif, ip);
		e->retry_ms = now + ARP_TIMEOUT_MS;
		e->retries++;
	}
	return -EAGAIN;
}

int arp_queue_packet(struct netif *nif, u32 next_hop, u8 *ip_pkt, size_t len)
{
	int i;
	for (i = 0; i < ARP_PENDING; i++) {
		if (!pending[i].used) {
			u8 mac[ETH_ALEN];
			pending[i].used = 1;
			pending[i].nif = nif;
			pending[i].next_hop = next_hop;
			pending[i].data = ip_pkt;
			pending[i].len = len;
			arp_resolve(nif, next_hop, mac);
			return 0;
		}
	}
	kfree(ip_pkt);
	return -ENOBUFS;
}

void arp_timer(void)
{
	u64 now = clock_ms();
	int i;
	for (i = 0; i < ARP_ENTRIES; i++) {
		struct arp_entry *e = &table[i];
		if (e->state == ARP_ST_FREE)
			continue;
		if (e->state == ARP_ST_RESOLVED) {
			if (now >= e->expire_ms)
				memset(e, 0, sizeof(*e));
			continue;
		}
		if (e->state == ARP_ST_PENDING) {
			if (e->retries >= ARP_MAX_RETRIES) {
				memset(e, 0, sizeof(*e));
				continue;
			}
			if (now >= e->retry_ms) {
				arp_send_request(e->nif, e->ip);
				e->retry_ms = now + ARP_TIMEOUT_MS;
				e->retries++;
			}
		}
	}
}
