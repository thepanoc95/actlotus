# Actual kernel architecture

Actual is a small preemptive microkernel for Actlotus OS.  The portable core
in `kern/`, `include/actual/` talks only to two contracts:

* `include/actual/arch.h` - CPU architecture: interrupt masking, interrupt
  controller/timer setup, idle wait, context switch, clock, halt.
* `include/actual/platform.h` - machine/platform: boot information,
  firmware memory discovery, console hardware, shutdown/exit.

Everything machine-specific (i386 assembly, GDT/IDT, PIC, PIT, TSC, port I/O,
Multiboot parsing, VGA/serial hardware) is under `arch/i386/` and
`platform/pc/`.  A port to another architecture supplies those files and a
corresponding `io_arch.h`; see `docs/PORTING.md`.

## Boot flow

1. `platform/pc/boot.s` is a Multiboot v1 entry point.  It places the
   Multiboot header in the first 8 KiB of the ELF, sets up a bootstrap stack,
   pushes `magic` and `mbi` as arguments, and calls `platform_entry`.
2. `platform/pc/startup.c` initializes console hardware, validates the
   Multiboot magic, copies the command line to a private buffer (the boot
   loader area is later reused by the heap), and fills `struct boot_info`.
3. `kern/main.c:kernel_main` initializes console, heap, time base, kernel
   threads, interrupts (PIC/PIT), IPC, and prints a banner.
4. Interrupts are enabled.  The kernel creates an `echo` service and runs a
   demo IPC call.
5. Networking initializes loopback, PCI and e1000, then the rump host layer
   is brought up.
6. `selftest_run()` runs tests.  If `selftest` is on the kernel command line,
   the platform exits via QEMU isa-debug-exit; otherwise the main thread
   blocks forever and the scheduler runs services and timers.

## Scheduler and preemption

`kern/kthread.c` implements fixed-size kernel threads (`KTHREAD_MAX`) with
preallocated heap stacks.  States are UNUSED, READY, RUNNING, BLOCKED, and
ZOMBIE.  Scheduling is round-robin among READY threads.

* Every PIT IRQ0 (`arch/i386/arch.c:isr_dispatch`) increments `timer_ticks`,
  sends EOI *before* any context switch, calls `kthread_timer_tick()`, then
  `kthread_preempt_check()`.
* `kthread_timer_tick()` dequeues expired `wake_deadline` timers and sets
  `need_resched` if another thread is runnable.
* `kthread_preempt_check()` calls `schedule_locked()` with interrupts
  disabled; `arch_context_switch()` saves the callee-saved registers and
  switches stacks.  Fresh contexts return through `kthread_trampoline`
  (`arch/i386/switch.s`), which calls `kthread_trampoline_c()` and enables
  interrupts before entering the thread body.
* When no thread is runnable, `schedule_locked()` calls `net_poll_all()`
  (polled drivers), then `arch_idle_wait()` (`sti; hlt; cli`) until the next
  interrupt.  Non-joinable exited threads are reaped by the timer tick
  (their stacks and slots are reclaimed), while joinable threads stay
  zombies until `kthread_join()`.
* Blocking primitives (`kthread_block`, `kthread_sleep_ms`, IPC receive)
  transition the current thread under an IRQ-save critical section so a
  wakeup cannot be lost between the state change and the context switch.

IRQ-save sections are also used in the heap allocator and IPC queues.  On a
single CPU this is sufficient to protect kernel data structures; SMP would
require real spinlocks and IPIs.

## IPC and services

`kern/ipc.c` provides named message ports:

* bounded FIFO queues (`IPC_MAX_QUEUE`, `IPC_DATA_MAX` bytes per message),
* `ipc_send` (asynchronous enqueue + wake one receiver + yield),
* `ipc_recv` with optional timeout, implemented as blocking waiters on the
  port queue,
* `ipc_call` / `ipc_reply` using per-thread reply ports.

`kern/service.c` creates an in-kernel thread per registered service; the
service thread loops on `ipc_recv`, invokes a handler, and sends the reply
through the request's reply port.  The echo service used by the boot demo
and self-test is one such service.  The long-term direction is to move
services (VFS, block devices, network servers, rump-hosted filesystems)
behind the same message ABI, with capability-based port rights once user
mode exists.

## Memory and time

`kern/mm.c` is a first-fit free-list heap with 16-byte alignment over a
region starting at `_kernel_end`, capped at 24 MiB within discovered RAM.
`kmalloc/kfree/krealloc` disable interrupts around list manipulation.
There is no virtual memory, guard pages, or per-thread address space yet.

`kern/time.c` delegates to the architecture.  On i386,
`arch/i386/time.c` calibrates the TSC against PIT channel 2 and provides
millisecond clock/delay; PIT channel 0 generates the scheduler tick at
1000 Hz.  `arch_ticks()` returns the IRQ tick count.

## Networking

`kern/net/` implements a small IPv4 stack:

* Ethernet framing and interface registry (`net.c`),
* ARP cache with pending packet queue (`arp.c`),
* IPv4 input/output, checksums, ICMP echo request/reply (`ipv4.c`),
* UDP endpoints (`udp.c`),
* TCP client state machine with retransmission timer and close (`tcp.c`).

`kern/drivers/net/loopback.c` and `e1000.c` are polled.  Generic PCI
enumeration lives in `kern/drivers/pci.c`; it calls the platform hooks
`pci_host_read32()`/`pci_host_write32()` declared in `include/actual/pci.h`.
`platform/pc/pci_host.c` implements them with PC mechanism-1 ports, keeping
the port numbers and port I/O out of the portable core.  `net_poll_all()` is
called from the scheduler idle path and blocking network waits.

## Actual Lotus userspace

Actual Lotus userspace is composed of an `rc` shell port and an Actual
system library that programs and drivers built with `rc` scripts depend on.
Today all code is ring-0 in a single address space; the roadmap for user
mode, ELF loading, the system-library ABI and the rc-driven driver model is
in `docs/USERSPACE.md`.  The IPC service model and rump-hosted VFS services
are intended to be exposed through that system library once address-space
isolation exists.

## Rump host layer

`kern/rump/rumpuser.c` implements NetBSD's rumpuser hypercall ABI (v17) on
top of Actual threads, scheduler blocking, heap, time, and console.
`docs/RUMP.md` documents coverage, synchronization design, and how NetBSD
rump components (rumpvfs, rumpfs_msdos, rumpfs_nfs, rumpnet) are linked and
brought up.
