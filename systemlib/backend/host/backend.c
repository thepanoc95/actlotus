/*
 * Actual systemlib - hosted Linux backend (aarch64 / x86_64).
 *
 * All operations are implemented with raw Linux system calls so that the
 * library has no dependency on the host C library.  Architecture-specific
 * syscall numbers and structure layouts come from arch/<arch>/host_arch.h.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <actual/sys.h>

extern long __actual_host_syscall6(long nr, long a0, long a1, long a2,
    long a3, long a4, long a5);
extern void __actual_arch_sigreturn_trampoline(void);

#if defined(__aarch64__)
#include "../../arch/aarch64/host_arch.h"
#elif defined(__x86_64__)
#include "../../arch/x86_64/host_arch.h"
#else
#error "host backend: unsupported architecture"
#endif

#define HOST_SA_RESTORER 0x04000000UL

struct host_ksigaction {
	void *handler;
	unsigned long flags;
	void *restorer;
	unsigned long mask;
};

static long host_exit(long status)
{
	__actual_host_syscall6(HOST_SYS_exit_group, status, 0, 0, 0, 0, 0);
	for (;;)
		;
}

static void host_exit_noreturn(int status) __attribute__((noreturn));
static void host_exit_noreturn(int status)
{
	(void)host_exit((long)(unsigned int)status);
	for (;;)
		;
}

static long host_fork(void)
{
	return __actual_host_fork();
}

static long host_execve(const char *path, char *const argv[],
    char *const envp[])
{
	return __actual_host_syscall6(HOST_SYS_execve, (long)(uintptr_t)path,
	    (long)(uintptr_t)argv, (long)(uintptr_t)envp, 0, 0, 0);
}

static long host_waitpid(long pid, int *status, int options)
{
	return __actual_host_syscall6(HOST_SYS_wait4, pid,
	    (long)(uintptr_t)status, options, 0, 0, 0);
}

#define SIMPLE0(name, nr) \
	static long host_##name(void) \
	{ \
		return __actual_host_syscall6(nr, 0, 0, 0, 0, 0, 0); \
	}

SIMPLE0(getpid, HOST_SYS_getpid)
SIMPLE0(getppid, HOST_SYS_getppid)
SIMPLE0(getuid, HOST_SYS_getuid)
SIMPLE0(geteuid, HOST_SYS_geteuid)
SIMPLE0(getgid, HOST_SYS_getgid)
SIMPLE0(getegid, HOST_SYS_getegid)

static long host_getgroups(int size, gid_t *list)
{
	return __actual_host_syscall6(HOST_SYS_getgroups, size,
	    (long)(uintptr_t)list, 0, 0, 0, 0);
}

static long host_setpgid(long pid, long pgid)
{
	return __actual_host_syscall6(HOST_SYS_setpgid, pid, pgid, 0, 0, 0, 0);
}

static long host_getpgrp(void)
{
	return __actual_host_syscall6(HOST_SYS_getpgid, 0, 0, 0, 0, 0, 0);
}

static long host_kill(long pid, int sig)
{
	return __actual_host_syscall6(HOST_SYS_kill, pid, sig, 0, 0, 0, 0);
}

static long host_umask(mode_t mask)
{
	return __actual_host_syscall6(HOST_SYS_umask, (long)mask, 0, 0, 0, 0, 0);
}

/* ---- file descriptors ---- */

/* Directory-entry read cache, keyed by file descriptor. */
#define DIR_CACHE_SLOTS 8
#define DIR_CACHE_BYTES 1024

struct host_dir_cache {
	int fd;
	int active;
	size_t len;
	size_t pos;
	long end_off;
	unsigned char buf[DIR_CACHE_BYTES];
};

static struct host_dir_cache dir_caches[DIR_CACHE_SLOTS];

static struct host_dir_cache *dir_cache_find(int fd)
{
	int i;

