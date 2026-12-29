#include <errno.h>

/*
 * Single global errno.  systemlib programs are single-threaded for now;
 * when Actual gains user-mode threads this will become per-thread storage
 * behind the same <errno.h> interface.
 */
int errno;
