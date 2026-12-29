#ifndef ACTUAL_RUMP_H
#define ACTUAL_RUMP_H

#include <actual/types.h>

/*
 * Rump kernel host integration.
 *
 * Actual hosts unmodified NetBSD rump kernel components (rumpvfs, rumpfs_nfs,
 * rumpfs_msdos, rumpnet, ...) by implementing NetBSD's rumpuser hypercall ABI
 * on top of Actual kernel threads, memory, time and IPC.  See docs/RUMP.md.
 */
void rump_host_init(void);
int rump_host_selftest(void);

#endif
