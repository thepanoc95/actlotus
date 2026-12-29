#include <setjmp.h>
#include <signal.h>
#include <actual/arch.h>

/*
 * _setjmp() and sigsetjmp() are architecture entry points in
 * arch/<arch>/setjmp.S so the saved context is the caller's own context.
 * This file supplies the longjmp wrappers and the signal-mask save helper
 * called by the sigsetjmp entry stub.
 */

void __actual_sigjmp_save(__actual_jmp_buf *env, int savesigs)
{
	env->__mask_saved = 0;
	if (savesigs) {
		sigset_t old;

		if (sigprocmask(SIG_BLOCK, NULL, &old) == 0) {
			env->__mask = old;
			env->__mask_saved = 1;
		}
	}
}

void _longjmp(jmp_buf env, int val)
{
	__actual_arch_longjmp(env, val);
}

void longjmp(jmp_buf env, int val)
{
	__actual_arch_longjmp(env, val);
}

void siglongjmp(sigjmp_buf env, int val)
{
	if (env->__mask_saved)
		sigprocmask(SIG_SETMASK, &env->__mask, NULL);
	__actual_arch_longjmp(env, val);
}
