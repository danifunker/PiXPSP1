/* sys/mman.h for Mesa on PiXPSP1: bcmv3d.sys maps a buffer into the process when asked
   (MMAP_BO) and gives its address where Linux gives an offset for mmap; mmap of that
   "offset" is the address. The mapping goes when the buffer is closed. */
#ifndef PIXP_SYS_MMAN_H
#define PIXP_SYS_MMAN_H
#include <stdint.h>
#define PROT_READ   1
#define PROT_WRITE  2
#define MAP_SHARED  1
#define MAP_FAILED  ((void *)(intptr_t)-1)
#define mmap(address, length, protection, flags, fd, offset) ((offset) != 0 ? (void *)(uintptr_t)(offset) : MAP_FAILED)
#define munmap(address, length) 0
#endif
