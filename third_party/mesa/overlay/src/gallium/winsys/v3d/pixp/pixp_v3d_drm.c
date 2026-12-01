/*
 * pixp_v3d_drm.c (PiXP): what Mesa's v3d driver asks of libdrm and the Linux kernel, answered
 * with bcmv3d.sys, the driver of the 3D core of the Raspberry Pi 4 on PiXPSP1 (MESA-PORT.md).
 *
 * The requests of include/drm-uapi/v3d_drm.h go to the driver with their structures as they
 * are: device control function 0x810 + the number of the request, 0x81F for the closing of a
 * buffer. A job is over when its request returns, so the synchronisation objects are numbers
 * that have always been signalled. Sharing buffers with another process (PRIME, FLINK) is
 * not there.
 */

#include <windows.h>
#include <winioctl.h>
#include <errno.h>
#include <stdint.h>

#include "xf86drm.h"
#include "sys/ioccom.h"

#define PIXP_V3D_TOKEN          0x00503344      /* the device, where Mesa wants a file descriptor */
#define PIXP_V3D_FENCE          0x00503345      /* a fence "file" */
#define PIXP_V3D_GET_INFO       CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define PIXP_V3D_REQUEST(nr)    CTL_CODE(FILE_DEVICE_UNKNOWN, 0x810 + (nr), METHOD_BUFFERED, FILE_ANY_ACCESS)
#define PIXP_DRM_GEM_CLOSE      0x09
#define PIXP_DRM_COMMAND_BASE   0x40

static HANDLE pixp_v3d_device = INVALID_HANDLE_VALUE;
static LONG pixp_v3d_syncobj;

int
pixp_v3d_open(void)
{
    ULONG info[64];                             /* BCMV3D_INFO: its first word is the status, 0 for a core that answers */
    DWORD returned;
    HANDLE device;

    if (pixp_v3d_device != INVALID_HANDLE_VALUE) {
        return PIXP_V3D_TOKEN;
    }

    device = CreateFileA("\\\\.\\bcmv3d", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                         OPEN_EXISTING, 0, NULL);
    if (device == INVALID_HANDLE_VALUE) {
        return -1;
    }

    info[0] = 0xFFFFFFFF;
    if (!DeviceIoControl(device, PIXP_V3D_GET_INFO, NULL, 0, info, sizeof(info), &returned, NULL) || info[0] != 0) {
        CloseHandle(device);
        return -1;
    }

    pixp_v3d_device = device;
    return PIXP_V3D_TOKEN;
}

int
pixp_v3d_close(int fd)
{
    /* The device stays open for the life of the process: its buffers go with it. */
    return fd == PIXP_V3D_TOKEN || fd == PIXP_V3D_FENCE ? 0 : _close(fd);
}

int
pixp_v3d_dup(int fd)
{
    return fd == PIXP_V3D_TOKEN || fd == PIXP_V3D_FENCE ? fd : _dup(fd);
}

uint64_t
pixp_v3d_total_memory(void)
{
    MEMORYSTATUS status;

    status.dwLength = sizeof(status);
    GlobalMemoryStatus(&status);
    return status.dwTotalPhys;
}

int
drmIoctl(int fd, unsigned long request, void *arg)
{
    ULONG number = _IOC_NR(request);
    ULONG size = _IOC_SIZE(request);
    DWORD returned;
    DWORD code;

    if (fd != PIXP_V3D_TOKEN || pixp_v3d_device == INVALID_HANDLE_VALUE) {
        errno = EBADF;
        return -1;
    }

    if (number >= PIXP_DRM_COMMAND_BASE) {
        code = PIXP_V3D_REQUEST(number - PIXP_DRM_COMMAND_BASE);

    } else if (number == PIXP_DRM_GEM_CLOSE) {
        code = PIXP_V3D_REQUEST(0x0F);

    } else {
        errno = EINVAL;
        return -1;
    }

    if (DeviceIoControl(pixp_v3d_device, code, arg, size, arg, size, &returned, NULL)) {
        return 0;
    }

    switch (GetLastError()) {
    case ERROR_NOT_ENOUGH_MEMORY:
    case ERROR_NO_SYSTEM_RESOURCES: errno = ENOMEM; break;
    case ERROR_SEM_TIMEOUT:         errno = EIO; break;
    case ERROR_INVALID_HANDLE:      errno = ENOENT; break;
    default:                        errno = EINVAL; break;
    }

    return -1;
}

