#include "internal.h"
#include <termios.h>
#include <sys/ioctl.h>
#include <errno.h>

int tcgetattr(int fd, struct termios *termios_p)
{
	if (termios_p == NULL) {
		errno = EINVAL;
		return -1;
	}
	return ioctl(fd, TCGETS, termios_p);
}

int tcsetattr(int fd, int optional_actions, const struct termios *termios_p)
{
	unsigned long req;

	if (termios_p == NULL) {
		errno = EINVAL;
		return -1;
	}
	switch (optional_actions) {
	case TCSANOW:
		req = TCSETS;
		break;
	case TCSADRAIN:
		req = TCSETSW;
		break;
	case TCSAFLUSH:
		req = TCSETSF;
		break;
	default:
		errno = EINVAL;
		return -1;
	}
	/* ioctl takes a non-const pointer in the generic interface. */
	return ioctl(fd, req, (void *)termios_p);
}

int tcdrain(int fd)
{
	(void)fd;
	errno = ENOSYS;
	return -1;
}

int tcflush(int fd, int queue_selector)
{
	(void)fd;
	(void)queue_selector;
	errno = ENOSYS;
	return -1;
}

int tcflow(int fd, int action)
{
	(void)fd;
	(void)action;
	errno = ENOSYS;
	return -1;
}
