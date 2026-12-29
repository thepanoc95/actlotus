#include <actual/pci.h>

u32 pci_read32(const struct pci_dev *dev, u8 off)
{
	return pci_host_read32(dev->bus, dev->slot, dev->func, off);
}

void pci_write32(const struct pci_dev *dev, u8 off, u32 val)
{
	pci_host_write32(dev->bus, dev->slot, dev->func, off, val);
}

u16 pci_read16(const struct pci_dev *dev, u8 off)
{
	u32 v = pci_read32(dev, (u8)(off & 0xfc));
	return (u16)(v >> ((off & 2) * 8));
}

void pci_write16(const struct pci_dev *dev, u8 off, u16 val)
{
	u32 v = pci_read32(dev, (u8)(off & 0xfc));
	u32 shift = (off & 2) * 8;
	v &= ~(0xffffu << shift);
	v |= (u32)val << shift;
	pci_write32(dev, (u8)(off & 0xfc), v);
}

static void pci_fill(u8 bus, u8 slot, u8 func, struct pci_dev *out)
{
	out->bus = bus;
	out->slot = slot;
	out->func = func;
	out->vendor = (u16)(pci_read32(out, 0) & 0xffff);
	out->device = (u16)(pci_read32(out, 0) >> 16);
	for (int i = 0; i < 6; i++)
		out->bar[i] = pci_read32(out, (u8)(0x10 + i * 4));
	out->irq = (u8)(pci_read32(out, 0x3c) & 0xff);
}

static int pci_match(u16 vendor, u16 device, u8 base_class, u8 subclass,
    struct pci_dev *out)
{
	for (int bus = 0; bus < 256; bus++) {
		for (int slot = 0; slot < 32; slot++) {
			for (int func = 0; func < 8; func++) {
				struct pci_dev tmp;
				u32 id;
				out->bus = (u8)bus;
				out->slot = (u8)slot;
				out->func = (u8)func;
				id = pci_read32(out, 0);
				if ((id & 0xffff) == 0xffff)
					continue;
				out->vendor = (u16)(id & 0xffff);
				out->device = (u16)(id >> 16);
				if (vendor != 0 || device != 0) {
					if (out->vendor != vendor ||
					    out->device != device)
						continue;
				} else {
					u32 classrev = pci_read32(out, 8);
					if ((u8)(classrev >> 24) != base_class ||
					    (u8)(classrev >> 16) != subclass)
						continue;
				}
				pci_fill((u8)bus, (u8)slot, (u8)func, &tmp);
				*out = tmp;
				return 0;
			}
		}
	}
	return -1;
}

int pci_find_device(u16 vendor, u16 device, struct pci_dev *out)
{
	return pci_match(vendor, device, 0, 0, out);
}

int pci_find_class(u8 base_class, u8 subclass, struct pci_dev *out)
{
	return pci_match(0, 0, base_class, subclass, out);
}

void pci_enable_bus_master(const struct pci_dev *dev)
{
	u16 cmd = pci_read16(dev, 0x04);
	cmd |= 0x0007; /* I/O space, memory space, bus master */
	pci_write16(dev, 0x04, cmd);
}
