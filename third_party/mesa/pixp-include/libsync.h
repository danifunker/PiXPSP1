/* libsync.h for Mesa on PiXPSP1: a job of bcmv3d.sys is over when its request returns, so a
   fence is a token that has always been signalled; merging two leaves either. */
#ifndef PIXP_LIBSYNC_H
#define PIXP_LIBSYNC_H
static inline int sync_accumulate(const char *name, int *fd1, int fd2)
{
    (void)name;
    if (*fd1 < 0) {
        *fd1 = fd2;
    }
    return 0;
}
static inline int sync_wait(int fd, int timeout) { (void)fd; (void)timeout; return 0; }
#endif
