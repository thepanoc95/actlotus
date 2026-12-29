# Porting Actual to a new architecture or platform

The core never includes architecture-specific assembly or hardcoded
device addresses.  A port consists of an architecture directory and a
platform directory selected by the Makefile:

    arch/<arch>/       CPU-specific code (interrupts, timers, context switch)
    platform/<plat>/   boot protocol, console hardware, shutdown, linker script

Then build with:

    make ARCH=<arch> PLATFORM=<plat>

Update the `ifeq ($(ARCH),...)` section in the top-level `Makefile` to set
`TARGET`, `ARCH_CFLAGS`, and the linker emulation mode.

## Architecture port (`arch/<arch>/`)

Implement the contract in `include/actual/arch.h`:

* `arch_name()`
* `arch_irq_init()` - configure interrupt/timer hardware; called with
  interrupts disabled.  After it returns, enabling interrupts must make a
  periodic timer interrupt fire at `arch_tick_hz()` Hz.
* `arch_irq_save()`, `arch_irq_restore()`, `arch_irq_enable()`,
  `arch_irq_disable()` - exact interrupt state save/restore; `arch_irq_save`
  returns the previous state as `arch_flags_t`.
* `arch_idle_wait()` - with interrupts disabled, enable them, wait for an
  interrupt, and return with interrupts disabled.
* `arch_cpu_relax()` - spin-loop hint.
* `arch_halt()` - stop forever.
* `arch_context_switch(void **old_sp, void *new_sp)` - save callee-saved
  context on the current stack, store the stack pointer, switch to `new_sp`
  and return into the other context.  Fresh thread stacks are initialized by
  `kern/kthread.c` so that this switch returns to `kthread_trampoline`
  (symbol supplied by the architecture port), which calls
  `kthread_trampoline_c()`.
* `arch_time_init()`, `arch_clock_ms()`, `arch_delay_us()`, `arch_ticks()`,
  `arch_tick_hz()` - initialize a monotonic millisecond clock, busy delay,
  tick counter, and configured tick frequency.
* `isr_dispatch(struct trapframe *)` is the i386 entry name; equivalent
  interrupt glue in the port must:
  1. increment the tick counter on timer interrupts,
  2. acknowledge the interrupt controller *before* calling
     `kthread_timer_tick()` and `kthread_preempt_check()`,
  3. report CPU exceptions and call `arch_halt()`.

Provide `arch/<arch>/io_arch.h` if the architecture has port I/O or a cycle
counter used by platform-specific drivers.  `include/actual/io.h` includes
`<io_arch.h>` and provides generic MMIO/barrier helpers.  A port without
port I/O can supply empty/stub helpers or move PC-only drivers under the
platform directory.

If the platform has PCI, implement `pci_host_read32()` and
`pci_host_write32()` (declared in `include/actual/pci.h`); the portable
`kern/drivers/pci.c` enumeration and e1000 driver use those hooks.  The PC
implementation is in `platform/pc/pci_host.c`.

`arch/<arch>/switch.s` (or equivalent) provides `arch_context_switch` and
`kthread_trampoline`.  Keep assembly out of `kern/`.

For timer preemption, the IRQ handler must preserve the interrupted
register state completely (i386 uses a `pusha` trapframe and `iret`) so a
context switch inside the interrupt handler can later return to the
interrupted thread.

## Platform port (`platform/<plat>/`)

Implement `include/actual/platform.h`:

* `platform_name()`
* `platform_console_init()` and `platform_console_putc()` - raw output
  hardware; formatting is in `kern/console.c`.
* `platform_exit(int status)` - power off / test harness exit.
* Boot entry that normalizes firmware data into `struct boot_info` and calls
  `kernel_main(&bi)`.  The boot entry may do temporary early console setup
  before `console_init()` is called.
* Linker script ensuring the boot header is in the format/offset required by
  the boot loader and defining `_kernel_end`.  On PC/Multiboot the header
  must reside in the first 8 KiB of the ELF file.

`kern/main.c` owns all further initialization order.  Add platform drivers
to the build automatically via `PLAT_C_SRCS`/`S_SRCS` wildcard rules.

## Checklist for a new port

1. `make ARCH=<arch> PLATFORM=<plat>` produces an ELF.
2. Boot output reaches `console_init()`/`platform_console_init()`.
3. Timer IRQ fires and `arch_ticks()` advances.
4. `kthread_spawn()` creates a worker; `kthread_sleep_ms()` resumes while a
   CPU-bound worker is running (preemption self-test).
5. `make test` (or the port's equivalent harness) passes IPC and
   preemption tests.
6. No file under `kern/` or `include/actual/` contains target assembly or
   hardcoded target port numbers.
