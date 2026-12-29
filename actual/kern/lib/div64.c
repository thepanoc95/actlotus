/*
 * Minimal 64-bit division helpers for freestanding i386 builds.
 * Clang emits calls to these routines for 64-bit / and % on 32-bit targets.
 */
#include <actual/types.h>

u64 __udivmoddi4(u64 num, u64 den, u64 *rem)
{
	u64 quot = 0, qbit = 1;
	if (den == 0) {
		/* Match the usual "divide by zero" trap semantics loosely. */
		if (rem)
			*rem = 0;
		return 0;
	}
	if (den > num) {
		if (rem)
			*rem = num;
		return 0;
	}
	while ((s64)den >= 0 && den < num) {
		den <<= 1;
		qbit <<= 1;
	}
	while (qbit) {
		if (num >= den) {
			num -= den;
			quot |= qbit;
		}
		den >>= 1;
		qbit >>= 1;
	}
	if (rem)
		*rem = num;
	return quot;
}

u64 __udivdi3(u64 num, u64 den)
{
	return __udivmoddi4(num, den, NULL);
}

u64 __umoddi3(u64 num, u64 den)
{
	u64 rem;
	__udivmoddi4(num, den, &rem);
	return rem;
}

s64 __divdi3(s64 num, s64 den)
{
	int neg = 0;
	u64 un, ud, q;
	if (num < 0) {
		un = (u64)(-(num + 1)) + 1;
		neg = !neg;
	} else {
		un = (u64)num;
	}
	if (den < 0) {
		ud = (u64)(-(den + 1)) + 1;
		neg = !neg;
	} else {
		ud = (u64)den;
	}
	q = __udivmoddi4(un, ud, NULL);
	return neg ? -(s64)q : (s64)q;
}

s64 __moddi3(s64 num, s64 den)
{
	int neg = 0;
	u64 un, ud, r;
	if (num < 0) {
		un = (u64)(-(num + 1)) + 1;
		neg = 1;
	} else {
		un = (u64)num;
	}
	ud = den < 0 ? (u64)(-(den + 1)) + 1 : (u64)den;
	__udivmoddi4(un, ud, &r);
	return neg ? -(s64)r : (s64)r;
}
