/* xf86drm.h for Mesa on PiXPSP1: what Mesa's v3d driver uses of libdrm, answered by
   src/gallium/winsys/v3d/pixp/pixp_v3d_drm.c with requests to bcmv3d.sys (MESA-PORT.md).
   The "file descriptor" of the device is a token, not one of the C library: closing and
   duplicating it go through the routines here. */
#ifndef PIXP_XF86DRM_H
#define PIXP_XF86DRM_H

#include <stdint.h>
#include <io.h>
#include "drm-uapi/drm.h"

#ifdef __cplusplus
extern "C" {
#endif

int pixp_v3d_open(void);                    /* the device of bcmv3d.sys with its core answering: a token, or -1 */
int pixp_v3d_close(int fd);
int pixp_v3d_dup(int fd);
uint64_t pixp_v3d_total_memory(void);
#include <time.h>
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1
#endif
int pixp_v3d_clock(struct timespec *time);   /* the time since the system started */
#define clock_gettime(clock, time) pixp_v3d_clock(time)

int drmIoctl(int fd, unsigned long request, void *arg);
int drmSyncobjCreate(int fd, uint32_t flags, uint32_t *handle);
int drmSyncobjDestroy(int fd, uint32_t handle);
int drmSyncobjWait(int fd, uint32_t *handles, unsigned num_handles, int64_t timeout_nsec, unsigned flags,
                   uint32_t *first_signaled);
int drmSyncobjImportSyncFile(int fd, uint32_t handle, int sync_file_fd);
int drmSyncobjExportSyncFile(int fd, uint32_t handle, int *sync_file_fd);
int drmPrimeHandleToFD(int fd, uint32_t handle, uint32_t flags, int *prime_fd);
int drmPrimeFDToHandle(int fd, int prime_fd, uint32_t *handle);

#ifdef __cplusplus
}
#endif

#undef close
#define close(fd) pixp_v3d_close(fd)
#define lseek _lseek
#define F_DUPFD_CLOEXEC 1030
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#define fcntl(fd, command, least) pixp_v3d_dup(fd)

#ifndef DRM_CLOEXEC
#define DRM_CLOEXEC 0
#endif
#ifndef DRM_RDWR
#define DRM_RDWR 0
#endif

#endif
