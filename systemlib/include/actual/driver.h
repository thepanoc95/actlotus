#ifndef _ACTUAL_DRIVER_H
#define _ACTUAL_DRIVER_H

#include <stddef.h>
#include <stdint.h>
#include <actual/system.h>

/*
 * Driver/resource service interface.  Programs and drivers built with rc
 * scripts call these wrappers rather than touching kernel internals.  The
 * opcodes below reserve the ABI; backends that do not implement them yet
 * return -ENOSYS.
 */
#define ACTUAL_KCALL_DEVICE_CLAIM   0x1001u
#define ACTUAL_KCALL_DEVICE_RELEASE 0x1002u
#define ACTUAL_KCALL_MMIO_MAP       0x1003u
#define ACTUAL_KCALL_MMIO_UNMAP     0x1004u
#define ACTUAL_KCALL_IO_PERMISSION  0x1005u
#define ACTUAL_KCALL_IRQ_ATTACH     0x1006u
#define ACTUAL_KCALL_IRQ_WAIT       0x1007u
#define ACTUAL_KCALL_DMA_ALLOC      0x1008u
#define ACTUAL_KCALL_DMA_FREE       0x1009u

/* Claim flags describe what a driver needs before it is started. */
#define ACTUAL_RESOURCE_MMIO 0x0001u
#define ACTUAL_RESOURCE_IO   0x0002u
#define ACTUAL_RESOURCE_IRQ  0x0004u
#define ACTUAL_RESOURCE_DMA  0x0008u

#define ACTUAL_IRQ_SHARED    0x0001u

long actual_device_claim(const char *name, uint32_t flags);
long actual_device_release(long handle);
long actual_mmio_map(uint64_t phys, size_t length, void **virt_out);
long actual_mmio_unmap(void *virt, size_t length);
long actual_io_permission(unsigned int port, unsigned int count, int allow);
long actual_irq_attach(unsigned int irq, uint32_t flags, long *handle_out);
long actual_irq_wait(long handle, uint32_t timeout_ms);
long actual_dma_alloc(size_t length, uint64_t *phys_out, void **virt_out);
long actual_dma_free(void *virt, size_t length);

#endif
