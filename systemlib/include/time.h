#ifndef _ACTUAL_TIME_H
#define _ACTUAL_TIME_H

#include <sys/types.h>

#define CLOCKS_PER_SEC 1000000L
#define CLK_TCK        100

#define CLOCK_REALTIME           0
#define CLOCK_MONOTONIC          1
#define CLOCK_PROCESS_CPUTIME_ID 2
#define CLOCK_THREAD_CPUTIME_ID  3

time_t time(time_t *tloc);
clock_t clock(void);
int clock_gettime(int clockid, struct timespec *tp);
int nanosleep(const struct timespec *req, struct timespec *rem);
int clock_getres(int clockid, struct timespec *res);
unsigned int sleep(unsigned int seconds);
int usleep(useconds_t usec);

#endif
