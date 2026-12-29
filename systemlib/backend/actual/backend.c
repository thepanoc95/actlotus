/*
 * Actual systemlib - Actual kernel backend (i386 user ABI).
 *
 * This backend is the user-side half of the Actual kernel call contract
 * described in <actual/abi.h>.  It maps the portable actual_sys_ops table
 * onto the architecture entry stub actual_arch_kernel_call6(), which on
 * i386 issues int $0x80.  No POSIX policy lives here; the portable core
 * above implements APIs, errno conversion, buffering and allocation.
 */

#include <stddef.h>
#include <stdint.h>
#include <errno.h>
#include <actual/sys.h>
#include <actual/arch.h>
#include <actual/abi.h>

static long abi6(unsigned int nr, unsigned long a0, unsigned long a1,
    unsigned long a2, unsigned long a3, unsigned long a4,
    unsigned long a5)
{
	return actual_arch_kernel_call6((long)nr, (long)a0, (long)a1,
	    (long)a2, (long)a3, (long)a4, (long)a5);
}

static void actual_backend_exit(int status) __attribute__((noreturn));
static void actual_backend_exit(int status)
{
	(void)abi6(ACTUAL_ABI_EXIT, (unsigned long)(unsigned int)status,
	    0, 0, 0, 0, 0);
	for (;;)
		;
}

static long actual_backend_fork(void)
{
	return abi6(ACTUAL_ABI_FORK, 0, 0, 0, 0, 0, 0);
}

static long actual_backend_execve(const char *path, char *const argv[],
    char *const envp[])
{
	return abi6(ACTUAL_ABI_EXECVE, (unsigned long)(uintptr_t)path,
	    (unsigned long)(uintptr_t)argv, (unsigned long)(uintptr_t)envp,
	    0, 0, 0);
}

static long actual_backend_waitpid(long pid, int *status, int options)
{
	return abi6(ACTUAL_ABI_WAITPID, (unsigned long)pid,
	    (unsigned long)(uintptr_t)status, (unsigned long)options,
	    0, 0, 0);
}

#define ABI0(name, nr) \
	static long actual_backend_##name(void) \
	{ \
		return abi6(nr, 0, 0, 0, 0, 0, 0); \
	}

ABI0(getpid, ACTUAL_ABI_GETPID)
ABI0(getppid, ACTUAL_ABI_GETPPID)
ABI0(getuid, ACTUAL_ABI_GETUID)
ABI0(geteuid, ACTUAL_ABI_GETEUID)
ABI0(getgid, ACTUAL_ABI_GETGID)
ABI0(getegid, ACTUAL_ABI_GETEGID)
ABI0(getpgrp, ACTUAL_ABI_GETPGRP)

static long actual_backend_getgroups(int size, gid_t *list)
{
	return abi6(ACTUAL_ABI_GETGROUPS, (unsigned long)size,
	    (unsigned long)(uintptr_t)list, 0, 0, 0, 0);
}

static long actual_backend_setpgid(long pid, long pgid)
{
	return abi6(ACTUAL_ABI_SETPGID, (unsigned long)pid,
	    (unsigned long)pgid, 0, 0, 0, 0);
}

static long actual_backend_kill(long pid, int sig)
{
	return abi6(ACTUAL_ABI_KILL, (unsigned long)pid,
	    (unsigned long)(unsigned int)sig, 0, 0, 0, 0);
}

static long actual_backend_umask(mode_t mask)
{
	return abi6(ACTUAL_ABI_UMASK, (unsigned long)mask, 0, 0, 0, 0, 0);
}

static long actual_backend_open(const char *path, int flags, mode_t mode)
{
	return abi6(ACTUAL_ABI_OPEN, (unsigned long)(uintptr_t)path,
	    (unsigned long)(unsigned int)flags, (unsigned long)mode,
	    0, 0, 0);
}

static long actual_backend_close(int fd)
{
	return abi6(ACTUAL_ABI_CLOSE, (unsigned long)fd, 0, 0, 0, 0, 0);
}

static long actual_backend_read(int fd, void *buf, size_t count)
{
	return abi6(ACTUAL_ABI_READ, (unsigned long)fd,
	    (unsigned long)(uintptr_t)buf, (unsigned long)count,
	    0, 0, 0);
}

