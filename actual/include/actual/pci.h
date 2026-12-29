#ifndef ACTUAL_PCI_H
#define ACTUAL_PCI_H

#include <actual/types.h>

/*
 * PCI configuration-space access.  The platform supplies
 * pci_host_read32()/pci_host_write32() (PC: legacy 0xCF8/0xCFC ports;
 * other machines may use ECAM or firmware calls).  Drivers use the
 * platform-independent pci_read and pci_write helpers below.
 */
struct pci_dev {
	u8 bus, slot, func;
	u16 vendor, device;
	u32 bar[6];
	u8 irq;
};

u32 pci_host_read32(u8 bus, u8 slot, u8 func, u8 off);
void pci_host_write32(u8 bus, u8 slot, u8 func, u8 off, u32 val);

u32 pci_read32(const struct pci_dev *dev, u8 off);
void pci_write32(const struct pci_dev *dev, u8 off, u32 val);
u16 pci_read16(const struct pci_dev *dev, u8 off);
void pci_write16(const struct pci_dev *dev, u8 off, u16 val);
int pci_find_device(u16 vendor, u16 device, struct pci_dev *out);
int pci_find_class(u8 base_class, u8 subclass, struct pci_dev *out);
void pci_enable_bus_master(const struct pci_dev *dev);

#endif
