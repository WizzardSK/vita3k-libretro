/* Switch 2 (libounce): no statfs. The lazy PKG cache names a volume by its
 * device and file system type: the type is 0 here. */
#ifndef VITA3K_SWITCH2_SYS_VFS_H
#define VITA3K_SWITCH2_SYS_VFS_H
#include <string.h>
struct statfs {
	unsigned long f_type;
	unsigned long f_bsize;
	unsigned long long f_blocks, f_bfree, f_bavail, f_files, f_ffree;
};
static inline int statfs(const char *path, struct statfs *buf)
{
	(void)path;
	memset(buf, 0, sizeof(*buf));
	return 0;
}
#endif
