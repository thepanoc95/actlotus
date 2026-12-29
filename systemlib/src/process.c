#include "internal.h"
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/ioctl.h>

extern char **environ;

pid_t fork(void)
{
	const struct actual_sys_ops *ops = __actual_ops();
	long rv;

	if (ops == NULL || ops->fork == NULL) {
		errno = ENOSYS;
		return -1;
	}
	/* Avoid duplicated buffered output in parent and child. */
	fflush(NULL);
	rv = ops->fork();
	if (rv < 0) {
		errno = (int)-rv;
		return -1;
	}
	return (pid_t)rv;
}

int execve(const char *path, char *const argv[], char *const envp[])
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->execve == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->execve(path, argv, envp));
}

int execv(const char *path, char *const argv[])
{
	return execve(path, argv, environ);
}

int execvp(const char *file, char *const argv[])
{
	const char *path;
	char buf[1024];
	int saw_eacces = 0;

	if (file == NULL || *file == '\0') {
		errno = ENOENT;
		return -1;
	}
	if (strchr(file, '/') != NULL)
		return execve(file, argv, environ);
	path = getenv("PATH");
	if (path == NULL)
		path = "/bin:/usr/bin";
	while (*path != '\0') {
		const char *end = strchr(path, ':');
		size_t dlen = end != NULL ? (size_t)(end - path) : strlen(path);
		size_t flen = strlen(file);

		if (dlen + 1 + flen + 1 <= sizeof(buf)) {
			if (dlen > 0) {
				memcpy(buf, path, dlen);
				buf[dlen] = '/';
				memcpy(buf + dlen + 1, file, flen + 1);
			} else {
				memcpy(buf, file, flen + 1);
			}
			execve(buf, argv, environ);
			if (errno == EACCES)
				saw_eacces = 1;
			else if (errno != ENOENT && errno != ENOTDIR) {
				return -1;
			}
		}
		if (end == NULL)
			break;
		path = end + 1;
	}
	errno = saw_eacces ? EACCES : ENOENT;
	return -1;
}

static int exec_variadic(int use_path, const char *file, const char *arg,
    va_list ap)
{
	char **argv = NULL;
	size_t cap = 0, n = 0;
	int rc;

	if (arg != NULL) {
		cap = 8;
		argv = malloc(cap * sizeof(char *));
		if (argv == NULL) {
			errno = ENOMEM;
			return -1;
		}
		argv[n++] = (char *)arg;
	}
	for (;;) {
		const char *next = va_arg(ap, const char *);

		if (next == NULL)
			break;
		if (n + 2 > cap) {
			size_t ncap = cap ? cap * 2 : 8;
			char **nv = realloc(argv, ncap * sizeof(char *));
			if (nv == NULL) {
				free(argv);
				errno = ENOMEM;
				return -1;
			}
			argv = nv;
			cap = ncap;
		}
		argv[n++] = (char *)next;
	}
	if (n + 1 > cap) {
		size_t ncap = cap ? cap * 2 : 8;
		char **nv = realloc(argv, ncap * sizeof(char *));
		if (nv == NULL) {
			free(argv);
			errno = ENOMEM;
			return -1;
		}
		argv = nv;
		cap = ncap;
	}
	argv[n] = NULL;
	rc = use_path ? execvp(file, argv) : execv(file, argv);
	free(argv);
	return rc;
}

int execl(const char *path, const char *arg, ...)
{
	va_list ap;
	int rc;

	va_start(ap, arg);
	rc = exec_variadic(0, path, arg, ap);
	va_end(ap);
	return rc;
}

int execlp(const char *file, const char *arg, ...)
{
	va_list ap;
	int rc;

	va_start(ap, arg);
	rc = exec_variadic(1, file, arg, ap);
	va_end(ap);
	return rc;
}

pid_t waitpid(pid_t pid, int *status, int options)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->waitpid == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return (pid_t)__actual_posix_ret(ops->waitpid((long)pid, status,
	    options));
}

pid_t wait(int *status)
{
	return waitpid(-1, status, 0);
}

pid_t getpid(void)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->getpid == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return (pid_t)__actual_posix_ret(ops->getpid());
}

pid_t getppid(void)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->getppid == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return (pid_t)__actual_posix_ret(ops->getppid());
}

