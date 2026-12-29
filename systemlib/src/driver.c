#include <actual/driver.h>
#include <actual/system.h>
#include <errno.h>

long actual_device_claim(const char *name, uint32_t flags)
{
	return actual_kernel_call(ACTUAL_KCALL_DEVICE_CLAIM,
	    (unsigned long)(uintptr_t)name, (unsigned long)flags, 0, 0, 0, 0);
}

long actual_device_release(long handle)
{
	return actual_kernel_call(ACTUAL_KCALL_DEVICE_RELEASE,
	    (unsigned long)handle, 0, 0, 0, 0, 0);
}

long actual_mmio_map(uint64_t phys, size_t length, void **virt_out)
{
	return actual_kernel_call(ACTUAL_KCALL_MMIO_MAP,
	    (unsigned long)phys, (unsigned long)length,
	    (unsigned long)(uintptr_t)virt_out, 0, 0, 0);
}

long actual_mmio_unmap(void *virt, size_t length)
{
	return actual_kernel_call(ACTUAL_KCALL_MMIO_UNMAP,
	    (unsigned long)(uintptr_t)virt, (unsigned long)length, 0, 0, 0, 0);
}

long actual_io_permission(unsigned int port, unsigned int count, int allow)
{
	return actual_kernel_call(ACTUAL_KCALL_IO_PERMISSION,
	    (unsigned long)port, (unsigned long)count, (unsigned long)allow,
	    0, 0, 0);
}

long actual_irq_attach(unsigned int irq, uint32_t flags, long *handle_out)
{
	return actual_kernel_call(ACTUAL_KCALL_IRQ_ATTACH,
	    (unsigned long)irq, (unsigned long)flags,
	    (unsigned long)(uintptr_t)handle_out, 0, 0, 0);
}

long actual_irq_wait(long handle, uint32_t timeout_ms)
{
	return actual_kernel_call(ACTUAL_KCALL_IRQ_WAIT,
	    (unsigned long)handle, (unsigned long)timeout_ms, 0, 0, 0, 0);
}

long actual_dma_alloc(size_t length, uint64_t *phys_out, void **virt_out)
{
	return actual_kernel_call(ACTUAL_KCALL_DMA_ALLOC,
	    (unsigned long)length, (unsigned long)(uintptr_t)phys_out,
	    (unsigned long)(uintptr_t)virt_out, 0, 0, 0);
}

long actual_dma_free(void *virt, size_t length)
{
	return actual_kernel_call(ACTUAL_KCALL_DMA_FREE,
	    (unsigned long)(uintptr_t)virt, (unsigned long)length, 0, 0, 0, 0);
}