static long actual_backend_write(int fd, const void *buf, size_t count)
{
	return abi6(ACTUAL_ABI_WRITE, (unsigned long)fd,
	    (unsigned long)(uintptr_t)buf, (unsigned long)count,
	    0, 0, 0);
}

static long actual_backend_lseek(int fd, off_t offset, int whence)
{
	uint64_t off = (uint64_t)offset;

	return abi6(ACTUAL_ABI_LSEEK, (unsigned long)fd,
	    (unsigned long)(off & 0xffffffffu),
	    (unsigned long)(off >> 32), (unsigned long)(unsigned int)whence,
	    0, 0);
}

static long actual_backend_dup(int oldfd)
{
	return abi6(ACTUAL_ABI_DUP, (unsigned long)oldfd, 0, 0, 0, 0, 0);
}

static long actual_backend_dup2(int oldfd, int newfd)
{
	return abi6(ACTUAL_ABI_DUP2, (unsigned long)oldfd,
	    (unsigned long)newfd, 0, 0, 0, 0);
}

static long actual_backend_fcntl(int fd, int cmd, long arg)
{
	return abi6(ACTUAL_ABI_FCNTL, (unsigned long)fd,
	    (unsigned long)(unsigned int)cmd, (unsigned long)arg,
	    0, 0, 0);
}

static long actual_backend_ioctl(int fd, unsigned long request, void *arg)
{
	return abi6(ACTUAL_ABI_IOCTL, (unsigned long)fd, request,
	    (unsigned long)(uintptr_t)arg, 0, 0, 0);
}

static long actual_backend_pipe(int fds[2])
{
	return abi6(ACTUAL_ABI_PIPE, (unsigned long)(uintptr_t)fds,
	    0, 0, 0, 0, 0);
}

static long actual_backend_isatty(int fd)
{
	return abi6(ACTUAL_ABI_ISATTY, (unsigned long)fd, 0, 0, 0, 0, 0);
}

static long actual_backend_stat(const char *path, struct stat *st)
{
	return abi6(ACTUAL_ABI_STAT, (unsigned long)(uintptr_t)path,
	    (unsigned long)(uintptr_t)st, 0, 0, 0, 0);
}

static long actual_backend_lstat(const char *path, struct stat *st)
{
	return abi6(ACTUAL_ABI_LSTAT, (unsigned long)(uintptr_t)path,
	    (unsigned long)(uintptr_t)st, 0, 0, 0, 0);
}

static long actual_backend_fstat(int fd, struct stat *st)
{
	return abi6(ACTUAL_ABI_FSTAT, (unsigned long)fd,
	    (unsigned long)(uintptr_t)st, 0, 0, 0, 0);
}

static long actual_backend_unlink(const char *path)
{
	return abi6(ACTUAL_ABI_UNLINK, (unsigned long)(uintptr_t)path,
	    0, 0, 0, 0, 0);
}

static long actual_backend_mkdir(const char *path, mode_t mode)
{
	return abi6(ACTUAL_ABI_MKDIR, (unsigned long)(uintptr_t)path,
	    (unsigned long)mode, 0, 0, 0, 0);
}

static long actual_backend_rmdir(const char *path)
{
	return abi6(ACTUAL_ABI_RMDIR, (unsigned long)(uintptr_t)path,
	    0, 0, 0, 0, 0);
}

static long actual_backend_rename(const char *oldpath, const char *newpath)
{
	return abi6(ACTUAL_ABI_RENAME, (unsigned long)(uintptr_t)oldpath,
	    (unsigned long)(uintptr_t)newpath, 0, 0, 0, 0);
}

static long actual_backend_chmod(const char *path, mode_t mode)
{
	return abi6(ACTUAL_ABI_CHMOD, (unsigned long)(uintptr_t)path,
	    (unsigned long)mode, 0, 0, 0, 0);
}

static long actual_backend_access(const char *path, int mode)
{
	return abi6(ACTUAL_ABI_ACCESS, (unsigned long)(uintptr_t)path,
	    (unsigned long)(unsigned int)mode, 0, 0, 0, 0);
}

static long actual_backend_chdir(const char *path)
{
	return abi6(ACTUAL_ABI_CHDIR, (unsigned long)(uintptr_t)path,
	    0, 0, 0, 0, 0);
}

