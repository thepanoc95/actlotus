#ifndef _ACTUAL_SYSTEMLIB_INTERNAL_H
#define _ACTUAL_SYSTEMLIB_INTERNAL_H

#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <errno.h>
#include <sys/types.h>
#include <actual/system.h>

/* Active backend selected by src/backend.c. */
const struct actual_sys_ops *__actual_ops(void);

/* Convert a backend status (>=0 result, <0 -errno) to POSIX -1/errno. */
static inline long __actual_posix_ret(long rv)
{
	if (rv < 0) {
		errno = (int)(-rv);
		return -1;
	}
	return rv;
}

static inline int __actual_posix_int(long rv)
{
	if (rv < 0) {
		errno = (int)(-rv);
		return -1;
	}
	return (int)rv;
}

static inline long __actual_call_missing(void)
{
	errno = ENOSYS;
	return -1;
}

/* runtime.c */
void __actual_args(int *argc, char ***argv);
void __actual_stdio_init(void);
int __actual_stdio_flush_all(void);

/* stdlib.c / malloc.c / arith.c */
size_t __actual_align_up(size_t value, size_t align);
unsigned long long __actual_udivmod_small(unsigned long long value,
    unsigned int divisor, unsigned int *rem_out);

/* string.c */
char *__actual_strerror_r(int errnum, char *buf, size_t len);

#endif
