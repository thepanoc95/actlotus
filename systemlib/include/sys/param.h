#ifndef _ACTUAL_SYS_PARAM_H
#define _ACTUAL_SYS_PARAM_H

#include <limits.h>

#ifndef MAXPATHLEN
#define MAXPATHLEN PATH_MAX
#endif
#ifndef NGROUPS
#define NGROUPS NGROUPS_MAX
#endif

#define howmany(x, y) (((x) + ((y) - 1)) / (y))
#define roundup(x, y) ((((x) + ((y) - 1)) / (y)) * (y))

#endif
