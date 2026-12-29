#ifndef ACTUAL_PLATFORM_H
#define ACTUAL_PLATFORM_H

#include <actual/types.h>

/*
 * Platform contract: boot protocol, firmware/memory discovery, console
 * hardware and shutdown.  Core kernel code only sees struct boot_info and
 * the functions below.
 */
struct boot_info {
	u32 boot_magic;
	const char *cmdline;
	u64 mem_lower_kb;
	u64 mem_upper_kb;
};

const char *platform_name(void);

void platform_console_init(void);
void platform_console_putc(char c);

/* Exit the machine / QEMU test harness.  status 0 = pass, non-zero = fail. */
void platform_exit(int status) __noreturn;

#endif
