/*
 * Generic Intel 8254x/82574 (e1000) polled network driver.
 *
 * Supports the legacy RX/TX descriptor layout used by the 82540EM and
 * compatible controllers.  No interrupts are used; the network core polls
 * the device from the scheduler and from blocking socket waits.
 */
#include <actual/net.h>
#include <actual/io.h>
#include <actual/arch.h>
#include <actual/string.h>
#include <actual/time.h>
#include <actual/console.h>
#include <actual/errno.h>

#define E1000_REG_CTRL   0x0000
#define E1000_REG_STATUS 0x0008
#define E1000_REG_EERD   0x0014
#define E1000_REG_ICR    0x00C0
#define E1000_REG_IMS    0x00D0
#define E1000_REG_IMC    0x00D8
#define E1000_REG_RCTL   0x0100
#define E1000_REG_TCTL   0x0400
#define E1000_REG_TIPG   0x0410
#define E1000_REG_RDBAL  0x2800
#define E1000_REG_RDBAH  0x2804
#define E1000_REG_RDLEN  0x2808
#define E1000_REG_RDH    0x2810
#define E1000_REG_RDT    0x2818
#define E1000_REG_TDBAL  0x3800
#define E1000_REG_TDBAH  0x3804
#define E1000_REG_TDLEN  0x3808
#define E1000_REG_TDH    0x3810
#define E1000_REG_TDT    0x3818
#define E1000_REG_RAL    0x5400
#define E1000_REG_RAH    0x5404
#define E1000_REG_MTA    0x5200

#define CTRL_RST      (1u << 26)
#define CTRL_SLU      (1u << 6)
#define RCTL_EN       (1u << 1)
#define RCTL_SBP      (1u << 2)
#define RCTL_UPE      (1u << 3)
#define RCTL_MPE      (1u << 4)
#define RCTL_LPE      (1u << 5)
#define RCTL_BAM      (1u << 15)
#define RCTL_SECRC    (1u << 26)
#define TCTL_EN       (1u << 1)
#define TCTL_PSP      (1u << 3)
#define TXD_CMD_EOP   0x01
#define TXD_CMD_IFCS  0x02
#define TXD_CMD_RS    0x08
#define RXD_STATUS_DD 0x01
#define TXD_STATUS_DD 0x01

#define RX_RING_SIZE 32
#define TX_RING_SIZE 16
#define RX_BUF_SIZE  2048

struct e1000_rx_desc {
	u64 addr;
	u16 length;
	u16 checksum;
	u8 status;
	u8 errors;
	u16 special;
} __packed;

struct e1000_tx_desc {
	u64 addr;
	u16 length;
	u8 cso;
	u8 cmd;
	u8 status;
	u8 css;
	u16 special;
} __packed;

struct e1000_priv {
	volatile u8 *mmio;
	struct e1000_rx_desc *rx_ring;
	struct e1000_tx_desc *tx_ring;
	u8 *rx_bufs;
	u8 *tx_bufs;
	u32 rx_next;
	u32 tx_tail;
	u32 tx_count;
};

static struct netif e1000_netif;
static struct e1000_priv e1000_priv;
static struct e1000_rx_desc e1000_rx_ring[RX_RING_SIZE] __aligned(16);
static struct e1000_tx_desc e1000_tx_ring[TX_RING_SIZE] __aligned(16);
static u8 e1000_rx_bufs[RX_RING_SIZE][RX_BUF_SIZE] __aligned(16);
static u8 e1000_tx_bufs[TX_RING_SIZE][ETH_FRAME_MAX] __aligned(16);

static inline u32 e1000_read(struct e1000_priv *p, u32 reg)
{
	return *(volatile u32 *)(p->mmio + reg);
}

static inline void e1000_write(struct e1000_priv *p, u32 reg, u32 val)
{
	*(volatile u32 *)(p->mmio + reg) = val;
	memory_barrier();
}

static const u16 e1000_ids[] = {
	0x100e, /* 82540EM */
	0x100f, /* 82545EM */
	0x1004, /* 82543GC */
	0x10d3, /* 82574L */
	0x15a1, /* 82574L variant */
	0x153a, /* I217-LM */
	0x15b8, /* 82579LM */
	0x15d8, /* I219-V */
};

