#ifndef _ACTUAL_SYS_IOCTL_H
#define _ACTUAL_SYS_IOCTL_H

#include <sys/types.h>

int ioctl(int fd, unsigned long request, ...);

/* Generic terminal job-control requests (values match Linux asm-generic). */
#define TIOCGPGRP 0x540f
#define TIOCSPGRP 0x5410

struct winsize {
	unsigned short ws_row;
	unsigned short ws_col;
	unsigned short ws_xpixel;
	unsigned short ws_ypixel;
};

#endif
