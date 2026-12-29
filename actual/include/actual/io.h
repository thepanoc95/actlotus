#ifndef ACTUAL_IO_H
#define ACTUAL_IO_H

#include <actual/types.h>
#include <io_arch.h>

/*
 * Platform I/O primitives.  Port I/O and cycle counters live in the
 * architecture-provided <io_arch.h>; MMIO and barriers are generic.
 */

static inline u32 mmio_read32(volatile void *addr)
{
	return *(volatile u32 *)addr;
}

static inline void mmio_write32(volatile void *addr, u32 val)
{
	*(volatile u32 *)addr = val;
}

static inline void memory_barrier(void)
{
	__asm__ volatile("" ::: "memory");
}

#endif
