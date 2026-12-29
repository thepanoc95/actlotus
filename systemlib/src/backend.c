#include "internal.h"
#include <actual/system.h>

static const struct actual_sys_ops *active_ops;

const struct actual_sys_ops *__actual_ops(void)
{
	if (active_ops != NULL)
		return active_ops;
	return actual_sys_default_ops();
}

int actual_sys_set_ops(const struct actual_sys_ops *ops)
{
	if (ops != NULL && ops->version != ACTUAL_SYS_OPS_VERSION) {
		errno = EINVAL;
		return -1;
	}
	active_ops = ops;
	return 0;
}

const struct actual_sys_ops *actual_sys_get_ops(void)
{
	return __actual_ops();
}

const char *actual_backend_name(void)
{
	const struct actual_sys_ops *ops = __actual_ops();
	return (ops != NULL && ops->name != NULL) ? ops->name : "none";
}

long actual_kernel_call(unsigned int op, unsigned long a0,
    unsigned long a1, unsigned long a2, unsigned long a3,
    unsigned long a4, unsigned long a5)
{
	const struct actual_sys_ops *ops = __actual_ops();
	unsigned long args[6];

	args[0] = a0;
	args[1] = a1;
	args[2] = a2;
	args[3] = a3;
	args[4] = a4;
	args[5] = a5;
	if (ops == NULL || ops->kernel_call == NULL)
		return -ENOSYS;
	return ops->kernel_call(op, args);
}

void *actual_mmap(size_t length, int prot, int flags)
{
	const struct actual_sys_ops *ops = __actual_ops();
	uintptr_t addr = 0;
	long rv;

	if (length == 0) {
		errno = EINVAL;
		return ACTUAL_MAP_FAILED;
	}
	if (ops == NULL || ops->mem_map == NULL) {
		errno = ENOSYS;
		return ACTUAL_MAP_FAILED;
	}
	rv = ops->mem_map(length, prot, flags, &addr);
	if (rv < 0) {
		errno = (int)-rv;
		return ACTUAL_MAP_FAILED;
	}
	return (void *)addr;
}

int actual_munmap(void *addr, size_t length)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->mem_unmap == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->mem_unmap((uintptr_t)addr, length));
}

ssize_t actual_getrandom(void *buf, size_t length, unsigned int flags)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (ops == NULL || ops->getrandom == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return (ssize_t)__actual_posix_ret(ops->getrandom(buf, length, flags));
}
