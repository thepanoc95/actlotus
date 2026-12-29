#include "internal.h"
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

struct __actual_dir {
	int fd;
	struct dirent ent;
};

DIR *opendir(const char *path)
{
	DIR *d;
	int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);

	if (fd < 0)
		return NULL;
	d = calloc(1, sizeof(*d));
	if (d == NULL) {
		close(fd);
		errno = ENOMEM;
		return NULL;
	}
	d->fd = fd;
	return d;
}

struct dirent *readdir(DIR *dir)
{
	const struct actual_sys_ops *ops = __actual_ops();
	struct actual_dirent e;
	long rv;

	if (dir == NULL) {
		errno = EBADF;
		return NULL;
	}
	if (ops == NULL || ops->dir_read == NULL) {
		errno = ENOSYS;
		return NULL;
	}
	rv = ops->dir_read(dir->fd, &e);
	if (rv < 0) {
		errno = (int)-rv;
		return NULL;
	}
	if (rv == 0)
		return NULL;
	dir->ent.d_ino = (ino_t)e.ino;
	dir->ent.d_off = 0;
	dir->ent.d_type = (unsigned char)e.type;
	strlcpy(dir->ent.d_name, e.name, sizeof(dir->ent.d_name));
	dir->ent.d_reclen = (unsigned short)(offsetof(struct dirent, d_name) +
	    strlen(dir->ent.d_name) + 1);
	return &dir->ent;
}

int closedir(DIR *dir)
{
	int fd, rc;

	if (dir == NULL) {
		errno = EBADF;
		return -1;
	}
	fd = dir->fd;
	free(dir);
	rc = close(fd);
	return rc;
}

void rewinddir(DIR *dir)
{
	if (dir != NULL)
		(void)lseek(dir->fd, 0, SEEK_SET);
}

int dirfd(DIR *dir)
{
	if (dir == NULL) {
		errno = EINVAL;
		return -1;
	}
	return dir->fd;
}
