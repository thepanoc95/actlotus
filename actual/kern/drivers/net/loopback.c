#include <actual/net.h>
#include <actual/string.h>
#include <actual/errno.h>

#define LO_RING 32

struct lo_slot {
	u16 len;
	u8 data[ETH_FRAME_MAX];
};

struct lo_priv {
	struct lo_slot ring[LO_RING];
	u16 head, tail, count;
};

static struct netif lo_netif;
static struct lo_priv lo_priv;

static int lo_send(struct netif *nif, const void *frame, size_t len)
{
	struct lo_priv *p = nif->priv;
	struct lo_slot *slot;
	if (len > ETH_FRAME_MAX)
		return -EMSGSIZE;
	if (p->count >= LO_RING)
		return -ENOBUFS;
	slot = &p->ring[p->tail];
	slot->len = (u16)len;
	memcpy(slot->data, frame, len);
	p->tail = (u16)((p->tail + 1) % LO_RING);
	p->count++;
	return 0;
}

static void lo_poll(struct netif *nif)
{
	struct lo_priv *p = nif->priv;
	u8 tmp[ETH_FRAME_MAX];
	while (p->count > 0) {
		struct lo_slot *slot = &p->ring[p->head];
		u16 len = slot->len;
		memcpy(tmp, slot->data, len);
		p->head = (u16)((p->head + 1) % LO_RING);
		p->count--;
		netif_rx(nif, tmp, len);
	}
}

static const struct netif_ops lo_ops = {
	.send = lo_send,
	.poll = lo_poll,
};

int loopback_init(void)
{
	memset(&lo_netif, 0, sizeof(lo_netif));
	memset(&lo_priv, 0, sizeof(lo_priv));
	strlcpy(lo_netif.name, "lo0", sizeof(lo_netif.name));
	lo_netif.mac[0] = 0x02;
	lo_netif.mac[5] = 0x01;
	lo_netif.mtu = ETH_MTU;
	lo_netif.flags = NETIF_F_UP | NETIF_F_LOOPBACK | NETIF_F_BROADCAST;
	lo_netif.ops = &lo_ops;
	lo_netif.priv = &lo_priv;
	lo_netif.ip = IP4(127, 0, 0, 1);
	lo_netif.netmask = IP4(255, 0, 0, 0);
	return netif_register(&lo_netif);
}
