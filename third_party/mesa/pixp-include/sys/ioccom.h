/* sys/ioccom.h for Mesa on PiXPSP1: the request numbers of drm-uapi/drm.h, encoded as Linux
   encodes them (direction, size, group, number), so that pixp_v3d_drm.c can take them apart. */
#ifndef PIXP_SYS_IOCCOM_H
#define PIXP_SYS_IOCCOM_H
#define __volatile__ volatile    /* drm.h, in its part for systems that are not Linux */
#define __inline__ __inline      /* drm_fourcc.h */
#define _IOC(dir, group, nr, size) (((unsigned long)(dir) << 30) | ((unsigned long)(size) << 16) | ((group) << 8) | (nr))
#define _IO(group, nr)          _IOC(0, group, nr, 0)
#define _IOW(group, nr, type)   _IOC(1, group, nr, sizeof(type))
#define _IOR(group, nr, type)   _IOC(2, group, nr, sizeof(type))
#define _IOWR(group, nr, type)  _IOC(3, group, nr, sizeof(type))
#define _IOC_NR(request)        ((request) & 0xFF)
#define _IOC_SIZE(request)      (((request) >> 16) & 0x3FFF)
#endif
