/*
 * PC PCI configuration mechanism #1 (0xCF8/0xCFC).  Kept in the platform
 * layer so the portable driver core has no hardcoded x86 I/O ports.
 */
#include <actual/pci.h>
#include <actual/io.h>

#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

static u32 pci_addr(u8 bus, u8 slot, u8 func, u8 off)
{
	return 0x80000000u | ((u32)bus << 16) | ((u32)slot << 11) |
	       ((u32)func << 8) | ((u32)off & 0xfcu);
}

u32 pci_host_read32(u8 bus, u8 slot, u8 func, u8 off)
{
	outl(PCI_CONFIG_ADDR, pci_addr(bus, slot, func, off));
	return inl(PCI_CONFIG_DATA);
}

void pci_host_write32(u8 bus, u8 slot, u8 func, u8 off, u32 val)
{
	outl(PCI_CONFIG_ADDR, pci_addr(bus, slot, func, off));
	outl(PCI_CONFIG_DATA, val);
}
