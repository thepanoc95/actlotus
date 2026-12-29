#ifndef _ACTUAL_SYS_H
#define _ACTUAL_SYS_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/resource.h>
#include <signal.h>
#include <actual/fs.h>
#include <actual/ipc.h>

#define ACTUAL_SYS_OPS_VERSION 1u

/*
 * Backend contract for the system library.
 *
 * Every operation returns a non-negative result on success or a negative
 * errno on failure.  Backends contain all knowledge of the host or kernel
 * entry mechanism; the portable core above them contains no architecture
 * specific code.  A backend that does not implement an operation leaves
 * the pointer NULL, which the core reports as -ENOSYS.
 *
 * Kernel/user memory copies are the backend's responsibility: pointers
 * passed here are in the calling program's address space.
 */
struct actual_sys_ops {
	uint32_t version;
	const char *name;

	/* Process lifecycle and credentials. */
	void (*exit)(int status) __attribute__((noreturn));
	long (*fork)(void);
	long (*execve)(const char *path, char *const argv[],
	    char *const envp[]);
	long (*waitpid)(long pid, int *status, int options);
	long (*getpid)(void);
	long (*getppid)(void);
	long (*getuid)(void);
	long (*geteuid)(void);
	long (*getgid)(void);
	long (*getegid)(void);
	long (*getgroups)(int size, gid_t *list);
	long (*setpgid)(long pid, long pgid);
	long (*getpgrp)(void);
	long (*kill)(long pid, int sig);
	long (*umask)(mode_t mask);

	/* File descriptors and files. */
	long (*open)(const char *path, int flags, mode_t mode);
	long (*close)(int fd);
	long (*read)(int fd, void *buf, size_t count);
	long (*write)(int fd, const void *buf, size_t count);
	long (*lseek)(int fd, off_t offset, int whence);
	long (*dup)(int oldfd);
	long (*dup2)(int oldfd, int newfd);
	long (*fcntl)(int fd, int cmd, long arg);
	long (*ioctl)(int fd, unsigned long request, void *arg);
	long (*pipe)(int fds[2]);
	long (*isatty)(int fd);

	/* VFS namespace. */
	long (*stat)(const char *path, struct stat *st);
	long (*lstat)(const char *path, struct stat *st);
	long (*fstat)(int fd, struct stat *st);
	long (*unlink)(const char *path);
	long (*mkdir)(const char *path, mode_t mode);
	long (*rmdir)(const char *path);
	long (*rename)(const char *oldpath, const char *newpath);
	long (*chmod)(const char *path, mode_t mode);
	long (*access)(const char *path, int mode);
	long (*chdir)(const char *path);
	long (*getcwd)(char *buf, size_t size);
	long (*dir_read)(int fd, struct actual_dirent *ent);

	/* Time and resource limits. */
	long (*clock_gettime)(int clockid, struct timespec *ts);
	long (*nanosleep)(const struct timespec *req, struct timespec *rem);
	long (*times)(struct tms *buf);
	long (*gettimeofday)(struct timeval *tv, void *tz);
	long (*getrlimit)(int resource, struct rlimit *rlim);
	long (*setrlimit)(int resource, const struct rlimit *rlim);

	/* Signals. */
	long (*sigaction)(int sig, const struct sigaction *act,
	    struct sigaction *old);
	long (*sigprocmask)(int how, const sigset_t *set, sigset_t *old);

	/* Memory mapping used by malloc and mmap()-style clients. */
	long (*mem_map)(size_t length, int prot, int flags, uintptr_t *addr);
	long (*mem_unmap)(uintptr_t addr, size_t length);

	long (*getrandom)(void *buf, size_t len, unsigned int flags);

	/* Escape hatch for kernel services not yet given a typed op. */
	long (*kernel_call)(unsigned int op, const unsigned long args[6]);

	/* Actual message-passing IPC. */
	long (*port_create)(const char *name, uint32_t flags);
	long (*port_lookup)(const char *name);
	long (*port_close)(long port);
	long (*port_send)(long port, const struct actual_ipc_message *msg,
	    uint32_t timeout_ms);
	long (*port_recv)(long port, struct actual_ipc_message *msg,
	    uint32_t timeout_ms);
	long (*port_call)(long port, const struct actual_ipc_message *req,
	    struct actual_ipc_message *reply, uint32_t timeout_ms);
	long (*port_reply)(const struct actual_ipc_message *req,
	    const struct actual_ipc_message *reply);
};

#endif
