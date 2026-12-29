# NetBSD rump kernel integration

Actual does not reimplement NFS, msdosfs, or protocol stacks that already
exist in NetBSD.  Instead, NetBSD kernel components are compiled as a
library ("rump kernel") and run inside Actual kernel threads.  The rump
kernel makes all host requests through the **rumpuser** hypercall ABI
(version 17).  Actual provides that ABI in `kern/rump/rumpuser.c`; the ABI
header is vendored at
`third_party/netbsd/rump/include/rump/rumpuser.h` (NetBSD revision
`1.116 2020/03/22`, BSD-2-Clause, Antti Kantee).

The wrapper `include/actual/rumpuser.h` defines the kernel-side feature
macros (`_KERNEL`, `LIBRUMPUSER`) and freestanding type/attribute
shims before including the upstream header unchanged.

## What is implemented

| Area | rumpuser entry points | Actual implementation |
|------|-----------------------|-----------------------|
| Init | `rumpuser_init` | Verifies ABI version 17, stores `struct rumpuser_hyperup` in exported `rumpuser__hyp` |
| Params | `rumpuser_getparam` | `RUMP_VERBOSE=1`, `_RUMPUSER_NCPU=1`, `_RUMPUSER_HOSTNAME=actual`, `RUMP_MEMLIMIT` (half heap, capped 16 MiB) |
| Memory | `malloc`, `free`, `anonmmap`, `unmap` | Aligned allocation from Actual's heap with metadata header; anon mappings are zeroed and 4 KiB aligned |
| Time | `clock_gettime`, `clock_sleep` | TSC-based millisecond clock; `ABSMONO` absolute and `RELWALL` relative sleep through `kthread_sleep_ms`; configurable wall epoch (`rump_host_set_wallclock`) |
| Console | `putchar`, `dprintf` | Actual console (`console_putc`, `console_vprintf`) |
| Diagnostics | `seterrno`, `exit`, `kill` | Per-thread errno stored in `struct kthread`; `exit` panics/halts kernel; `kill` returns ENOSYS |
| Random | `getrandom` | IRQ-safe xorshift PRNG seeded from clock/ticks/address at `rump_host_init`; not cryptographic |
| Threads | `thread_create`, `thread_exit`, `thread_join` | 1:1 mapping to preemptive Actual `kthread_spawn/join`; joinable handles freed on join; exited non-joinable kernel threads are reaped by the timer tick |
| LWP binding | `curlwpop`, `curlwp` | Per-kthread opaque `struct lwp *` slot (`kthread_set/get_rump_lwp`) |
| Mutexes | `mutex_*` | Sleep mutex with wait queue; `RUMPUSER_MTX_SPIN` disables interrupts while held and restores saved flags on exit; ownership tracked by tid + lwp |
| RW locks | `rw_*` | Reader count / writer ownership with waiting-writer preference, tryenter, tryupgrade, downgrade, held query |
| Condvars | `cv_*` | Atomic release-mutex + enqueue + block under IRQ-save; timedwait uses tick deadlines and returns ETIMEDOUT; signal/broadcast |
| Dynloader | `dl_bootstrap` | No-op (static component linking) |
| Host files/BIO | `open`, `close`, `bio`, `getfileinfo`, `iovread`, `iovwrite`, `syncfd` | A kernel-created ramdisk (8 MiB) backs BIO opens (`mode & RUMPUSER_OPEN_BIO`), `bio` read/write, `getfileinfo` (reports the ramdisk size and `RUMPUSER_FT_BLK`), iov read/write and `syncfd` (no-op). Other opens still return ENOSYS. |
| Daemonize | `daemonize_begin/done` | Return ENOSYS |

Synchronization design notes:

* Actual is single-CPU.  Lock state transitions, waiter enqueue, and the
  scheduler's blocked-state transition all happen with interrupts disabled on
  that CPU, so no wakeup can be lost between checking a condition and
  sleeping.
* Waiters are stack-allocated nodes in intrusive wait queues.  A waiter that
  times out removes itself after resuming; a waker removes the node before
  marking the thread runnable.
* `rumpuser_cv_wait`/`timedwait` release the mutex inside the same IRQ-safe
  region that enqueues the waiter and blocks, then restore interrupts before
  reacquiring the mutex.  This matches `rumpuser(3)` ordering requirements.
* The timer IRQ remains enabled outside spin-mutex critical sections, so
  CPU-bound rump work is preempted by the scheduler.

The in-kernel self-test (`rump_host_selftest`, called by `make test`) checks
ABI handshake/version rejection, lwp binding, aligned malloc/free, zeroed
anonmmap, getparam, clock progression and relative sleep, randomness,
spin-mutex interrupt restoration, two-thread mutex contention (4000 locked
increments), cv wait/signal (including with a spin mutex) and timedwait
timeout, non-joinable thread reaping across more than `KTHREAD_MAX`
creations, and rwlock upgrade/downgrade.  It does not yet exercise a real
NetBSD rump component.

## Building and linking NetBSD rump components

