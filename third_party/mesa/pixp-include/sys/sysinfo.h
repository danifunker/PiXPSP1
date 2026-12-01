/* sys/sysinfo.h for Mesa on PiXPSP1: the size of memory, which is all Mesa's v3d driver asks. */
#ifndef PIXP_SYS_SYSINFO_H
#define PIXP_SYS_SYSINFO_H
#include <stdint.h>
#include "xf86drm.h"
struct sysinfo { uint64_t totalram; unsigned mem_unit; };
static inline int sysinfo(struct sysinfo *info) { info->totalram = pixp_v3d_total_memory(); info->mem_unit = 1; return 0; }
#endif
