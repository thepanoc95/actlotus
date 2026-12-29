#include "internal.h"
#include <time.h>
#include <sys/time.h>
#include <sys/times.h>
#include <unistd.h>
#include <errno.h>

time_t time(time_t *tloc)
{
	struct timespec ts;

	if (clock_gettime(CLOCK_REALTIME, &ts) < 0)
		return (time_t)-1;
	if (tloc != NULL)
		*tloc = ts.tv_sec;
	return ts.tv_sec;
}

int clock_gettime(int clockid, struct timespec *tp)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (tp == NULL) {
		errno = EINVAL;
		return -1;
	}
	if (ops == NULL || ops->clock_gettime == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->clock_gettime(clockid, tp));
}

int clock_getres(int clockid, struct timespec *res)
{
	(void)clockid;
	if (res != NULL) {
		res->tv_sec = 0;
		res->tv_nsec = 1000000L; /* 1 ms scheduler tick */
	}
	return 0;
}

int gettimeofday(struct timeval *tv, void *tz)
{
	const struct actual_sys_ops *ops = __actual_ops();

	(void)tz;
	if (tv == NULL) {
		errno = EINVAL;
		return -1;
	}
	if (ops != NULL && ops->gettimeofday != NULL)
		return __actual_posix_int(ops->gettimeofday(tv, tz));
	if (ops != NULL && ops->clock_gettime != NULL) {
		struct timespec ts;
		long rv = ops->clock_gettime(CLOCK_REALTIME, &ts);

		if (rv < 0) {
			errno = (int)-rv;
			return -1;
		}
		tv->tv_sec = ts.tv_sec;
		tv->tv_usec = ts.tv_nsec / 1000;
		return 0;
	}
	errno = ENOSYS;
	return -1;
}

int settimeofday(const struct timeval *tv, const void *tz)
{
	(void)tv;
	(void)tz;
	errno = ENOSYS;
	return -1;
}

int nanosleep(const struct timespec *req, struct timespec *rem)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (req == NULL) {
		errno = EINVAL;
		return -1;
	}
	if (ops == NULL || ops->nanosleep == NULL) {
		errno = ENOSYS;
		return -1;
	}
	return __actual_posix_int(ops->nanosleep(req, rem));
}

unsigned int sleep(unsigned int seconds)
{
	struct timespec req, rem;

	req.tv_sec = (time_t)seconds;
	req.tv_nsec = 0;
	if (nanosleep(&req, &rem) == 0)
		return 0;
	if (errno == EINTR)
		return (unsigned int)rem.tv_sec +
		    (rem.tv_nsec > 0 ? 1u : 0u);
	return seconds;
}

int usleep(useconds_t usec)
{
	struct timespec req;

	req.tv_sec = (time_t)(usec / 1000000u);
	req.tv_nsec = (long)(usec % 1000000u) * 1000L;
	return nanosleep(&req, NULL);
}

unsigned int alarm(unsigned int seconds)
{
	(void)seconds;
	return 0;
}

clock_t times(struct tms *buf)
{
	const struct actual_sys_ops *ops = __actual_ops();

	if (buf == NULL) {
		errno = EINVAL;
		return (clock_t)-1;
	}
	if (ops == NULL || ops->times == NULL) {
		errno = ENOSYS;
		return (clock_t)-1;
	}
	return (clock_t)__actual_posix_ret(ops->times(buf));
}

clock_t clock(void)
{
	struct timespec ts;

	if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) < 0)
		return (clock_t)-1;
	return (clock_t)(ts.tv_sec * CLOCKS_PER_SEC +
	    ts.tv_nsec / (1000000000L / CLOCKS_PER_SEC));
}

long sysconf(int name)
{
	switch (name) {
	case _SC_ARG_MAX:
		return 4096;
	case _SC_OPEN_MAX:
		return 64;
	case _SC_PAGESIZE:
		return 4096;
	case _SC_CLK_TCK:
		return 100;
	case _SC_NGROUPS_MAX:
		return 32;
	case _SC_VERSION:
		return 200809L;
	default:
		errno = EINVAL;
		return -1;
	}
}

int getpagesize(void)
{
	return 4096;
}
