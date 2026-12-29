#ifndef _ACTUAL_USER_ABI_H
#define _ACTUAL_USER_ABI_H

/*
 * Actual kernel/systemlib user-kernel call ABI (version 1).
 *
 * Architecture entry convention (i386):
 *   eax = call number, ebx..ebp = a0..a5, int $0x80
 *   returns non-negative result or negative errno in eax.
 *
 * All arguments are unsigned long words unless noted.  On 32-bit targets
 * 64-bit integers (off_t, time_t, blkcnt_t, ...) are passed either through
 * a pointer to the value (structs) or as two consecutive words: low 32 bits
 * first, high 32 bits second.  Pointer arguments are cast to unsigned long.
 *
 * This contract is intentionally separate from kernel-internal headers so
 * that rc-built programs and drivers can use it without kernel source.
 */
#define ACTUAL_ABI_VERSION 1u

/* Process lifecycle and credentials. */
#define ACTUAL_ABI_EXIT            0x0001u /* a0=status */
#define ACTUAL_ABI_FORK            0x0002u
#define ACTUAL_ABI_EXECVE          0x0003u /* a0=path, a1=argv, a2=envp */
#define ACTUAL_ABI_WAITPID         0x0004u /* a0=pid, a1=status*, a2=options */
#define ACTUAL_ABI_GETPID          0x0005u
#define ACTUAL_ABI_GETPPID         0x0006u
#define ACTUAL_ABI_GETUID          0x0007u
#define ACTUAL_ABI_GETEUID         0x0008u
#define ACTUAL_ABI_GETGID          0x0009u
#define ACTUAL_ABI_GETEGID         0x000au
#define ACTUAL_ABI_GETGROUPS       0x000bu /* a0=size, a1=list */
#define ACTUAL_ABI_SETPGID         0x000cu /* a0=pid, a1=pgid */
#define ACTUAL_ABI_GETPGRP         0x000du
#define ACTUAL_ABI_KILL            0x000eu /* a0=pid, a1=signal */
#define ACTUAL_ABI_UMASK           0x000fu /* a0=mask */

/* File descriptors. */
#define ACTUAL_ABI_OPEN            0x0010u /* a0=path, a1=flags, a2=mode */
#define ACTUAL_ABI_CLOSE           0x0011u /* a0=fd */
#define ACTUAL_ABI_READ            0x0012u /* a0=fd, a1=buf, a2=count */
#define ACTUAL_ABI_WRITE           0x0013u /* a0=fd, a1=buf, a2=count */
#define ACTUAL_ABI_LSEEK           0x0014u /* a0=fd, a1=off_lo, a2=off_hi,
                                               a3=whence */
#define ACTUAL_ABI_DUP             0x0015u /* a0=oldfd */
#define ACTUAL_ABI_DUP2            0x0016u /* a0=oldfd, a1=newfd */
#define ACTUAL_ABI_FCNTL           0x0017u /* a0=fd, a1=cmd, a2=arg */
#define ACTUAL_ABI_IOCTL           0x0018u /* a0=fd, a1=request, a2=arg */
#define ACTUAL_ABI_PIPE            0x0019u /* a0=int fds[2] */
#define ACTUAL_ABI_ISATTY          0x001au /* a0=fd */

/* VFS namespace. */
#define ACTUAL_ABI_STAT            0x0020u /* a0=path, a1=struct stat* */
#define ACTUAL_ABI_LSTAT           0x0021u
#define ACTUAL_ABI_FSTAT           0x0022u /* a0=fd, a1=struct stat* */
#define ACTUAL_ABI_UNLINK          0x0023u /* a0=path */
#define ACTUAL_ABI_MKDIR           0x0024u /* a0=path, a1=mode */
#define ACTUAL_ABI_RMDIR           0x0025u /* a0=path */
#define ACTUAL_ABI_RENAME          0x0026u /* a0=oldpath, a1=newpath */
#define ACTUAL_ABI_CHMOD           0x0027u /* a0=path, a1=mode */
#define ACTUAL_ABI_ACCESS          0x0028u /* a0=path, a1=mode */
#define ACTUAL_ABI_CHDIR           0x0029u /* a0=path */
#define ACTUAL_ABI_GETCWD          0x002au /* a0=buf, a1=size */
#define ACTUAL_ABI_DIR_READ        0x002bu /* a0=fd, a1=actual_dirent* */

/* Time and resource limits. */
#define ACTUAL_ABI_CLOCK_GETTIME   0x0030u /* a0=clockid, a1=timespec* */
#define ACTUAL_ABI_NANOSLEEP       0x0031u /* a0=req*, a1=rem* */
#define ACTUAL_ABI_TIMES           0x0032u /* a0=struct tms* */
#define ACTUAL_ABI_GETTIMEOFDAY    0x0033u /* a0=timeval*, a1=tz* */
#define ACTUAL_ABI_GETRLIMIT       0x0034u /* a0=resource, a1=rlimit* */
#define ACTUAL_ABI_SETRLIMIT       0x0035u /* a0=resource, a1=rlimit* */

/* Signals. */
#define ACTUAL_ABI_SIGACTION       0x0040u /* a0=sig, a1=act*, a2=old* */
#define ACTUAL_ABI_SIGPROCMASK     0x0041u /* a0=how, a1=set*, a2=old* */

/* Memory and randomness. */
#define ACTUAL_ABI_MMAP            0x0050u /* a0=length, a1=prot,
                                               a2=flags, a3=addr_out* */
#define ACTUAL_ABI_MUNMAP          0x0051u /* a0=addr, a1=length */
#define ACTUAL_ABI_GETRANDOM       0x0052u /* a0=buf, a1=len, a2=flags */

/* Actual message-passing IPC. */
#define ACTUAL_ABI_PORT_CREATE     0x0060u /* a0=name, a1=flags */
#define ACTUAL_ABI_PORT_LOOKUP     0x0061u /* a0=name */
#define ACTUAL_ABI_PORT_CLOSE      0x0062u /* a0=port */
#define ACTUAL_ABI_PORT_SEND       0x0063u /* a0=port, a1=msg*, a2=timeout */
#define ACTUAL_ABI_PORT_RECV       0x0064u /* a0=port, a1=msg*, a2=timeout */
#define ACTUAL_ABI_PORT_CALL       0x0065u /* a0=port, a1=req*, a2=reply*,
                                               a3=timeout */
#define ACTUAL_ABI_PORT_REPLY      0x0066u /* a0=req*, a1=reply* */

/* Escape hatch for driver/resource operations (see actual/driver.h). */
#define ACTUAL_ABI_KERNEL_CALL     0x0070u /* a0=op, a1=args[6]* */

#endif
