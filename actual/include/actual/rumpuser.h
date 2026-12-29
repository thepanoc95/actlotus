#ifndef ACTUAL_RUMPUSER_WRAPPER_H
#define ACTUAL_RUMPUSER_WRAPPER_H

/*
 * Wrapper for the vendored NetBSD rumpuser hypercall ABI header.
 * We build kernel-side rump components, so expose the full interface.
 */
#ifndef LIBRUMPUSER
#define LIBRUMPUSER 1
#endif
#ifndef _KERNEL
#define _KERNEL 1
#endif

#include <actual/types.h>

#ifndef __dead
#define __dead __attribute__((noreturn))
#endif
#ifndef __printflike
#define __printflike(fmtarg, firstvararg) \
	__attribute__((format(printf, fmtarg, firstvararg)))
#endif
#ifndef __unused
#define __unused __attribute__((unused))
#endif

typedef int pid_t;

#include <rump/rumpuser.h>

#endif
