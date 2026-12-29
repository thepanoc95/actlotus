#ifndef _ACTUAL_HOST_ARCH_X86_64_H
#define _ACTUAL_HOST_ARCH_X86_64_H

/*
 * x86_64 Linux raw syscall numbers and kernel structure layouts used by
 * the hosted systemlib backend.  All architecture assumptions live here,
 * not in backend/host/backend.c.
 */

#include <sys/stat.h>

#define HOST_ARCH_NAME "x86_64"

#define HOST_SYS_read            0
#define HOST_SYS_write           1
#define HOST_SYS_openat          257
#define HOST_SYS_close           3
#define HOST_SYS_lseek           8
#define HOST_SYS_dup             32
#define HOST_SYS_dup3            292
#define HOST_SYS_pipe2           293
#define HOST_SYS_fcntl           72
#define HOST_SYS_ioctl           16
#define HOST_SYS_fstat           5
#define HOST_SYS_newfstatat      262
#define HOST_SYS_unlinkat        263
#define HOST_SYS_mkdirat         258
#define HOST_SYS_renameat        264
#define HOST_SYS_fchmodat        268
#define HOST_SYS_faccessat       269
#define HOST_SYS_chdir           80
#define HOST_SYS_getcwd          79
#define HOST_SYS_getdents64      217
#define HOST_SYS_getpid          39
#define HOST_SYS_getppid         110
#define HOST_SYS_getuid          102
#define HOST_SYS_geteuid         107
#define HOST_SYS_getgid          104
#define HOST_SYS_getegid         108
#define HOST_SYS_getgroups       115
#define HOST_SYS_setpgid         109
#define HOST_SYS_getpgid         121
#define HOST_SYS_kill            62
#define HOST_SYS_umask           95
#define HOST_SYS_fork            57
#define HOST_SYS_execve          59
#define HOST_SYS_wait4           61
#define HOST_SYS_clock_gettime   228
#define HOST_SYS_nanosleep       35
#define HOST_SYS_gettimeofday    96
#define HOST_SYS_times           100
#define HOST_SYS_prlimit64       302
#define HOST_SYS_getrandom       318
#define HOST_SYS_rt_sigaction    13
#define HOST_SYS_rt_sigprocmask  14
#define HOST_SYS_mmap            9
#define HOST_SYS_munmap          11
#define HOST_SYS_exit_group      231

#define HOST_SYSCALL_AT_FDCWD    (-100)
#define HOST_SYSCALL_AT_SYMLINK_NOFOLLOW 0x100
#define HOST_SYSCALL_AT_REMOVEDIR        0x200

/* Linux x86_64 kernel struct stat. */
struct host_kstat {
	unsigned long st_dev;
	unsigned long st_ino;
	unsigned long st_nlink;
	unsigned int st_mode;
	unsigned int st_uid;
	unsigned int st_gid;
	unsigned int __pad0;
	unsigned long st_rdev;
	long st_size;
	long st_blksize;
	long st_blocks;
	unsigned long k_atime;
	unsigned long k_atime_nsec;
	unsigned long k_mtime;
	unsigned long k_mtime_nsec;
	unsigned long k_ctime;
	unsigned long k_ctime_nsec;
	long __unused[3];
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
	return __actual_host_syscall6(HOST_SYS_fork, 0, 0, 0, 0, 0, 0);
}

#endif
