/*
 * void arch_context_switch(void **old_sp, void *new_sp)
 *
 * Saves the callee-saved register set on the current kernel stack, stores
 * the resulting stack pointer, loads the new stack pointer and returns
 * into the new context.  New contexts return to kthread_trampoline.
 */
.section .text
.global arch_context_switch
.type arch_context_switch, @function
arch_context_switch:
	movl 4(%esp), %eax
	movl 8(%esp), %edx
	pushl %ebp
	pushl %ebx
	pushl %esi
	pushl %edi
	movl %esp, (%eax)
	movl %edx, %esp
	popl %edi
	popl %esi
	popl %ebx
	popl %ebp
	ret
.size arch_context_switch, . - arch_context_switch

/*
 * First entry point for a newly created kernel thread.  kthread_create()
 * places this address as the return target of the fresh context; the C
 * trampoline enables interrupts and calls the thread body.
 */
.section .text
.global kthread_trampoline
.type kthread_trampoline, @function
kthread_trampoline:
	call kthread_trampoline_c
1:	call arch_halt
	jmp 1b
.size kthread_trampoline, . - kthread_trampoline