static int e1000_read_mac(struct e1000_priv *p, u8 mac[6])
{
	u32 ral = e1000_read(p, E1000_REG_RAL);
	u32 rah = e1000_read(p, E1000_REG_RAH);
	u16 w0, w1, w2;
	if ((ral | rah) != 0 && !((ral & 0xffff) == 0xffff && (ral >> 16) == 0xffff)) {
		mac[0] = (u8)ral;
		mac[1] = (u8)(ral >> 8);
		mac[2] = (u8)(ral >> 16);
		mac[3] = (u8)(ral >> 24);
		mac[4] = (u8)rah;
		mac[5] = (u8)(rah >> 8);
		/* Reject the all-ones/invalid values some firmware leaves. */
		if (mac[0] == 0xff && mac[1] == 0xff && mac[2] == 0xff)
			goto eeprom;
		return 0;
	}
eeprom:
	/* Read the first three words from the EEPROM. */
	for (int i = 0; i < 3; i++) {
		u32 v;
		int tries;
		e1000_write(p, E1000_REG_EERD, 1u | ((u32)i << 8));
		for (tries = 0; tries < 10000; tries++) {
			v = e1000_read(p, E1000_REG_EERD);
			if (v & (1u << 4))
				break;
			delay_us(5);
		}
		if (tries == 10000)
			return -EIO;
		w0 = (u16)(v >> 16);
		if (i == 0) {
			mac[0] = (u8)w0;
			mac[1] = (u8)(w0 >> 8);
		} else if (i == 1) {
			mac[2] = (u8)w0;
			mac[3] = (u8)(w0 >> 8);
		} else {
			mac[4] = (u8)w0;
			mac[5] = (u8)(w0 >> 8);
		}
	}
	(void)w1;
	(void)w2;
	return 0;
}

static int e1000_send(struct netif *nif, const void *frame, size_t len)
{
	struct e1000_priv *p = nif->priv;
	struct e1000_tx_desc *desc;
	u32 idx;
	u64 deadline;
	if (len > ETH_FRAME_MAX)
		return -EMSGSIZE;
	if (p->tx_count >= TX_RING_SIZE) {
		/* Reclaim completed descriptors; the ring is small, so a short
		 * bounded wait is preferable to dropping every burst packet. */
		deadline = clock_ms() + 50;
		while (p->tx_count >= TX_RING_SIZE && clock_ms() < deadline) {
			u32 clean = (p->tx_tail + TX_RING_SIZE - p->tx_count) %
			    TX_RING_SIZE;
			if (p->tx_ring[clean].status & TXD_STATUS_DD) {
				p->tx_count--;
			} else {
				memory_barrier();
				cpu_relax();
			}
		}
		if (p->tx_count >= TX_RING_SIZE)
			return -ENOBUFS;
	}
	idx = p->tx_tail;
	desc = &p->tx_ring[idx];
	memcpy(p->tx_bufs + idx * ETH_FRAME_MAX, frame, len);
	desc->addr = (u64)(uintptr_t)(p->tx_bufs + idx * ETH_FRAME_MAX);
	desc->length = (u16)len;
	desc->cso = 0;
	desc->cmd = TXD_CMD_EOP | TXD_CMD_IFCS | TXD_CMD_RS;
	desc->status = 0;
	desc->css = 0;
	desc->special = 0;
	memory_barrier();
	e1000_write(p, E1000_REG_TDT, (idx + 1) % TX_RING_SIZE);
	p->tx_tail = (idx + 1) % TX_RING_SIZE;
	p->tx_count++;
	return 0;
}

static void e1000_poll(struct netif *nif)
{
	struct e1000_priv *p = nif->priv;
	int budget = RX_RING_SIZE;
	u8 frame[ETH_FRAME_MAX];
	while (budget-- > 0) {
		u32 i = p->rx_next;
		struct e1000_rx_desc *desc = &p->rx_ring[i];
		u16 len;
		if (!(desc->status & RXD_STATUS_DD))
			break;
		len = desc->length;
		if (!(desc->errors) && len > 0 && len <= ETH_FRAME_MAX) {
			memcpy(frame, p->rx_bufs + i * RX_BUF_SIZE, len);
			/* Re-arm before handing the frame up, since the stack
			 * may transmit a reply while handling it. */
			desc->status = 0;
			desc->errors = 0;
			desc->length = 0;
			memory_barrier();
			e1000_write(p, E1000_REG_RDT, i);
			p->rx_next = (i + 1) % RX_RING_SIZE;
			netif_rx(nif, frame, len);
		} else {
			desc->status = 0;
			memory_barrier();
			e1000_write(p, E1000_REG_RDT, i);
			p->rx_next = (i + 1) % RX_RING_SIZE;
		}
	}
	/* Reclaim TX descriptors when convenient. */
	while (p->tx_count > 0) {
		u32 clean = (p->tx_tail + TX_RING_SIZE - p->tx_count) % TX_RING_SIZE;
		if (!(p->tx_ring[clean].status & TXD_STATUS_DD))
			break;
		p->tx_count--;
	}
}

static const struct netif_ops e1000_ops = {
	.send = e1000_send,
	.poll = e1000_poll,
};