static long actual_backend_getcwd(char *buf, size_t size)
{
	return abi6(ACTUAL_ABI_GETCWD, (unsigned long)(uintptr_t)buf,
	    (unsigned long)size, 0, 0, 0, 0);
}

static long actual_backend_dir_read(int fd, struct actual_dirent *ent)
{
	return abi6(ACTUAL_ABI_DIR_READ, (unsigned long)fd,
	    (unsigned long)(uintptr_t)ent, 0, 0, 0, 0);
}

static long actual_backend_clock_gettime(int clockid, struct timespec *ts)
{
	return abi6(ACTUAL_ABI_CLOCK_GETTIME, (unsigned long)clockid,
	    (unsigned long)(uintptr_t)ts, 0, 0, 0, 0);
}

static long actual_backend_nanosleep(const struct timespec *req,
    struct timespec *rem)
{
	return abi6(ACTUAL_ABI_NANOSLEEP, (unsigned long)(uintptr_t)req,
	    (unsigned long)(uintptr_t)rem, 0, 0, 0, 0);
}

static long actual_backend_times(struct tms *buf)
{
	return abi6(ACTUAL_ABI_TIMES, (unsigned long)(uintptr_t)buf,
	    0, 0, 0, 0, 0);
}

static long actual_backend_gettimeofday(struct timeval *tv, void *tz)
{
	return abi6(ACTUAL_ABI_GETTIMEOFDAY, (unsigned long)(uintptr_t)tv,
	    (unsigned long)(uintptr_t)tz, 0, 0, 0, 0);
}

static long actual_backend_getrlimit(int resource, struct rlimit *rlim)
{
	return abi6(ACTUAL_ABI_GETRLIMIT, (unsigned long)resource,
	    (unsigned long)(uintptr_t)rlim, 0, 0, 0, 0);
}

static long actual_backend_setrlimit(int resource, const struct rlimit *rlim)
{
	return abi6(ACTUAL_ABI_SETRLIMIT, (unsigned long)resource,
	    (unsigned long)(uintptr_t)rlim, 0, 0, 0, 0);
}

static long actual_backend_sigaction(int sig, const struct sigaction *act,
    struct sigaction *old)
{
	return abi6(ACTUAL_ABI_SIGACTION, (unsigned long)sig,
	    (unsigned long)(uintptr_t)act, (unsigned long)(uintptr_t)old,
	    0, 0, 0);
}

static long actual_backend_sigprocmask(int how, const sigset_t *set,
    sigset_t *old)
{
	return abi6(ACTUAL_ABI_SIGPROCMASK, (unsigned long)how,
	    (unsigned long)(uintptr_t)set, (unsigned long)(uintptr_t)old,
	    0, 0, 0);
}

static long actual_backend_mem_map(size_t length, int prot, int flags,
    uintptr_t *addr)
{
	return abi6(ACTUAL_ABI_MMAP, (unsigned long)length,
	    (unsigned long)(unsigned int)prot, (unsigned long)(unsigned int)flags,
	    (unsigned long)(uintptr_t)addr, 0, 0);
}

static long actual_backend_mem_unmap(uintptr_t addr, size_t length)
{
	return abi6(ACTUAL_ABI_MUNMAP, (unsigned long)addr,
	    (unsigned long)length, 0, 0, 0, 0);
}

static long actual_backend_getrandom(void *buf, size_t len,
    unsigned int flags)
{
	return abi6(ACTUAL_ABI_GETRANDOM, (unsigned long)(uintptr_t)buf,
	    (unsigned long)len, (unsigned long)flags, 0, 0, 0);
}

static long actual_backend_port_create(const char *name, uint32_t flags)
{
	return abi6(ACTUAL_ABI_PORT_CREATE, (unsigned long)(uintptr_t)name,
	    (unsigned long)flags, 0, 0, 0, 0);
}

static long actual_backend_port_lookup(const char *name)
{
	return abi6(ACTUAL_ABI_PORT_LOOKUP, (unsigned long)(uintptr_t)name,
	    0, 0, 0, 0, 0);
}

static long actual_backend_port_close(long port)
{
	return abi6(ACTUAL_ABI_PORT_CLOSE, (unsigned long)port,
	    0, 0, 0, 0, 0);
}

