#ifndef ACTUAL_BOOT_H
#define ACTUAL_BOOT_H

#include <actual/types.h>
#include <actual/platform.h>

/* Generic kernel entry point.  Implemented in kern/main.c. */
void kernel_main(const struct boot_info *bi) __noreturn;

#endif
