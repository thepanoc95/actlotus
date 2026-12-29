#include <stdlib.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "internal.h"

int abs(int x) { return x < 0 ? -x : x; }
long labs(long x) { return x < 0 ? -x : x; }
long long llabs(long long x) { return x < 0 ? -x : x; }

/* ---- integer parsing ---- */

static int digit_value(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'z')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'Z')
		return c - 'A' + 10;
	return -1;
}

static unsigned long long parse_unsigned(const char *nptr, char **endptr,
    int base, int is_signed, int *negative, int *overflow)
{
	const char *s = nptr;
	unsigned long long cutoff, cutlim, acc = 0;
	int neg = 0, any = 0, d;

	*overflow = 0;
	*negative = 0;
	if (base != 0 && (base < 2 || base > 36)) {
		if (endptr != NULL)
			*endptr = (char *)nptr;
		errno = EINVAL;
		return 0;
	}
	while (isspace((unsigned char)*s))
		s++;
	if (*s == '+' || *s == '-') {
		neg = (*s == '-');
		s++;
	}
	if (base == 0) {
		if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
			base = 16;
			s += 2;
		} else if (s[0] == '0') {
			base = 8;
		} else {
			base = 10;
		}
	} else if (base == 16 && s[0] == '0' &&
	    (s[1] == 'x' || s[1] == 'X')) {
		s += 2;
	}
	if (is_signed) {
		unsigned long long lim = neg ?
		    (unsigned long long)LLONG_MAX + 1ULL :
		    (unsigned long long)LLONG_MAX;
		unsigned int rem = 0;

		cutoff = __actual_udivmod_small(lim, (unsigned)base, &rem);
		cutlim = rem;
	} else {
		unsigned int rem = 0;

		cutoff = __actual_udivmod_small(ULLONG_MAX, (unsigned)base, &rem);
		cutlim = rem;
	}
	for (;; s++) {
		d = digit_value((unsigned char)*s);
		if (d < 0 || d >= base)
			break;
		any = 1;
		if (acc > cutoff || (acc == cutoff && (unsigned)d > cutlim)) {
			*overflow = 1;
			acc = ULLONG_MAX;
			/* keep scanning to find the end of the number */
		} else if (!*overflow) {
			acc = acc * (unsigned)base + (unsigned)d;
		}
	}
	if (endptr != NULL)
		*endptr = (char *)(any ? s : nptr);
	*negative = neg;
	if (*overflow)
		errno = ERANGE;
	(void)cutoff;
	return acc;
}

long strtol(const char *s, char **endptr, int base)
{
	int neg, ov;
	unsigned long long acc = parse_unsigned(s, endptr, base, 1, &neg, &ov);

	if (ov)
		return neg ? LONG_MIN : LONG_MAX;
	if (neg) {
		if (acc >= (unsigned long long)LONG_MAX + 1ULL)
			return LONG_MIN;
		return -(long)acc;
	}
	if (acc > (unsigned long long)LONG_MAX) {
		errno = ERANGE;
		return LONG_MAX;
	}
	return (long)acc;
}

long long strtoll(const char *s, char **endptr, int base)
{
	int neg, ov;
	unsigned long long acc = parse_unsigned(s, endptr, base, 1, &neg, &ov);

	if (ov)
		return neg ? LLONG_MIN : LLONG_MAX;
	if (neg) {
		if (acc >= (unsigned long long)LLONG_MAX + 1ULL)
			return LLONG_MIN;
		return (long long)(0ULL - acc);
	}
	if (acc > (unsigned long long)LLONG_MAX) {
		errno = ERANGE;
		return LLONG_MAX;
	}
	return (long long)acc;
}

unsigned long strtoul(const char *s, char **endptr, int base)
{
	int neg, ov;
	unsigned long long acc = parse_unsigned(s, endptr, base, 0, &neg, &ov);

	if (ov)
		return ULONG_MAX;
	(void)neg;
	if (acc > (unsigned long long)ULONG_MAX) {
		errno = ERANGE;
		return ULONG_MAX;
	}
	return (unsigned long)acc;
}

unsigned long long strtoull(const char *s, char **endptr, int base)
{
	int neg, ov;
	unsigned long long acc = parse_unsigned(s, endptr, base, 0, &neg, &ov);

	if (ov)
		return ULLONG_MAX;
	if (neg)
		acc = 0ULL - acc;
	return acc;
}

int atoi(const char *s) { return (int)strtol(s, NULL, 10); }
long atol(const char *s) { return strtol(s, NULL, 10); }
long long atoll(const char *s) { return strtoll(s, NULL, 10); }

/* ---- qsort (heapsort) and bsearch ---- */

static void swap_bytes(unsigned char *a, unsigned char *b, size_t size)
{
	while (size-- > 0) {
		unsigned char t = *a;
		*a++ = *b;
		*b++ = t;
	}
}

static void sift_down(unsigned char *base, size_t start, size_t end,
    size_t size, int (*compar)(const void *, const void *))
{
	size_t root = start;

	while (root * 2 + 1 <= end) {
		size_t child = root * 2 + 1;
		size_t swap = root;

		if (compar(base + swap * size, base + child * size) < 0)
			swap = child;
		if (child + 1 <= end &&
		    compar(base + swap * size, base + (child + 1) * size) < 0)
			swap = child + 1;
		if (swap == root)
			return;
		swap_bytes(base + root * size, base + swap * size, size);
		root = swap;
	}
}

void qsort(void *base, size_t nmemb, size_t size,
    int (*compar)(const void *, const void *))
{
	unsigned char *b = base;
	size_t start, end;

	if (nmemb < 2 || size == 0)
		return;
	end = nmemb - 1;
	start = nmemb / 2;
	while (start > 0) {
		start--;
		sift_down(b, start, end, size, compar);
	}
	while (end > 0) {
		swap_bytes(b, b + end * size, size);
		end--;
		sift_down(b, 0, end, size, compar);
	}
}

void *bsearch(const void *key, const void *base, size_t nmemb, size_t size,
    int (*compar)(const void *, const void *))
{
	const unsigned char *b = base;
	size_t lo = 0, hi = nmemb;

	while (lo < hi) {
		size_t mid = lo + (hi - lo) / 2;
		int c = compar(key, b + mid * size);

		if (c == 0)
			return (void *)(b + mid * size);
		if (c < 0)
			hi = mid;
		else
			lo = mid + 1;
	}
	return NULL;
}

/* ---- pseudo random numbers ---- */

static unsigned long rand_state = 1;

void srand(unsigned int seed)
{
	rand_state = seed;
}

int rand(void)
{
	rand_state = rand_state * 1103515245UL + 12345UL;
	return (int)((rand_state >> 16) & 0x7fff);
}

void srandom(unsigned int seed)
{
	srand(seed);
}

long random(void)
{
	return rand();
}

int system(const char *command)
{
	pid_t pid;
	int status;

	if (command == NULL)
		return 1;
	pid = fork();
	if (pid < 0)
		return -1;
	if (pid == 0) {
		execl("/bin/sh", "sh", "-c", command, (char *)NULL);
		_exit(127);
	}
	while (waitpid(pid, &status, 0) < 0) {
		if (errno != EINTR)
			return -1;
	}
	return status;
}
