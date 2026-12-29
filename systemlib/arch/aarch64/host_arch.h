#ifndef _ACTUAL_HOST_ARCH_AARCH64_H
#define _ACTUAL_HOST_ARCH_AARCH64_H

/*
 * AArch64 Linux raw syscall numbers and kernel structure layouts used by
 * the hosted systemlib backend.  All architecture assumptions live here,
 * not in backend/host/backend.c.
 */

#include <sys/stat.h>

#define HOST_ARCH_NAME "aarch64"

#define HOST_SYS_read            63
#define HOST_SYS_write           64
#define HOST_SYS_openat          56
#define HOST_SYS_close           57
#define HOST_SYS_lseek           62
#define HOST_SYS_dup             23
#define HOST_SYS_dup3            24
#define HOST_SYS_pipe2           59
#define HOST_SYS_fcntl           25
#define HOST_SYS_ioctl           29
#define HOST_SYS_fstat           80
#define HOST_SYS_newfstatat      79
#define HOST_SYS_unlinkat        35
#define HOST_SYS_mkdirat         34
#define HOST_SYS_renameat        38
#define HOST_SYS_fchmodat        53
#define HOST_SYS_faccessat       48
#define HOST_SYS_chdir           49
#define HOST_SYS_getcwd          17
#define HOST_SYS_getdents64      61
#define HOST_SYS_getpid          172
#define HOST_SYS_getppid         173
#define HOST_SYS_getuid          174
#define HOST_SYS_geteuid         175
#define HOST_SYS_getgid          176
#define HOST_SYS_getegid         177
#define HOST_SYS_getgroups       158
#define HOST_SYS_setpgid         154
#define HOST_SYS_getpgid         155
#define HOST_SYS_kill            129
#define HOST_SYS_umask           166
#define HOST_SYS_clone           220
#define HOST_SYS_execve          221
#define HOST_SYS_wait4           260
#define HOST_SYS_clock_gettime   113
#define HOST_SYS_nanosleep       101
#define HOST_SYS_gettimeofday    169
#define HOST_SYS_times           153
#define HOST_SYS_prlimit64       261
#define HOST_SYS_getrandom       278
#define HOST_SYS_rt_sigaction    134
#define HOST_SYS_rt_sigprocmask  135
#define HOST_SYS_mmap            222
#define HOST_SYS_munmap          215
#define HOST_SYS_exit_group      94

#define HOST_SYSCALL_AT_FDCWD    (-100)
#define HOST_SYSCALL_AT_SYMLINK_NOFOLLOW 0x100
#define HOST_SYSCALL_AT_REMOVEDIR        0x200

#define HOST_SYSCALL_SIGCHLD     17

/* Linux aarch64 kernel struct stat (asm-generic/stat.h with 64-bit long). */
struct host_kstat {
	unsigned long st_dev;
	unsigned long st_ino;
	unsigned int st_mode;
	unsigned int st_nlink;
	unsigned int st_uid;
	unsigned int st_gid;
	unsigned long st_rdev;
	unsigned long __pad1;
	long st_size;
	int st_blksize;
	int __pad2;
	long st_blocks;
	long k_atime;
	unsigned long k_atime_nsec;
	long k_mtime;
	unsigned long k_mtime_nsec;
	long k_ctime;
	unsigned long k_ctime_nsec;
	unsigned int __unused4;
	unsigned int __unused5;
};

static inline void __actual_host_stat_convert(const struct host_kstat *ks,
    struct stat *st)
{
	st->st_dev = (dev_t)ks->st_dev;
	st->st_ino = (ino_t)ks->st_ino;
	st->st_mode = (mode_t)ks->st_mode;
	st->st_nlink = (nlink_t)ks->st_nlink;
	st->st_uid = (uid_t)ks->st_uid;
	st->st_gid = (gid_t)ks->st_gid;
	st->st_rdev = (dev_t)ks->st_rdev;
	st->st_size = (off_t)ks->st_size;
	st->st_blksize = (blksize_t)ks->st_blksize;
	st->st_blocks = (blkcnt_t)ks->st_blocks;
	st->st_atim.tv_sec = (time_t)ks->k_atime;
	st->st_atim.tv_nsec = (long)ks->k_atime_nsec;
	st->st_mtim.tv_sec = (time_t)ks->k_mtime;
	st->st_mtim.tv_nsec = (long)ks->k_mtime_nsec;
	st->st_ctim.tv_sec = (time_t)ks->k_ctime;
	st->st_ctim.tv_nsec = (long)ks->k_ctime_nsec;
}

static inline long __actual_host_fork(void)
{
	/* clone(SIGCHLD, NULL, NULL, NULL, 0) */
	return __actual_host_syscall6(HOST_SYS_clone, HOST_SYSCALL_SIGCHLD,
	    0, 0, 0, 0, 0);
}

#endif
