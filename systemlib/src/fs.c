#include "internal.h"
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <limits.h>

int open(const char *path, int flags, ...)
{
	const struct actual_sys_ops *ops = __actual_ops();
	mode_t mode = 0;
	va_list ap;

	if (flags & O_CREAT) {
		va_start(ap, flags);
		mode = va_arg(ap, mode_t);
		va_end(ap);
	}
	if (ops == NULL || ops->open == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->open(path, flags, mode));
}

int creat(const char *path, mode_t mode)
{
	return open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
}

int close(int fd)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->close == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->close(fd));
}

ssize_t read(int fd, void *buf, size_t count)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->read == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return (ssize_t)__actual_posix_ret(ops->read(fd, buf, count));
}

ssize_t write(int fd, const void *buf, size_t count)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->write == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return (ssize_t)__actual_posix_ret(ops->write(fd, buf, count));
}

off_t lseek(int fd, off_t offset, int whence)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->lseek == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return (off_t)__actual_posix_ret(ops->lseek(fd, offset, whence));
}

int dup(int oldfd)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->dup == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->dup(oldfd));
}

int dup2(int oldfd, int newfd)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->dup2 == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->dup2(oldfd, newfd));
}

int pipe(int fds[2])
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->pipe == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->pipe(fds));
}

int fcntl(int fd, int cmd, ...)
{
	const struct actual_sys_ops *ops = __actual_ops();
	long arg = 0;
	va_list ap;

	switch (cmd) {
	case F_GETFD:
	case F_GETFL:
		break;
	case F_SETFD:
	case F_DUPFD:
	case F_DUPFD_CLOEXEC:
	case F_SETFL:
	case F_SETLK:
	case F_SETLKW:
		va_start(ap, cmd);
		arg = (cmd == F_SETFD) ? (long)va_arg(ap, int) :
		    va_arg(ap, long);
		va_end(ap);
		break;
	default:
		break;
	}
	if (ops == NULL || ops->fcntl == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->fcntl(fd, cmd, arg));
}

int ioctl(int fd, unsigned long request, ...)
{
	const struct actual_sys_ops *ops = __actual_ops();
	void *arg = NULL;
	va_list ap;

	va_start(ap, request);
	arg = va_arg(ap, void *);
	va_end(ap);
	if (ops == NULL || ops->ioctl == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->ioctl(fd, request, arg));
}

int isatty(int fd)
{
	const struct actual_sys_ops *ops = __actual_ops();
	long rv;

	if (ops == NULL || ops->isatty == NULL) {
		errno = ENOSYS;
		return 0;
	}
	rv = ops->isatty(fd);
	if (rv < 0) {
		errno = (int)-rv;
		return 0;
	}
	if (rv == 0) {
		errno = ENOTTY;
		return 0;
	}
	return 1;
}

int stat(const char *path, struct stat *st)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->stat == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->stat(path, st));
}

int lstat(const char *path, struct stat *st)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->lstat == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->lstat(path, st));
}

int fstat(int fd, struct stat *st)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->fstat == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->fstat(fd, st));
}

int mkdir(const char *path, mode_t mode)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->mkdir == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->mkdir(path, mode));
}

int chmod(const char *path, mode_t mode)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->chmod == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->chmod(path, mode));
}

int fchmod(int fd, mode_t mode)
{
	(void)fd;
	(void)mode;
	errno = ENOSYS;
	return -1;
}

int umask(mode_t mask)
{
	const struct actual_sys_ops *ops = __actual_ops();
	long rv;

	if (ops == NULL || ops->umask == NULL) {
		errno = ENOSYS;
		return -1;
	}
	rv = ops->umask(mask);
	if (rv < 0) {
		errno = (int)-rv;
		return -1;
	}
	return (int)rv;
}

int unlink(const char *path)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->unlink == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->unlink(path));
}

int rmdir(const char *path)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->rmdir == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->rmdir(path));
}

int access(const char *path, int mode)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->access == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->access(path, mode));
}

int rename(const char *oldpath, const char *newpath)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->rename == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->rename(oldpath, newpath));
}

int chdir(const char *path)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->chdir == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->chdir(path));
}

char *getcwd(char *buf, size_t size)
{
	const struct actual_sys_ops *ops = __actual_ops();
	char *allocated = NULL;
	long rv;

	if (ops == NULL || ops->getcwd == NULL) {
		errno = ENOSYS;
		return NULL;
	}
	if (buf == NULL) {
		size_t want = size > 0 ? size : PATH_MAX;
		allocated = malloc(want);
		if (allocated == NULL) {
			errno = ENOMEM;
			return NULL;
		}
		buf = allocated;
		size = want;
	}
	rv = ops->getcwd(buf, size);
	if (rv < 0) {
		int e = (int)-rv;
		free(allocated);
		errno = e;
		return NULL;
	}
	return buf;
}
