/*
 * Actual Lotus OS port configuration for rc 1.7.4.
 *
 * This replaces the autoconf-generated config.h.  It describes the
 * architecture-independent systemlib interfaces (systemlib/include) that
 * are available to both the host backend and the Actual target.
 */

#define PACKAGE "rc"
#define VERSION "1.7.4"
#define RELDATE "2015-07-11"

#define DEFAULTPATH "/bin", "/usr/bin", "."

/* Standard headers and POSIX interfaces provided by systemlib. */
#define STDC_HEADERS 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_SYS_RESOURCE_H 1
#define HAVE_SYS_WAIT_H 1
#define HAVE_UNISTD_H 1
#define HAVE_LIMITS_H 1
#define HAVE_DIRENT_H 1

#define HAVE_SYSV_SIGCLD 0
#define HAVE_SIGACTION 1
#define HAVE_SIGSETJMP 1
#define HAVE_STRERROR 1
#define HAVE_LSTAT 1
#define HAVE_SETPGRP 1
#define SETPGRP_VOID 1
#define HAVE_GETGROUPS 1
#define HAVE_POSIX_GETGROUPS 1
#define HAVE_SETRLIMIT 1
#define HAVE_RLIM_T 1
#define GETGROUPS_T gid_t

/* Shell features enabled for the Actual userspace environment. */
#define HASH_BANG 1
#define HAVE_DEV_FD 1
#define RC_ECHO 1
#define RC_JOB 1

#ifndef TMPDIR
#define TMPDIR "/tmp"
#endif
