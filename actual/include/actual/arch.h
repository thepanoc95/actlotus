#ifndef ACTUAL_ARCH_H
#define ACTUAL_ARCH_H

/*
 * Architecture port contract.
 *
 * Everything outside arch/<arch>/ and platform/<platform>/ is written
 * against this interface and must not contain target-specific assembly
 * or assumptions about pointer size, endianness, interrupt controllers or
 * timer hardware.  A new port implements these hooks and supplies its own
 * entry point, linker script and low-level boot code.
 */

#include <actual/types.h>

typedef unsigned long arch_flags_t;

/* Identification. */
const char *arch_name(void);

/* Interrupt controller and timer setup.  Called with interrupts disabled. */
void arch_irq_init(void);

/* Interrupt state management.  arch_irq_save() returns the previous state. */
arch_flags_t arch_irq_save(void);
void arch_irq_restore(arch_flags_t flags);
void arch_irq_enable(void);
void arch_irq_disable(void);

/* Atomically enable interrupts and wait for the next event, then disable. */
void arch_idle_wait(void);

/* Stop this CPU forever. */
void arch_halt(void) __noreturn;

/* Advisory hint for spin loops (pause, yield, etc.). */
void arch_cpu_relax(void);

/* Low-level kernel thread context switch. */
void arch_context_switch(void **old_sp, void *new_sp);

/* Time base. */
void arch_time_init(void);
u64 arch_clock_ms(void);
void arch_delay_us(u32 us);
u64 arch_ticks(void);
u32 arch_tick_hz(void);

static inline void cpu_relax(void)
{
	arch_cpu_relax();
}

#endif
