#include "internal.h"

/*
 * Divide a 64-bit value by a small positive divisor (<= 65535) without
 * relying on a compiler runtime helper.  This keeps the target library
 * free of libgcc/compiler-rt dependencies on 32-bit architectures.
 */
unsigned long long __actual_udivmod_small(unsigned long long value,
    unsigned int divisor, unsigned int *rem_out)
{
	unsigned long long quotient = 0;
	unsigned int rem = 0;
	int i;

	for (i = 63; i >= 0; i--) {
		rem = (rem << 1) | (unsigned int)((value >> i) & 1ULL);
		if (rem >= divisor) {
			rem -= divisor;
			quotient |= 1ULL << i;
		}
	}
	if (rem_out != NULL)
		*rem_out = rem;
	return quotient;
}

/*
 * 64-bit division/modulo helpers emitted by 32-bit compilers (for example
 * rc's rlimit printing on i386).  These avoid depending on libgcc or
 * compiler-rt when systemlib is used freestanding.
 */
unsigned long long __udivmoddi4(unsigned long long num,
    unsigned long long den, unsigned long long *rem)
{
	unsigned long long quot = 0, qbit = 1;

	if (den == 0) {
		if (rem != NULL)
			*rem = 0;
		return 0;
	}
	if (den > num) {
		if (rem != NULL)
			*rem = num;
		return 0;
	}
	while ((long long)den >= 0 && den < num) {
		den <<= 1;
		qbit <<= 1;
	}
	while (qbit != 0) {
		if (num >= den) {
			num -= den;
			quot |= qbit;
		}
		den >>= 1;
		qbit >>= 1;
	}
	if (rem != NULL)
		*rem = num;
	return quot;
}

unsigned long long __udivdi3(unsigned long long num,
    unsigned long long den)
{
	return __udivmoddi4(num, den, NULL);
}

unsigned long long __umoddi3(unsigned long long num,
    unsigned long long den)
{
	unsigned long long rem;

	__udivmoddi4(num, den, &rem);
	return rem;
}

long long __divdi3(long long num, long long den)
{
	int neg = 0;
	unsigned long long un, ud, q;

	if (num < 0) {
		un = (unsigned long long)(-(num + 1)) + 1ULL;
		neg = !neg;
	} else {
		un = (unsigned long long)num;
	}
	if (den < 0) {
		ud = (unsigned long long)(-(den + 1)) + 1ULL;
		neg = !neg;
	} else {
		ud = (unsigned long long)den;
	}
	q = __udivmoddi4(un, ud, NULL);
	return neg ? -(long long)q : (long long)q;
}

long long __moddi3(long long num, long long den)
{
	int neg = 0;
	unsigned long long un, ud, r;

	if (num < 0) {
		un = (unsigned long long)(-(num + 1)) + 1ULL;
		neg = 1;
	} else {
		un = (unsigned long long)num;
	}
	ud = den < 0 ? (unsigned long long)(-(den + 1)) + 1ULL :
	    (unsigned long long)den;
	__udivmoddi4(un, ud, &r);
	return neg ? -(long long)r : (long long)r;
}
