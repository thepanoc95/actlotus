/*
 * Actual systemlib - i386 kernel-call entry and freestanding startup.
 *
 * Kernel-call ABI (contract with the Actual kernel, see actual/abi.h):
 *   eax = call number
 *   ebx = a0, ecx = a1, edx = a2, esi = a3, edi = a4, ebp = a5
 *   int $0x80
 *   eax = non-negative result or negative errno
 * All other registers are preserved by this wrapper.
 */

	.text
	.globl actual_arch_kernel_call6
	.type actual_arch_kernel_call6, @function
actual_arch_kernel_call6:
	pushl	%ebp
	pushl	%ebx
	pushl	%esi
	pushl	%edi
	/* stack: edi esi ebx ebp ret nr a0 a1 a2 a3 a4 a5 */
	movl	20(%esp), %eax
	movl	24(%esp), %ebx
	movl	28(%esp), %ecx
	movl	32(%esp), %edx
	movl	36(%esp), %esi
	movl	40(%esp), %edi
	movl	44(%esp), %ebp
	int	$0x80
	popl	%edi
	popl	%esi
	popl	%ebx
	popl	%ebp
	ret
	.size actual_arch_kernel_call6, .-actual_arch_kernel_call6

	.globl _start
	.type _start, @function
_start:
	movl	(%esp), %eax		/* argc */
	leal	4(%esp), %ecx		/* argv */
	leal	4(%ecx,%eax,4), %edx	/* envp */
	andl	$-16, %esp
	subl	$12, %esp		/* keep call alignment */
	pushl	%edx
	pushl	%ecx
	pushl	%eax
	call	actual_start_c
1:	jmp	1b
	.size _start, .-_start
