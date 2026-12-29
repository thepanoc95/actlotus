/*
 * Actual systemlib - host (Linux AArch64) support.
 *
 *   __actual_host_syscall6: raw syscall entry.  Linux returns the result
 *   or -errno in x0, which matches the backend contract directly.
 *
 *   __actual_arch_sigreturn_trampoline: restorer used with rt_sigaction.
 *   _start: freestanding process entry for hosted tests/programs.
 */

	.text
	.globl __actual_host_syscall6
	.type __actual_host_syscall6, %function
__actual_host_syscall6:
	mov	x8, x0
	mov	x0, x1
	mov	x1, x2
	mov	x2, x3
	mov	x3, x4
	mov	x4, x5
	mov	x5, x6
	svc	#0
	ret
	.size __actual_host_syscall6, .-__actual_host_syscall6

	.globl __actual_arch_sigreturn_trampoline
	.type __actual_arch_sigreturn_trampoline, %function
__actual_arch_sigreturn_trampoline:
	mov	x8, #139		/* __NR_rt_sigreturn */
	svc	#0
	.size __actual_arch_sigreturn_trampoline, .-__actual_arch_sigreturn_trampoline

	.globl _start
	.type _start, %function
_start:
	mov	x29, #0
	mov	x30, #0
	mov	x9, sp
	ldr	x0, [x9]		/* argc */
	add	x1, x9, #8		/* argv */
	add	x2, x1, x0, lsl #3	/* &argv[argc] */
	add	x2, x2, #8		/* envp */
	bl	actual_start_c
1:	b	1b
	.size _start, .-_start
