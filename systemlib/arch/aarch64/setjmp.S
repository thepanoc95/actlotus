/*
 * Actual systemlib - AArch64 setjmp/longjmp register save/restore.
 *
 * Saves the AAPCS64 callee-saved general registers x19-x30, the stack
 * pointer, and the low 64 bits of the callee-saved SIMD registers
 * d8-d15 (as q8-q15).
 *
 *   regs[0..12]  = x19..x29, x30, sp
 *   regs[16..31] = q8..q15 (16 bytes each = two unsigned longs)
 *
 * _setjmp and sigsetjmp are entry points directly in assembly so that the
 * saved context belongs to their caller, never to an intermediate libc
 * wrapper frame.
 */

	.text
	.globl _setjmp
	.globl __actual_arch_setjmp
	.type _setjmp, %function
	.type __actual_arch_setjmp, %function
_setjmp:
__actual_arch_setjmp:
	stp	x19, x20, [x0, #0]
	stp	x21, x22, [x0, #16]
	stp	x23, x24, [x0, #32]
	stp	x25, x26, [x0, #48]
	stp	x27, x28, [x0, #64]
	stp	x29, x30, [x0, #80]
	mov	x9, sp
	str	x9, [x0, #96]
	stp	q8, q9, [x0, #128]
	stp	q10, q11, [x0, #160]
	stp	q12, q13, [x0, #192]
	stp	q14, q15, [x0, #224]
	mov	w0, #0
	ret
	.size __actual_arch_setjmp, .-__actual_arch_setjmp

	.globl sigsetjmp
	.type sigsetjmp, %function
sigsetjmp:
	stp	x19, x20, [x0, #0]
	stp	x21, x22, [x0, #16]
	stp	x23, x24, [x0, #32]
	stp	x25, x26, [x0, #48]
	stp	x27, x28, [x0, #64]
	stp	x29, x30, [x0, #80]
	mov	x9, sp
	str	x9, [x0, #96]
	stp	q8, q9, [x0, #128]
	stp	q10, q11, [x0, #160]
	stp	q12, q13, [x0, #192]
	stp	q14, q15, [x0, #224]
	/* Save x0/x1 across the helper call; sp must stay 16-byte aligned. */
	stp	x0, x1, [sp, #-16]!
	bl	__actual_sigjmp_save
	ldp	x0, x1, [sp], #16
	ldr	x30, [x0, #88]		/* restore caller lr from saved x30 */
	mov	w0, #0
	ret
	.size sigsetjmp, .-sigsetjmp

	.globl __actual_arch_longjmp
	.type __actual_arch_longjmp, %function
__actual_arch_longjmp:
	mov	x9, x0
	cmp	w1, #0
	csinc	w0, w1, wzr, ne
	ldp	x19, x20, [x9, #0]
	ldp	x21, x22, [x9, #16]
	ldp	x23, x24, [x9, #32]
	ldp	x25, x26, [x9, #48]
	ldp	x27, x28, [x9, #64]
	ldp	x29, x30, [x9, #80]
	ldp	q8, q9, [x9, #128]
	ldp	q10, q11, [x9, #160]
	ldp	q12, q13, [x9, #192]
	ldp	q14, q15, [x9, #224]
	ldr	x10, [x9, #96]
	mov	sp, x10
	br	x30
	.size __actual_arch_longjmp, .-__actual_arch_longjmp