uid_t getuid(void)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->getuid == NULL) {
		errno = ENOSYS;
		return (uid_t)-1;
	}
	return (uid_t)ops->getuid();
}

uid_t geteuid(void)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->geteuid == NULL) {
		errno = ENOSYS;
		return (uid_t)-1;
	}
	return (uid_t)ops->geteuid();
}

gid_t getgid(void)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->getgid == NULL) {
		errno = ENOSYS;
		return (gid_t)-1;
	}
	return (gid_t)ops->getgid();
}

gid_t getegid(void)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->getegid == NULL) {
		errno = ENOSYS;
		return (gid_t)-1;
	}
	return (gid_t)ops->getegid();
}

int getgroups(int size, gid_t list[])
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->getgroups == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->getgroups(size, list));
}

int setpgid(pid_t pid, pid_t pgid)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->setpgid == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->setpgid((long)pid, (long)pgid));
}

pid_t getpgrp(void)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->getpgrp == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return (pid_t)__actual_posix_ret(ops->getpgrp());
}

pid_t setpgrp(void)
{
	if (setpgid(0, 0) < 0)
		return -1;
	return getpgrp();
}

pid_t tcgetpgrp(int fd)
{
	char arg[sizeof(pid_t) + 8];
	pid_t pgrp = -1;

	if (ioctl(fd, TIOCGPGRP, arg) < 0)
		return -1;
	memcpy(&pgrp, arg, sizeof(pgrp));
	return pgrp;
}

int tcsetpgrp(int fd, pid_t pgrp)
{
	char arg[sizeof(pid_t) + 8];

	memset(arg, 0, sizeof(arg));
	memcpy(arg, &pgrp, sizeof(pgrp));
	return ioctl(fd, TIOCSPGRP, arg);
}

int kill(pid_t pid, int sig)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->kill == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->kill((long)pid, sig));
}

int raise(int sig)
{
	return kill(getpid(), sig);
}

static int sig_valid(int sig)
{
	return sig >= 1 && sig < NSIG;
}

int sigemptyset(sigset_t *set)
{
	if (set == NULL) {
		errno = EINVAL;
		return -1;
	}
	*set = 0;
	return 0;
}

int sigfillset(sigset_t *set)
{
	if (set == NULL) {
		errno = EINVAL;
		return -1;
	}
	*set = ~(sigset_t)0;
	return 0;
}

int sigaddset(sigset_t *set, int signum)
{
	if (set == NULL || !sig_valid(signum)) {
		errno = EINVAL;
		return -1;
	}
	*set |= (sigset_t)1 << (signum - 1);
	return 0;
}

int sigdelset(sigset_t *set, int signum)
{
	if (set == NULL || !sig_valid(signum)) {
		errno = EINVAL;
		return -1;
	}
	*set &= ~((sigset_t)1 << (signum - 1));
	return 0;
}

int sigismember(const sigset_t *set, int signum)
{
	if (set == NULL || !sig_valid(signum)) {
		errno = EINVAL;
		return -1;
	}
	return ((*set & ((sigset_t)1 << (signum - 1))) != 0) ? 1 : 0;
}

int sigaction(int signum, const struct sigaction *act,
    struct sigaction *oldact)
{
	const struct actual_sys_ops *ops = __actual_ops();
	long rv;

	if (oldact != NULL) {
		memset(oldact, 0, sizeof(*oldact));
		oldact->sa_handler = SIG_ERR;
	}
	if (ops == NULL || ops->sigaction == NULL) {
		errno = ENOSYS;
		return -1;
	}
	rv = ops->sigaction(signum, act, oldact);
	if (rv < 0) {
		if (oldact != NULL)
			oldact->sa_handler = SIG_ERR;
		errno = (int)-rv;
		return -1;
	}
	return 0;
}

void (*signal(int signum, void (*handler)(int)))(int)
{
	struct sigaction act, old;

	memset(&act, 0, sizeof(act));
	act.sa_handler = handler;
	act.sa_flags = 0;
	if (sigaction(signum, &act, &old) < 0)
		return SIG_ERR;
	return old.sa_handler;
}

int sigprocmask(int how, const sigset_t *set, sigset_t *oldset)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->sigprocmask == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->sigprocmask(how, set, oldset));
}

int sigsuspend(const sigset_t *mask)
{
	(void)mask;
	errno = ENOSYS;
	return -1;
}
