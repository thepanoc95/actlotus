#include "internal.h"
#include <sys/resource.h>

int getrlimit(int resource, struct rlimit *rlim)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (rlim == NULL) {
		errno = EINVAL;
		return -1;
	}
	if (ops == NULL || ops->getrlimit == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->getrlimit(resource, rlim));
}

int setrlimit(int resource, const struct rlimit *rlim)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (rlim == NULL) {
		errno = EINVAL;
		return -1;
	}
	if (ops == NULL || ops->setrlimit == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->setrlimit(resource, rlim));
}