int
drmSyncobjCreate(int fd, uint32_t flags, uint32_t *handle)
{
    (void)fd; (void)flags;
    *handle = (uint32_t)InterlockedIncrement(&pixp_v3d_syncobj);
    return 0;
}

int
drmSyncobjDestroy(int fd, uint32_t handle)
{
    (void)fd; (void)handle;
    return 0;
}

int
drmSyncobjWait(int fd, uint32_t *handles, unsigned num_handles, int64_t timeout_nsec, unsigned flags,
               uint32_t *first_signaled)
{
    (void)fd; (void)handles; (void)num_handles; (void)timeout_nsec; (void)flags;
    if (first_signaled != NULL) {
        *first_signaled = 0;
    }

    return 0;
}

int
drmSyncobjImportSyncFile(int fd, uint32_t handle, int sync_file_fd)
{
    (void)fd; (void)handle; (void)sync_file_fd;
    return 0;
}

int
drmSyncobjExportSyncFile(int fd, uint32_t handle, int *sync_file_fd)
{
    (void)fd; (void)handle;
    *sync_file_fd = PIXP_V3D_FENCE;
    return 0;
}

int
drmPrimeHandleToFD(int fd, uint32_t handle, uint32_t flags, int *prime_fd)
{
    (void)fd; (void)handle; (void)flags;
    *prime_fd = -1;
    errno = ENOSYS;
    return -1;
}

int
drmPrimeFDToHandle(int fd, int prime_fd, uint32_t *handle)
{
    (void)fd; (void)prime_fd;
    *handle = 0;
    errno = ENOSYS;
    return -1;
}

int
pixp_v3d_clock(struct timespec *time)
{
    DWORD ticks = GetTickCount();

    time->tv_sec = ticks / 1000;
    time->tv_nsec = (ticks % 1000) * 1000000;
    return 0;
}

/*
 * What is not there, named in GAPS.md. The dump of control lists as text (V3D_DEBUG=cl, clif) wants
 * Mesa's packet decoder, which reads its packet descriptions with expat and zlib: v3d_job.c asks for
 * a dump only under those debugging options, and gets none. The "render only" helpers are for a 3D
 * core that hands its pictures to a separate display device of the kernel; the screen here is made
 * without one, so Mesa never calls them.
 */

struct clif_dump;
struct v3d_device_info;
struct drm_v3d_submit_cl;
struct renderonly;
struct renderonly_scanout;
struct pipe_resource;
struct winsys_handle;

struct clif_dump *
clif_dump_init(const struct v3d_device_info *devinfo, void *out, int pretty, int nobin)
{
    (void)devinfo; (void)out; (void)pretty; (void)nobin;
    return NULL;
}

void clif_dump(struct clif_dump *clif, const struct drm_v3d_submit_cl *submit) { (void)clif; (void)submit; }
void clif_dump_destroy(struct clif_dump *clif) { (void)clif; }
void clif_dump_add_bo(struct clif_dump *clif, const char *name, uint32_t offset, uint32_t size, void *vaddr)
{
    (void)clif; (void)name; (void)offset; (void)size; (void)vaddr;
}

void renderonly_scanout_destroy(struct renderonly_scanout *scanout, struct renderonly *ro) { (void)scanout; (void)ro; }

struct renderonly_scanout *
renderonly_create_gpu_import_for_resource(struct pipe_resource *rsc, struct renderonly *ro, struct winsys_handle *out_handle)
{
    (void)rsc; (void)ro; (void)out_handle;
    return NULL;
}