The ABI backend is ready, but NetBSD rump kernel libraries are **not yet
compiled into `build/actual.elf`** in this tree.  `scripts/import_netbsd_rump.sh`
fetches the relevant NetBSD `src` subtrees as reference material into
`third_party/netbsd/rump/src/` (not committed into this small tree by
default).

The intended build route for an OS-less target is:

1. **Fetch NetBSD src** (see script) containing at least:
   * `sys/rump/librump/rumpkern` and `sys/rump/librump/rumpvfs`
   * `sys/rump/fs/lib/libmsdos`, `sys/fs/msdosfs` (msdosfs)
   * `sys/rump/fs/lib/libnfs` + `sys/fs/nfs` + `sys/nfs` (NFS client)
   * `sys/rump/net/lib/libnet`, `libnetinet`, `libnetinet6` (for NFS)
   * shared NetBSD kernel headers under `sys/sys`, `sys/kern`, `sys/lib/libkern`
2. **Cross-build the rump kernel library** for i386-none-elf/freestanding
   with the NetBSD build system (`build.sh -m i386` + `sys/rump` module
   builds, or `buildrump.sh` as a reference build driver).  NetBSD rump is
   normally built with the NetBSD toolchain and its generated headers
   (`opt_*.h`, `rump_config.h`, etc.); this cross-build port is the main
   remaining integration task.  The target compiler flags should match the
   Actual Makefile (`-ffreestanding -fno-pic -fno-stack-protector
   -mno-mmx -mno-sse -mno-80387 -m32`).
3. **Link the archives** with Actual using the Makefile hook:

       make RUMP_LIBS="build/rump/librumpvfs.a build/rump/librumpfs_msdos.a ..."

   Actual already defines `rumpuser_init`, all rumpuser hypercalls, and
   `rumpuser__hyp`.  Do not link NetBSD's `libc`, host `rumpuser` port, or
   rump's `libbmk`; Actual's backend replaces them.
4. **Call `rump__init(RUMPUSER_VERSION)` / `rump_init()`** from a service
   thread after `rumpuser_init()` has handed over the hypercall table, then
   mount components.  Rump kernel threads created by `rumpuser_thread_create`
   become ordinary preemptive Actual kernel threads.
5. **Attach block/network backends**:
   * For `rumpfs_msdos`, implement `rumpuser_open` (`RUMPUSER_OPEN_BIO`),
     `rumpuser_bio`, `close`, `iov*`, `syncfd` over an Actual block service
     (ramdisk first; later virtio-blk/AHCI).
   * For `rumpfs_nfs`, rumpnet sockets go through rump's in-kernel network
     stack.  A virtual interface (rumpnet virtif) must bridge to Actual's
     `netif` or e1000 driver; alternatively the rumpnet stack can own e1000
     once PCI/IRQ access is exported.
6. **Expose VFS over IPC**: wrap rumpvfs operations in an Actual service
   port so future user-space clients reach NFS/msdosfs via messages.  The
   Actual system library (used by the planned `rc` shell, programs and
   rc-built drivers; see `docs/USERSPACE.md`) will be the client-side
   wrapper for those requests once user mode exists.

Limitations until those steps land: no filesystem can mount yet because the
block/file hooks and linked rump archives are absent; the host backend is
single-CPU, lacks preemption-safe IRQ-context spinning tests, and `getrandom`
is not cryptographically strong.

## 9p2000

NetBSD does not ship an in-kernel/rumpfs 9p2000 filesystem.  `mount_9p` in
NetBSD is a userspace puffs client.  See `docs/9P.md` for the recommended
strategy and why `third_party/netbsd/9p` is reference/reusable wire-format
code rather than a rumpfs module.

## Current status (Dec 2026)

The rump kernel archives (`librump.a`, `librumpvfs.a`, `librumpfs_msdos.a`,
`librumpdev.a`, `librumpdev_disk.a`) have been cross-built from
`$D/rsrc` (NetBSD `src` checkout under `/data/data/com.termux/files/usr/tmp/opencode`)
and link into the kernel with:

    make RUMP_LIBS="--whole-archive <archives> --no-whole-archive"

The kernel then calls `rump_init()` from `rump_host_init()`, and the
in-kernel rumpuser self-tests (spin mutex, mutex contention, cv wait/signal,
cv timedwait timeout, thread churn, rwlock upgrade/downgrade) pass in QEMU.
`rump_init()` itself is still sensitive to scheduler interleavings
(the rump kernel's own mutex/cv ordering is approximated; `rump_init` may
hang occasionally under load).

Not yet working:
* No filesystem is mounted on the ramdisk yet; populating the ramdisk
  with `/@INIT` (rc), `/@KERNEL` (kernel ELF) and `/@DEV` (devfs) still
  requires a filesystem on the ramdisk and file-creation support in the
  rump VFS.
* The rump PCI/USB/HID/wscons device components (`sys/rump/dev/lib/*`)
  are not yet linked or hooked to Actual's PCI/IRQ layer.
* No msdosfs mount through the rump VFS yet.