static int e1000_probe(struct pci_dev *dev)
{
	u32 bar0;
	u64 phys;
	struct e1000_priv *p = &e1000_priv;
	int i;

	bar0 = dev->bar[0];
	if (bar0 & 1)
		return -ENODEV; /* legacy I/O BAR unsupported */
	phys = (u64)(bar0 & ~0x0fu);
	if (phys == 0)
		return -ENODEV;
	pci_enable_bus_master(dev);
	p->mmio = (volatile u8 *)(uintptr_t)phys;

	/* Reset the controller. */
	e1000_write(p, E1000_REG_IMC, 0xffffffffu);
	e1000_write(p, E1000_REG_CTRL, e1000_read(p, E1000_REG_CTRL) | CTRL_RST);
	delay_ms(10);
	e1000_write(p, E1000_REG_IMC, 0xffffffffu);
	(void)e1000_read(p, E1000_REG_ICR);
	if (e1000_read_mac(p, e1000_netif.mac) != 0)
		return -EIO;
	e1000_write(p, E1000_REG_CTRL, e1000_read(p, E1000_REG_CTRL) | CTRL_SLU);
	for (i = 0; i < 128; i++)
		e1000_write(p, E1000_REG_MTA + (u32)i * 4, 0);
	e1000_write(p, E1000_REG_RAL,
	    (u32)e1000_netif.mac[0] | ((u32)e1000_netif.mac[1] << 8) |
	    ((u32)e1000_netif.mac[2] << 16) | ((u32)e1000_netif.mac[3] << 24));
	e1000_write(p, E1000_REG_RAH,
	    (u32)e1000_netif.mac[4] | ((u32)e1000_netif.mac[5] << 8) |
	    0x80000000u);

	p->rx_ring = e1000_rx_ring;
	p->tx_ring = e1000_tx_ring;
	p->rx_bufs = &e1000_rx_bufs[0][0];
	p->tx_bufs = &e1000_tx_bufs[0][0];
	p->rx_next = 0;
	p->tx_tail = 0;
	p->tx_count = 0;
	memset(e1000_rx_ring, 0, sizeof(e1000_rx_ring));
	memset(e1000_tx_ring, 0, sizeof(e1000_tx_ring));
	for (i = 0; i < RX_RING_SIZE; i++) {
		e1000_rx_ring[i].addr =
		    (u64)(uintptr_t)&e1000_rx_bufs[i][0];
		e1000_rx_ring[i].status = 0;
	}
	for (i = 0; i < TX_RING_SIZE; i++) {
		e1000_tx_ring[i].addr =
		    (u64)(uintptr_t)&e1000_tx_bufs[i][0];
		e1000_tx_ring[i].status = TXD_STATUS_DD;
	}

	e1000_write(p, E1000_REG_RDBAL, (u32)(uintptr_t)e1000_rx_ring);
	e1000_write(p, E1000_REG_RDBAH, 0);
	e1000_write(p, E1000_REG_RDLEN, RX_RING_SIZE * sizeof(struct e1000_rx_desc));
	e1000_write(p, E1000_REG_RDH, 0);
	e1000_write(p, E1000_REG_RDT, RX_RING_SIZE - 1);
	e1000_write(p, E1000_REG_RCTL, RCTL_EN | RCTL_SBP | RCTL_UPE |
	    RCTL_MPE | RCTL_LPE | RCTL_BAM | RCTL_SECRC);

	e1000_write(p, E1000_REG_TDBAL, (u32)(uintptr_t)e1000_tx_ring);
	e1000_write(p, E1000_REG_TDBAH, 0);
	e1000_write(p, E1000_REG_TDLEN, TX_RING_SIZE * sizeof(struct e1000_tx_desc));
	e1000_write(p, E1000_REG_TDH, 0);
	e1000_write(p, E1000_REG_TDT, 0);
	e1000_write(p, E1000_REG_TIPG, 0x0060200Au);
	e1000_write(p, E1000_REG_TCTL, TCTL_EN | TCTL_PSP | (0x10u << 4) |
	    (0x40u << 12));
	(void)e1000_read(p, E1000_REG_STATUS);
	return 0;
}

int e1000_init(void)
{
	struct pci_dev dev;
	int found = 0;
	for (size_t i = 0; i < ARRAY_SIZE(e1000_ids); i++) {
		if (pci_find_device(0x8086, e1000_ids[i], &dev) == 0) {
			found = 1;
			break;
		}
	}
	if (!found) {
		/* Class 0x02/0x00 = Ethernet controller, for variants whose
		 * device ID is not in the table above. */
		if (pci_find_class(0x02, 0x00, &dev) != 0) {
			console_puts("e1000: no Intel e1000-compatible NIC found\n");
			return -ENODEV;
		}
	}
	memset(&e1000_netif, 0, sizeof(e1000_netif));
	memset(&e1000_priv, 0, sizeof(e1000_priv));
	strlcpy(e1000_netif.name, "eth0", sizeof(e1000_netif.name));
	e1000_netif.mtu = ETH_MTU;
	e1000_netif.flags = NETIF_F_UP | NETIF_F_BROADCAST | NETIF_F_ARP;
	e1000_netif.ops = &e1000_ops;
	e1000_netif.priv = &e1000_priv;
	if (e1000_probe(&dev) != 0) {
		console_puts("e1000: probe failed\n");
		return -EIO;
	}
	if (netif_register(&e1000_netif) != 0)
		return -EIO;
	console_printf("e1000: %04x:%04x at %02x:%02x.%d mac ",
	    dev.vendor, dev.device, dev.bus, dev.slot, dev.func);
	for (int i = 0; i < 6; i++) {
		console_printf("%02x", e1000_netif.mac[i]);
		if (i != 5)
			console_putc(':');
	}
	console_putc('\n');
	return 0;
}
