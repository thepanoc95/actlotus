/*
 * Actual systemlib - x86_64 setjmp/longjmp register save/restore.
 *   regs[0..5] = rbx, rbp, r12, r13, r14, r15
 *   regs[6]    = rsp after the setjmp return
 *   regs[7]    = return address (rip)
 *
 * _setjmp and sigsetjmp are entry points directly in assembly so that the
 * saved context belongs to their caller, never to an intermediate libc
 * wrapper frame.
 */

	.text
	.globl _setjmp
	.globl __actual_arch_setjmp
	.type _setjmp, @function
	.type __actual_arch_setjmp, @function
_setjmp:
__actual_arch_setjmp:
	movq	%rbx, 0(%rdi)
	movq	%rbp, 8(%rdi)
	movq	%r12, 16(%rdi)
	movq	%r13, 24(%rdi)
	movq	%r14, 32(%rdi)
	movq	%r15, 40(%rdi)
	leaq	8(%rsp), %rax
	movq	%rax, 48(%rdi)
	movq	(%rsp), %rax
	movq	%rax, 56(%rdi)
	xorl	%eax, %eax
	ret
	.size __actual_arch_setjmp, .-__actual_arch_setjmp

	.globl sigsetjmp
	.type sigsetjmp, @function
sigsetjmp:
	movq	%rbx, 0(%rdi)
	movq	%rbp, 8(%rdi)
	movq	%r12, 16(%rdi)
	movq	%r13, 24(%rdi)
	movq	%r14, 32(%rdi)
	movq	%r15, 40(%rdi)
	leaq	8(%rsp), %rax
	movq	%rax, 48(%rdi)
	movq	(%rsp), %rax
	movq	%rax, 56(%rdi)
	/* __actual_sigjmp_save(env, savesigs); args already rdi, esi */
	subq	$8, %rsp
	call	__actual_sigjmp_save
	addq	$8, %rsp
	xorl	%eax, %eax
	ret
	.size sigsetjmp, .-sigsetjmp

	.globl __actual_arch_longjmp
	.type __actual_arch_longjmp, @function
__actual_arch_longjmp:
	movl	%esi, %eax
	testl	%eax, %eax
	jne	1f
	movl	$1, %eax
1:
	movq	0(%rdi), %rbx
	movq	8(%rdi), %rbp
	movq	16(%rdi), %r12
	movq	24(%rdi), %r13
	movq	32(%rdi), %r14
	movq	40(%rdi), %r15
	movq	48(%rdi), %rsp
	movq	56(%rdi), %rcx
	jmp	*%rcx
	.size __actual_arch_longjmp, .-__actual_arch_longjmp
