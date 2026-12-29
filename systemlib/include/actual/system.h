#ifndef _ACTUAL_SYSTEM_H
#define _ACTUAL_SYSTEM_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <actual/sys.h>

#define ACTUAL_SYSTEMLIB_VERSION_MAJOR 0
#define ACTUAL_SYSTEMLIB_VERSION_MINOR 1
#define ACTUAL_SYSTEMLIB_VERSION_STRING "0.1"

/* Memory mapping protection and flags (backend-neutral values). */
#define ACTUAL_PROT_NONE  0x0
#define ACTUAL_PROT_READ  0x1
#define ACTUAL_PROT_WRITE 0x2
#define ACTUAL_PROT_EXEC  0x4

#define ACTUAL_MAP_SHARED    0x01
#define ACTUAL_MAP_PRIVATE   0x02
#define ACTUAL_MAP_FIXED     0x10
#define ACTUAL_MAP_ANONYMOUS 0x20

/* Accessors for the active backend.  Pass NULL to restore the default. */
int actual_sys_set_ops(const struct actual_sys_ops *ops);
const struct actual_sys_ops *actual_sys_get_ops(void);
const struct actual_sys_ops *actual_sys_default_ops(void);

/*
 * Escape hatch for experimental or driver-specific kernel calls.  Typed
 * wrappers in <actual/driver.h> use this.  Returns a non-negative result
 * or negative errno.
 */
long actual_kernel_call(unsigned int op, unsigned long a0,
    unsigned long a1, unsigned long a2, unsigned long a3,
    unsigned long a4, unsigned long a5);

#define ACTUAL_MAP_FAILED ((void *)(intptr_t)-1)

/* Anonymous/private memory mapping convenience wrapper. */
void *actual_mmap(size_t length, int prot, int flags);
int actual_munmap(void *addr, size_t length);

ssize_t actual_getrandom(void *buf, size_t length, unsigned int flags);

const char *actual_backend_name(void);

#endif
