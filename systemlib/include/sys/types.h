#ifndef _ACTUAL_SYS_TYPES_H
#define _ACTUAL_SYS_TYPES_H

#include <stddef.h>
#include <stdint.h>

/*
 * Fixed-width kernel/user ABI types.  off_t and time_t are 64-bit on
 * every architecture so files and timestamps have one representation.
 */
typedef long            ssize_t;
typedef int64_t         off_t;
typedef int64_t         time_t;
typedef long            clock_t;
typedef int32_t         pid_t;
typedef uint32_t        uid_t;
typedef uint32_t        gid_t;
typedef uint32_t        mode_t;
typedef uint32_t        id_t;
typedef uint64_t        dev_t;
typedef uint64_t        ino_t;
typedef uint64_t        nlink_t;
typedef int64_t         blksize_t;
typedef int64_t         blkcnt_t;
typedef uint32_t        useconds_t;
typedef int64_t         suseconds_t;
typedef int32_t         key_t;

#ifndef _ACTUAL_TIMESPEC_DEFINED
#define _ACTUAL_TIMESPEC_DEFINED
struct timespec {
	time_t tv_sec;
	long   tv_nsec;
};
#endif

#ifndef _ACTUAL_TIMEVAL_DEFINED
#define _ACTUAL_TIMEVAL_DEFINED
struct timeval {
	time_t tv_sec;
	long   tv_usec;
};
#endif

#endif