	for (i = 0; i < DIR_CACHE_SLOTS; i++) {
		if (dir_caches[i].active && dir_caches[i].fd == fd)
			return &dir_caches[i];
	}
	return NULL;
}

static void dir_cache_drop(int fd)
{
	int i;

	for (i = 0; i < DIR_CACHE_SLOTS; i++) {
		if (dir_caches[i].active && dir_caches[i].fd == fd)
			dir_caches[i].active = 0;
	}
}

static struct host_dir_cache *dir_cache_alloc(int fd)
{
	int i;

	for (i = 0; i < DIR_CACHE_SLOTS; i++) {
		if (!dir_caches[i].active) {
			dir_caches[i].active = 1;
			dir_caches[i].fd = fd;
			dir_caches[i].len = 0;
			dir_caches[i].pos = 0;
			dir_caches[i].end_off = -1;
			return &dir_caches[i];
		}
	}
	return NULL;
}

static long host_open(const char *path, int flags, mode_t mode)
{
	long rv = __actual_host_syscall6(HOST_SYS_openat,
	    HOST_SYSCALL_AT_FDCWD, (long)(uintptr_t)path, flags, mode, 0, 0);

	if (rv >= 0)
		dir_cache_drop((int)rv);
	return rv;
}

static long host_close(int fd)
{
	dir_cache_drop(fd);
	return __actual_host_syscall6(HOST_SYS_close, fd, 0, 0, 0, 0, 0);
}

static long host_read(int fd, void *buf, size_t count)
{
	return __actual_host_syscall6(HOST_SYS_read, fd, (long)(uintptr_t)buf,
	    (long)count, 0, 0, 0);
}

static long host_write(int fd, const void *buf, size_t count)
{
	return __actual_host_syscall6(HOST_SYS_write, fd, (long)(uintptr_t)buf,
	    (long)count, 0, 0, 0);
}

static long host_lseek(int fd, off_t offset, int whence)
{
	return __actual_host_syscall6(HOST_SYS_lseek, fd, (long)offset,
	    whence, 0, 0, 0);
}

static long host_dup(int oldfd)
{
	long rv = __actual_host_syscall6(HOST_SYS_dup, oldfd, 0, 0, 0, 0, 0);

	if (rv >= 0)
		dir_cache_drop((int)rv);
	return rv;
}

static long host_dup2(int oldfd, int newfd)
{
	long rv;

	if (oldfd == newfd) {
		rv = __actual_host_syscall6(HOST_SYS_fcntl, oldfd, F_GETFD,
		    0, 0, 0, 0);
		if (rv < 0)
			return rv;
		return newfd;
	}
	dir_cache_drop(newfd);
	rv = __actual_host_syscall6(HOST_SYS_dup3, oldfd, newfd, 0, 0, 0, 0);
	if (rv >= 0)
		dir_cache_drop(newfd);
	return rv;
}

static long host_fcntl(int fd, int cmd, long arg)
{
	return __actual_host_syscall6(HOST_SYS_fcntl, fd, cmd, arg, 0, 0, 0);
}

static long host_ioctl(int fd, unsigned long request, void *arg)
{
	return __actual_host_syscall6(HOST_SYS_ioctl, fd, (long)request,
	    (long)(uintptr_t)arg, 0, 0, 0);
}

static long host_pipe(int fds[2])
{
	return __actual_host_syscall6(HOST_SYS_pipe2, (long)(uintptr_t)fds,
	    0, 0, 0, 0, 0);
}

static long host_isatty(int fd)
{
	unsigned char scratch[64];
	long rv;

	rv = __actual_host_syscall6(HOST_SYS_ioctl, fd, 0x5401L,
	    (long)(uintptr_t)scratch, 0, 0, 0);
	if (rv < 0)
		return rv;
	return 1;
}

/* ---- VFS namespace ---- */

static long host_stat_common(int dirfd, const char *path, int flags,
    struct host_kstat *ks)
{
	return __actual_host_syscall6(HOST_SYS_newfstatat, dirfd,
	    (long)(uintptr_t)path, (long)(uintptr_t)ks, flags, 0, 0);
}

