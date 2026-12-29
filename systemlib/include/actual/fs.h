#ifndef _ACTUAL_FS_H
#define _ACTUAL_FS_H

#include <stdint.h>

/*
 * Portable directory entry exchanged with the backend.  The public
 * <dirent.h> readdir() wrapper converts this into struct dirent so the
 * backend contract does not depend on the libc-visible layout.
 */
#define ACTUAL_DT_UNKNOWN 0
#define ACTUAL_DT_FIFO    1
#define ACTUAL_DT_CHR     2
#define ACTUAL_DT_DIR     4
#define ACTUAL_DT_BLK     6
#define ACTUAL_DT_REG     8
#define ACTUAL_DT_LNK     10
#define ACTUAL_DT_SOCK    12
#define ACTUAL_DT_WHT     14

#define ACTUAL_NAME_MAX   255

struct actual_dirent {
	uint64_t ino;
	uint32_t type;
	char name[ACTUAL_NAME_MAX + 1];
};

#endif
