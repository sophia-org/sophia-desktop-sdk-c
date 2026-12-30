/* Linux fixture only. The launcher supplies the source and owns its budget.
 * File properties establish suitability, never the identity of the launcher. */
#include <fcntl.h>
#include <limits.h>
#include <linux/magic.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/vfs.h>

static uint8_t *pull_source(int fd)
{
    const int seals = F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL;
    struct stat st;
    struct statfs fs;
    int flags = fcntl(fd, F_GETFL);
    if (fd < 3 || flags < 0 || (flags & O_ACCMODE) != O_RDWR ||
        fcntl(fd, F_GET_SEALS) != seals || fstat(fd, &st) ||
        !S_ISREG(st.st_mode) || st.st_size != ST1_BYTES || st.st_nlink ||
        fstatfs(fd, &fs) || fs.f_type != TMPFS_MAGIC)
        return MAP_FAILED;
    return mmap(NULL, ST1_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
}