static long host_stat(const char *path, struct stat *st)
{
	struct host_kstat ks;
	long rv = host_stat_common(HOST_SYSCALL_AT_FDCWD, path, 0, &ks);

	if (rv < 0)
		return rv;
	__actual_host_stat_convert(&ks, st);
	return 0;
}

static long host_lstat(const char *path, struct stat *st)
{
	struct host_kstat ks;
	long rv = host_stat_common(HOST_SYSCALL_AT_FDCWD, path,
	    HOST_SYSCALL_AT_SYMLINK_NOFOLLOW, &ks);

	if (rv < 0)
		return rv;
	__actual_host_stat_convert(&ks, st);
	return 0;
}

static long host_fstat(int fd, struct stat *st)
{
	struct host_kstat ks;
	long rv = __actual_host_syscall6(HOST_SYS_fstat, fd,
	    (long)(uintptr_t)&ks, 0, 0, 0, 0);

	if (rv < 0)
		return rv;
	__actual_host_stat_convert(&ks, st);
	return 0;
}

static long host_unlink(const char *path)
{
	return __actual_host_syscall6(HOST_SYS_unlinkat,
	    HOST_SYSCALL_AT_FDCWD, (long)(uintptr_t)path, 0, 0, 0, 0);
}

static long host_mkdir(const char *path, mode_t mode)
{
	return __actual_host_syscall6(HOST_SYS_mkdirat,
	    HOST_SYSCALL_AT_FDCWD, (long)(uintptr_t)path, mode, 0, 0, 0);
}

static long host_rmdir(const char *path)
{
	return __actual_host_syscall6(HOST_SYS_unlinkat,
	    HOST_SYSCALL_AT_FDCWD, (long)(uintptr_t)path,
	    HOST_SYSCALL_AT_REMOVEDIR, 0, 0, 0);
}

static long host_rename(const char *oldpath, const char *newpath)
{
	return __actual_host_syscall6(HOST_SYS_renameat,
	    HOST_SYSCALL_AT_FDCWD, (long)(uintptr_t)oldpath,
	    HOST_SYSCALL_AT_FDCWD, (long)(uintptr_t)newpath, 0, 0);
}

static long host_chmod(const char *path, mode_t mode)
{
	return __actual_host_syscall6(HOST_SYS_fchmodat,
	    HOST_SYSCALL_AT_FDCWD, (long)(uintptr_t)path, mode, 0, 0, 0);
}

static long host_access(const char *path, int mode)
{
	return __actual_host_syscall6(HOST_SYS_faccessat,
	    HOST_SYSCALL_AT_FDCWD, (long)(uintptr_t)path, mode, 0, 0, 0);
}

static long host_chdir(const char *path)
{
	return __actual_host_syscall6(HOST_SYS_chdir, (long)(uintptr_t)path,
	    0, 0, 0, 0, 0);
}

static long host_getcwd(char *buf, size_t size)
{
	return __actual_host_syscall6(HOST_SYS_getcwd, (long)(uintptr_t)buf,
	    (long)size, 0, 0, 0, 0);
}

