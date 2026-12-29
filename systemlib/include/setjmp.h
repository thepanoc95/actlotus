#ifndef _ACTUAL_SETJMP_H
#define _ACTUAL_SETJMP_H

#include <sys/types.h>
#include <signal.h>

/*
 * Architecture-neutral storage.  The layout and size are identical on all
 * targets; the per-architecture backend in arch/<arch>/ saves the machine
 * registers within __regs.  Keeping the public type target-independent lets
 * the same header describe both hosted and freestanding builds.
 */
typedef struct __actual_jmp_buf {
	unsigned long __regs[32];
	int __mask_saved;
	sigset_t __mask;
} __actual_jmp_buf;

typedef __actual_jmp_buf jmp_buf[1];
typedef __actual_jmp_buf sigjmp_buf[1];

int _setjmp(jmp_buf env);
void _longjmp(jmp_buf env, int val) __attribute__((noreturn));
void longjmp(jmp_buf env, int val) __attribute__((noreturn));
#define setjmp(env) _setjmp(env)
int sigsetjmp(sigjmp_buf env, int savesigs);
void siglongjmp(sigjmp_buf env, int val) __attribute__((noreturn));

#endif
