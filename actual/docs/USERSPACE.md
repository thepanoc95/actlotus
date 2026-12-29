# Actual Lotus userspace

Actual Lotus userspace is planned around two foundational pieces:

1. **An `rc` shell port** - the command interpreter/scripting shell used on
   Actual Lotus.  Scripts written for `rc` are the supported way to compose
   programs, services and drivers.
2. **The Actual system library** - the stable user/kernel-facing runtime
   that programs and drivers built with `rc` scripts depend on.  It is the
   single library surface for process control, memory, IPC/port access,
   VFS/name lookup, device access and standard utility routines.  (The final
   library name/API is still an open design item; it is referred to here as
   the Actual system library.)

Neither piece is ported yet.  This document records the requirement so the
kernel foundation is shaped to host them rather than assuming an ad-hoc
userspace.

## Component roles

### `rc` shell port
* Runs as an ordinary userspace program on top of the Actual system
  library.
* Provides script execution, pipelines, redirection, functions, variables
  and process spawning.
* Uses the system library for process creation/wait, file descriptors or
  port handles, environment, and path/name-service operations.
* Scripts can build/launch/control programs and drivers, so the system
  library and kernel interfaces must be stable and scriptable rather than
  requiring bespoke per-binary stubs.

### Actual system library
* The ABI boundary between programs/drivers and the kernel services.
* Wraps the underlying kernel entry mechanism (syscall trap and/or IPC
  message primitives) behind a small, documented C interface.
* Provides:
  * startup/exit, argument and environment handling,
  * process/thread creation and waiting,
  * memory allocation/mapping and address-space operations,
  * port/message IPC client/server helpers,
  * VFS operations (open/read/write/stat/seek/close, directory access),
  * name-server/service lookup,
  * device/driver registration and I/O hooks,
  * error handling, string/formatting and basic utility routines.
* Programs and drivers built with `rc` scripts link against this library;
  drivers do not link directly against kernel internals.

## Driver model implication

Drivers built with `rc` scripts depend on the system library, which implies
a user-space (or at least isolated service) driver model:

* A driver is an executable/service using the system library to claim a
  device, expose a service port, and perform I/O through kernel-provided
  primitives (MMIO/port access, DMA, IRQ notification, block/network rings).
* Kernel-side drivers currently present (e1000, loopback, PCI enumeration)
  remain bootstrap/polled support, but the long-term path should allow them
  to be replaced or mirrored by rc-built driver services through the same
  system-library interface.
* Security/capability rules should govern which drivers can map device
  resources or receive interrupts.

## What the kernel foundation still needs

Before `rc` and the system library can run, the kernel needs:

1. **User mode and address spaces**: paging/MMU isolation, per-process page
   tables, user/kernel stack switching, safe copy-in/copy-out.
2. **Executable loading**: ELF loader for statically linked (and later
   dynamically linked) Actual binaries.
3. **A stable kernel entry ABI**: system-call trap and/or IPC fast path with
   capability-checked port handles.  Kernel services (rump-hosted VFS,
   block, network, 9p) should be reachable through this ABI.
4. **Process lifecycle**: fork/exec/spawn or the rc-oriented equivalent,
   wait/exit, signals or message-based cancellation, per-process handles.
5. **System library implementation**: freestanding startup, syscall/IPC
   wrappers, allocator, VFS/name-service client, driver support helpers.
6. **`rc` port**: port the chosen `rc` implementation to compile against
   the Actual system library (no host libc dependency), add build rules and
   license/notice entries for its upstream license.
7. **Build integration**: rc-script-driven build recipes for programs and
   drivers, producing Actual executables bundled into the boot image or a
   filesystem service.

## Relationship to the current tree

Currently all code runs in ring 0 in one address space (`kern/` threads and
in-kernel services).  The existing IPC ports/messages, preemptive scheduler,
kernel heap, console, networking and rumpuser backend are the foundation
these userspace pieces will sit on.  In particular:

* The echo service and future rump-hosted VFS/NFS/msdosfs/9p services are
  intended to become message services reachable by the system library.
* `rc` scripts will eventually be able to start/stop those services just
  like any other program.
* No user-mode code, ELF loader, system library, or rc port exists yet.