static long host_dir_read(int fd, struct actual_dirent *ent)
{
	struct host_dir_cache *c;
	long rv, cur;
	uint64_t ino;
	uint16_t reclen;
	unsigned char type;
	unsigned char *p;
	const char *name;

	c = dir_cache_find(fd);
	if (c != NULL && c->pos < c->len) {
		/*
		 * rewinddir() (or an lseek) moves the kernel's directory
		 * offset without notifying the backend; detect that here.
		 */
		cur = __actual_host_syscall6(HOST_SYS_lseek, fd, 0, SEEK_CUR,
		    0, 0, 0);
		if (cur >= 0 && cur != c->end_off) {
			c->len = 0;
			c->pos = 0;
		}
	}
	if (c == NULL || c->pos >= c->len) {
		if (c == NULL)
			c = dir_cache_alloc(fd);
		if (c == NULL)
			return -ENOMEM;
		rv = __actual_host_syscall6(HOST_SYS_getdents64, fd,
		    (long)(uintptr_t)c->buf, DIR_CACHE_BYTES, 0, 0, 0);
		if (rv <= 0) {
			c->active = 0;
			return rv;
		}
		c->len = (size_t)rv;
		c->pos = 0;
		cur = __actual_host_syscall6(HOST_SYS_lseek, fd, 0, SEEK_CUR,
		    0, 0, 0);
		c->end_off = cur;
	}
	p = c->buf + c->pos;
	if (c->len - c->pos < 20) {
		c->len = c->pos = 0;
		return -EIO;
	}
	memcpy(&ino, p, 8);
	memcpy(&reclen, p + 16, 2);
	if (reclen < 20 || c->pos + reclen > c->len) {
		c->len = c->pos = 0;
		return -EIO;
	}
	type = p[18];
	name = (const char *)(p + 19);
	ent->ino = (uint64_t)ino;
	ent->type = (uint32_t)type;
	strlcpy(ent->name, name, sizeof(ent->name));
	c->pos += reclen;
	return 1;
}

/* ---- time and limits ---- */

static long host_clock_gettime(int clockid, struct timespec *ts)
{
	return __actual_host_syscall6(HOST_SYS_clock_gettime, clockid,
	    (long)(uintptr_t)ts, 0, 0, 0, 0);
}

static long host_nanosleep(const struct timespec *req, struct timespec *rem)
{
	return __actual_host_syscall6(HOST_SYS_nanosleep,
	    (long)(uintptr_t)req, (long)(uintptr_t)rem, 0, 0, 0, 0);
}

static long host_gettimeofday(struct timeval *tv, void *tz)
{
	return __actual_host_syscall6(HOST_SYS_gettimeofday,
	    (long)(uintptr_t)tv, (long)(uintptr_t)tz, 0, 0, 0, 0);
}

static long host_times(struct tms *buf)
{
	return __actual_host_syscall6(HOST_SYS_times, (long)(uintptr_t)buf,
	    0, 0, 0, 0, 0);
}

static long host_getrlimit(int resource, struct rlimit *rlim)
{
	return __actual_host_syscall6(HOST_SYS_prlimit64, 0, resource, 0,
	    (long)(uintptr_t)rlim, 0, 0);
}

static long host_setrlimit(int resource, const struct rlimit *rlim)
{
	return __actual_host_syscall6(HOST_SYS_prlimit64, 0, resource,
	    (long)(uintptr_t)rlim, 0, 0, 0);
}

/* ---- signals ---- */

static long host_sigaction(int sig, const struct sigaction *act,
    struct sigaction *old)
{
	struct host_ksigaction kact, kold;
	long rv;

	memset(&kact, 0, sizeof(kact));
	memset(&kold, 0, sizeof(kold));
	if (act != NULL) {
		if ((act->sa_flags & SA_SIGINFO) != 0) {
			void (*sh)(int, void *, void *) = act->sa_sigaction;

			if (sh == NULL)
				sh = (void (*)(int, void *, void *))(uintptr_t)act->sa_handler;
			kact.handler = (void *)sh;
		} else {
			kact.handler = (void *)act->sa_handler;
		}
		kact.flags = (unsigned long)(unsigned int)act->sa_flags |
		    HOST_SA_RESTORER;
		kact.restorer = (void *)__actual_arch_sigreturn_trampoline;
		kact.mask = (unsigned long)act->sa_mask;
	}
	rv = __actual_host_syscall6(HOST_SYS_rt_sigaction, sig,
	    act != NULL ? (long)(uintptr_t)&kact : 0,
	    old != NULL ? (long)(uintptr_t)&kold : 0, sizeof(sigset_t),
	    0, 0);
	if (rv < 0)
		return rv;
	if (old != NULL) {
		memset(old, 0, sizeof(*old));
		old->sa_handler = (void (*)(int))kold.handler;
		old->sa_flags = (int)(kold.flags & ~HOST_SA_RESTORER);
		old->sa_mask = (sigset_t)kold.mask;
		old->sa_sigaction = (void (*)(int, void *, void *))kold.handler;
	}
	return 0;
}

