/* Switch 2 (libounce): newlib has no mmap. switch2_mman.cpp implements the
 * part Vita3K uses: a large PROT_NONE anonymous mapping is an address range
 * reserved in the stack region, whose pages get memory mapped in when they
 * are made accessible (mprotect); other anonymous mappings come from the
 * heap. Protection is not enforced (no faults on this target), and file
 * mappings fail. */
#ifndef VITA3K_SWITCH2_SYS_MMAN_H
#define VITA3K_SWITCH2_SYS_MMAN_H
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
#define PROT_NONE 0
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#define MAP_SHARED 0x01
#define MAP_PRIVATE 0x02
#define MAP_FIXED 0x10
#define MAP_ANONYMOUS 0x20
#define MAP_ANON MAP_ANONYMOUS
#define MAP_NORESERVE 0x4000
#define MAP_FAILED ((void *)-1)
#define MS_ASYNC 1
#define MS_SYNC 4
#define MADV_NORMAL 0
#define MADV_DONTNEED 4
void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off);
int munmap(void *addr, size_t len);
int mprotect(void *addr, size_t len, int prot);
int msync(void *addr, size_t len, int flags);
int madvise(void *addr, size_t len, int advice);
#ifdef __cplusplus
}
#endif
#endif
