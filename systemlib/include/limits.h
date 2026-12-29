#ifndef _ACTUAL_LIMITS_H
#define _ACTUAL_LIMITS_H

/* Integer limits taken from compiler predefined macros where possible. */
#define CHAR_BIT     8
#define MB_LEN_MAX   1
#define SCHAR_MIN    (-__SCHAR_MAX__ - 1)
#define SCHAR_MAX    __SCHAR_MAX__
#define UCHAR_MAX    (__SCHAR_MAX__ * 2 + 1)

#ifdef __CHAR_UNSIGNED__
#define CHAR_MIN     0
#define CHAR_MAX     UCHAR_MAX
#else
#define CHAR_MIN     SCHAR_MIN
#define CHAR_MAX     SCHAR_MAX
#endif

#define SHRT_MIN     (-__SHRT_MAX__ - 1)
#define SHRT_MAX     __SHRT_MAX__
#define USHRT_MAX    (__SHRT_MAX__ * 2 + 1)
#define INT_MIN      (-__INT_MAX__ - 1)
#define INT_MAX      __INT_MAX__
#define UINT_MAX     (__INT_MAX__ * 2U + 1U)
#define LONG_MIN     (-__LONG_MAX__ - 1L)
#define LONG_MAX     __LONG_MAX__
#define ULONG_MAX    (__LONG_MAX__ * 2UL + 1UL)
#define LLONG_MIN    (-__LONG_LONG_MAX__ - 1LL)
#define LLONG_MAX    __LONG_LONG_MAX__
#define ULLONG_MAX   (__LONG_LONG_MAX__ * 2ULL + 1ULL)

/* POSIX/Unix path and descriptor limits used by Actual. */
#define PATH_MAX     1024
#define NAME_MAX     255
#define OPEN_MAX     64
#define NGROUPS_MAX  32
#define ARG_MAX      4096
#define PIPE_BUF     512
#define SSIZE_MAX    LONG_MAX

#endif
