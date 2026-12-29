/*
 * Actual systemlib - host (Linux x86_64) support.
 *
 *   __actual_host_syscall6: raw syscall entry.  Linux returns the result
 *   or -errno in rax, which matches the backend contract directly.
 *
 *   __actual_arch_sigreturn_trampoline: restorer used with rt_sigaction.
 *   _start: freestanding process entry for hosted tests/programs.
 */

	.text
	.globl __actual_host_syscall6
	.type __actual_host_syscall6, @function
__actual_host_syscall6:
	movq	%rdi, %rax
	movq	%rsi, %rdi
	movq	%rdx, %rsi
	movq	%rcx, %rdx
	movq	%r8, %r10
	movq	%r9, %r8
	movq	8(%rsp), %r9
	syscall
	ret
	.size __actual_host_syscall6, .-__actual_host_syscall6

	.globl __actual_arch_sigreturn_trampoline
	.type __actual_arch_sigreturn_trampoline, @function
__actual_arch_sigreturn_trampoline:
	movq	$15, %rax		/* __NR_rt_sigreturn */
	syscall
	.size __actual_arch_sigreturn_trampoline, .-__actual_arch_sigreturn_trampoline

	.globl _start
	.type _start, @function
_start:
	xorq	%rbp, %rbp
	movq	(%rsp), %rdi		/* argc */
	leaq	8(%rsp), %rsi		/* argv */
	leaq	16(%rsp,%rdi,8), %rdx	/* envp */
	andq	$-16, %rsp
	call	actual_start_c
1:	jmp	1b
	.size _start, .-_start
