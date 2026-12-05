/* Switch 2 (libounce): no auxiliary vector; every CPU feature query answers
 * "absent" */
#ifndef VITA3K_SWITCH2_SYS_AUXV_H
#define VITA3K_SWITCH2_SYS_AUXV_H
#define AT_HWCAP 16
#define AT_HWCAP2 26
#define HWCAP_SVE (1 << 22)
#define HWCAP2_SVE2 (1 << 1)
#include <string.h>
static inline int elf_aux_info(int type, void *buf, int size) { (void)type; memset(buf, 0, size); return 0; }
static inline unsigned long getauxval(unsigned long type) { (void)type; return 0; }
#endif