static long host_sigprocmask(int how, const sigset_t *set, sigset_t *oldset)
{
	unsigned long inmask = (set != NULL) ? (unsigned long)*set : 0;
	unsigned long outmask = 0;
	long rv;

	rv = __actual_host_syscall6(HOST_SYS_rt_sigprocmask, how,
	    set != NULL ? (long)(uintptr_t)&inmask : 0,
	    oldset != NULL ? (long)(uintptr_t)&outmask : 0,
	    sizeof(sigset_t), 0, 0);
	if (rv < 0)
		return rv;
	if (oldset != NULL)
		*oldset = (sigset_t)outmask;
	return 0;
}

/* ---- memory and randomness ---- */

static long host_mem_map(size_t length, int prot, int flags,
    uintptr_t *addr)
{
	long rv;

	rv = __actual_host_syscall6(HOST_SYS_mmap, 0, (long)length, prot,
	    flags, -1, 0);
	if (rv < 0 && rv > -4096)
		return rv;
	if (rv < 0)
		return -ENOMEM;
	*addr = (uintptr_t)rv;
	return 0;
}

static long host_mem_unmap(uintptr_t addr, size_t length)
{
	return __actual_host_syscall6(HOST_SYS_munmap, (long)addr,
	    (long)length, 0, 0, 0, 0);
}

static long host_getrandom(void *buf, size_t len, unsigned int flags)
{
	return __actual_host_syscall6(HOST_SYS_getrandom,
	    (long)(uintptr_t)buf, (long)len, flags, 0, 0, 0);
}

static const struct actual_sys_ops host_ops = {
	.version = ACTUAL_SYS_OPS_VERSION,
	.name = "host-linux-" HOST_ARCH_NAME,

	.exit = host_exit_noreturn,
	.fork = host_fork,
	.execve = host_execve,
	.waitpid = host_waitpid,
	.getpid = host_getpid,
	.getppid = host_getppid,
	.getuid = host_getuid,
	.geteuid = host_geteuid,
	.getgid = host_getgid,
	.getegid = host_getegid,
	.getgroups = host_getgroups,
	.setpgid = host_setpgid,
	.getpgrp = host_getpgrp,
	.kill = host_kill,
	.umask = host_umask,

	.open = host_open,
	.close = host_close,
	.read = host_read,
	.write = host_write,
	.lseek = host_lseek,
	.dup = host_dup,
	.dup2 = host_dup2,
	.fcntl = host_fcntl,
	.ioctl = host_ioctl,
	.pipe = host_pipe,
	.isatty = host_isatty,

	.stat = host_stat,
	.lstat = host_lstat,
	.fstat = host_fstat,
	.unlink = host_unlink,
	.mkdir = host_mkdir,
	.rmdir = host_rmdir,
	.rename = host_rename,
	.chmod = host_chmod,
	.access = host_access,
	.chdir = host_chdir,
	.getcwd = host_getcwd,
	.dir_read = host_dir_read,

	.clock_gettime = host_clock_gettime,
	.nanosleep = host_nanosleep,
	.times = host_times,
	.gettimeofday = host_gettimeofday,
	.getrlimit = host_getrlimit,
	.setrlimit = host_setrlimit,

	.sigaction = host_sigaction,
	.sigprocmask = host_sigprocmask,

	.mem_map = host_mem_map,
	.mem_unmap = host_mem_unmap,
	.getrandom = host_getrandom,

	/* kernel_call and Actual IPC ports are filled by a test mock or the
	 * Actual kernel backend; absent operations report -ENOSYS. */
};

const struct actual_sys_ops *actual_sys_default_ops(void)
{
	return &host_ops;
}
