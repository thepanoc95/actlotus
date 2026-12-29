/*
 * Actual systemlib - i386 setjmp/longjmp register save/restore.
 *
 * The public __actual_jmp_buf layout (see include/setjmp.h) starts with
 * 32 unsigned longs.  On i386 only the first six slots are used here:
 *   regs[0] = ebx
 *   regs[1] = esi
 *   regs[2] = edi
 *   regs[3] = ebp
 *   regs[4] = esp after the setjmp return
 *   regs[5] = return address (eip)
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
	movl	4(%esp), %eax		/* env */
	movl	%ebx, 0(%eax)
	movl	%esi, 4(%eax)
	movl	%edi, 8(%eax)
	movl	%ebp, 12(%eax)
	leal	4(%esp), %edx		/* caller stack after ret */
	movl	%edx, 16(%eax)
	movl	(%esp), %ecx		/* return address */
	movl	%ecx, 20(%eax)
	xorl	%eax, %eax
	ret
	.size __actual_arch_setjmp, .-__actual_arch_setjmp

	.globl sigsetjmp
	.type sigsetjmp, @function
sigsetjmp:
	movl	4(%esp), %eax		/* env */
	movl	8(%esp), %ecx		/* savesigs */
	movl	%ebx, 0(%eax)
	movl	%esi, 4(%eax)
	movl	%edi, 8(%eax)
	movl	%ebp, 12(%eax)
	leal	4(%esp), %edx
	movl	%edx, 16(%eax)
	movl	(%esp), %edx
	movl	%edx, 20(%eax)
	/* call __actual_sigjmp_save(env, savesigs) */
	pushl	%ecx
	pushl	%eax
	subl	$12, %esp
	call	__actual_sigjmp_save
	addl	$20, %esp
	xorl	%eax, %eax
	ret
	.size sigsetjmp, .-sigsetjmp

	.globl __actual_arch_longjmp
	.type __actual_arch_longjmp, @function
__actual_arch_longjmp:
	movl	4(%esp), %eax		/* env */
	movl	8(%esp), %edx		/* value */
	testl	%edx, %edx
	jne	1f
	movl	$1, %edx
1:
	movl	0(%eax), %ebx
	movl	4(%eax), %esi
	movl	8(%eax), %edi
	movl	12(%eax), %ebp
	movl	16(%eax), %esp
	movl	20(%eax), %ecx
	movl	%edx, %eax
	jmp	*%ecx
	.size __actual_arch_longjmp, .-__actual_arch_longjmp
