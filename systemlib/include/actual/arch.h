#ifndef _ACTUAL_SYSLIB_ARCH_H
#define _ACTUAL_SYSLIB_ARCH_H

/*
 * Architecture-port contract for the parts of systemlib that cannot be
 * written in portable C:
 *
 *   - raw kernel call entry (Actual backend)
 *   - setjmp/longjmp register save/restore
 *
 * Each arch/<arch>/ directory provides those symbols.  None of the
 * portable core, backend code or public API depends on a particular
 * architecture, word size, or endianness.
 */

#include <setjmp.h>

/* Invoked by the Actual kernel backend; implemented in arch/<arch>/. */
long actual_arch_kernel_call6(long nr, long a0, long a1, long a2,
    long a3, long a4, long a5);

/* Provided by arch/<arch>/setjmp.*; wrapped by src/setjmp.c. */
int __actual_arch_setjmp(__actual_jmp_buf *env);
void __actual_arch_longjmp(__actual_jmp_buf *env, int val)
    __attribute__((noreturn));

#endif