static long actual_backend_port_send(long port,
    const struct actual_ipc_message *msg, uint32_t timeout_ms)
{
	return abi6(ACTUAL_ABI_PORT_SEND, (unsigned long)port,
	    (unsigned long)(uintptr_t)msg, (unsigned long)timeout_ms,
	    0, 0, 0);
}

static long actual_backend_port_recv(long port, struct actual_ipc_message *msg,
    uint32_t timeout_ms)
{
	return abi6(ACTUAL_ABI_PORT_RECV, (unsigned long)port,
	    (unsigned long)(uintptr_t)msg, (unsigned long)timeout_ms,
	    0, 0, 0);
}

static long actual_backend_port_call(long port,
    const struct actual_ipc_message *req, struct actual_ipc_message *reply,
    uint32_t timeout_ms)
{
	return abi6(ACTUAL_ABI_PORT_CALL, (unsigned long)port,
	    (unsigned long)(uintptr_t)req, (unsigned long)(uintptr_t)reply,
	    (unsigned long)timeout_ms, 0, 0);
}

static long actual_backend_port_reply(const struct actual_ipc_message *req,
    const struct actual_ipc_message *reply)
{
	return abi6(ACTUAL_ABI_PORT_REPLY, (unsigned long)(uintptr_t)req,
	    (unsigned long)(uintptr_t)reply, 0, 0, 0, 0);
}

static long actual_backend_kernel_call(unsigned int op,
    const unsigned long args[6])
{
	return abi6(ACTUAL_ABI_KERNEL_CALL, (unsigned long)op,
	    (unsigned long)(uintptr_t)args, 0, 0, 0, 0);
}

static const struct actual_sys_ops actual_ops = {
	.version = ACTUAL_SYS_OPS_VERSION,
	.name = "actual-i386-abi1",

	.exit = actual_backend_exit,
	.fork = actual_backend_fork,
	.execve = actual_backend_execve,
	.waitpid = actual_backend_waitpid,
	.getpid = actual_backend_getpid,
	.getppid = actual_backend_getppid,
	.getuid = actual_backend_getuid,
	.geteuid = actual_backend_geteuid,
	.getgid = actual_backend_getgid,
	.getegid = actual_backend_getegid,
	.getgroups = actual_backend_getgroups,
	.setpgid = actual_backend_setpgid,
	.getpgrp = actual_backend_getpgrp,
	.kill = actual_backend_kill,
	.umask = actual_backend_umask,

	.open = actual_backend_open,
	.close = actual_backend_close,
	.read = actual_backend_read,
	.write = actual_backend_write,
	.lseek = actual_backend_lseek,
	.dup = actual_backend_dup,
	.dup2 = actual_backend_dup2,
	.fcntl = actual_backend_fcntl,
	.ioctl = actual_backend_ioctl,
	.pipe = actual_backend_pipe,
	.isatty = actual_backend_isatty,

	.stat = actual_backend_stat,
	.lstat = actual_backend_lstat,
	.fstat = actual_backend_fstat,
	.unlink = actual_backend_unlink,
	.mkdir = actual_backend_mkdir,
	.rmdir = actual_backend_rmdir,
	.rename = actual_backend_rename,
	.chmod = actual_backend_chmod,
	.access = actual_backend_access,
	.chdir = actual_backend_chdir,
	.getcwd = actual_backend_getcwd,
	.dir_read = actual_backend_dir_read,

	.clock_gettime = actual_backend_clock_gettime,
	.nanosleep = actual_backend_nanosleep,
	.times = actual_backend_times,
	.gettimeofday = actual_backend_gettimeofday,
	.getrlimit = actual_backend_getrlimit,
	.setrlimit = actual_backend_setrlimit,

	.sigaction = actual_backend_sigaction,
	.sigprocmask = actual_backend_sigprocmask,

	.mem_map = actual_backend_mem_map,
	.mem_unmap = actual_backend_mem_unmap,
	.getrandom = actual_backend_getrandom,

	.kernel_call = actual_backend_kernel_call,

	.port_create = actual_backend_port_create,
	.port_lookup = actual_backend_port_lookup,
	.port_close = actual_backend_port_close,
	.port_send = actual_backend_port_send,
	.port_recv = actual_backend_port_recv,
	.port_call = actual_backend_port_call,
	.port_reply = actual_backend_port_reply,
};

const struct actual_sys_ops *actual_sys_default_ops(void)
{
	return &actual_ops;
}
