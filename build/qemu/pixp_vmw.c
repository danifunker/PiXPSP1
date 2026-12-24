/*
 * The guest call of a VMware hypervisor on ARM64, for tests of the port's
 * guest service and shared-folder driver in QEMU: a guest that reads
 * MDCCSR_EL0 with 0x86 in the upper half of x7 gets the answers a VMware
 * Fusion machine gives, as far as those programs ask:
 *
 *   - the version command (the guest takes the machine for VMware's);
 *   - the time of the host;
 *   - the message channels: "RPCI" (commands of the guest: all are accepted;
 *     "f " and a packet is a request of the host-guest file system, answered
 *     from a directory of the host as the share TEST) and "TCLO" (requests
 *     of the host: "reset", "Capabilities_Register", and a "Resolution_Set"
 *     if one is asked for);
 *   - the old clipboard commands (no text on the host; text of the guest is
 *     taken and dropped).
 *
 * Off unless the environment has PIXP_VMW=1. PIXP_VMW_SHARE=DIR names the
 * directory of the share, PIXP_VMW_SIZE="W H" a size to ask the guest for,
 * PIXP_VMW_DEBUG=1 prints each file system request, PIXP_VMW_AFTER=SECONDS a time from the start of QEMU before which the
 * guest gets no answer (so that the HAL of the guest, which asks once at
 * its start, takes the machine for the QEMU machine it is).
 *
 * The file system requests are those of the first version of the protocol
 * (open, read, write, close, search, attributes, make and remove, rename,
 * volume size), with packed little-endian fields.
 *
 * Copy to target/arm/ and add to target/arm/meson.build; debug_helper.c
 * calls pixp_vmw_call for MDCCSR_EL0 (build/qemu/pixp-vmw.patch).
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "cpu.h"
#include <dirent.h>
#include <sys/statvfs.h>

#define VMW_MAGIC       0x564D5868u
#define VMW_CHANNELS    8
#define VMW_MESSAGE     0x10000
#define HGFS_HANDLES    64
#define HGFS_ATTR       45

typedef struct {
    bool open;
    uint32_t protocol;
    uint8_t in[VMW_MESSAGE];
    uint32_t in_size, in_have;
    uint8_t out[VMW_MESSAGE];
    uint32_t out_size, out_sent;
    bool out_ready;
    int step;
} VmwChannel;

typedef struct {
    int fd;                     /* of a file */
    char **names;               /* of a search */
    int count;
    char path[1024];
    bool used;
} HgfsHandle;

static VmwChannel channels[VMW_CHANNELS];
static HgfsHandle handles[HGFS_HANDLES];
static int enabled = -1;

static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void put64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
static uint32_t get32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t get64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }

static int hgfs_new(void)
{
    for (int i = 1; i < HGFS_HANDLES; i++) {
        if (!handles[i].used) {
            memset(&handles[i], 0, sizeof(handles[i]));
            handles[i].used = true;
            handles[i].fd = -1;
            return i;
        }
    }
    return 0;
}

/* The path of the host for a name of a request (its parts with a zero between them, the share first). */
static bool hgfs_path(const uint8_t *name, uint32_t room, char *path, size_t size, uint32_t *used, bool *root)
{
    const char *share = getenv("PIXP_VMW_SHARE");
    uint32_t length;

    if (room < 5) {
        return false;
    }
    length = get32(name);
    if (length > room - 5 || length > 900) {
        return false;
    }
    *used = 4 + length + 1;
    *root = length == 0;
    if (length == 0) {
        path[0] = 0;
        return true;
    }
    if (!share) {
        return false;
    }
    /* the first part is the name of the share */
    uint32_t first = strnlen((const char *)name + 4, length);
    if (first != 4 || memcmp(name + 4, "TEST", 4) != 0) {
        return false;
    }
    snprintf(path, size, "%s", share);
    for (uint32_t at = first + 1; at < length; ) {
        const char *part = (const char *)name + 4 + at;
        uint32_t len = strnlen(part, length - at);
        if (len == 0 || strcmp(part, "..") == 0 || strchr(part, '/')) {
            return false;
        }
        size_t have = strlen(path);
        snprintf(path + have, size - have, "/%.*s", (int)len, part);
        at += len + 1;
    }
    return true;
}

static void hgfs_attr(uint8_t *to, const struct stat *st)
{
    uint64_t when = (uint64_t)st->st_mtime * 10000000ULL + 116444736000000000ULL;

    memset(to, 0, HGFS_ATTR);
    put32(to, S_ISDIR(st->st_mode) ? 1 : 0);
    put64(to + 4, S_ISDIR(st->st_mode) ? 0 : st->st_size);
    put64(to + 12, when);
    put64(to + 20, when);
    put64(to + 28, when);
    put64(to + 36, when);
    to[44] = (st->st_mode & 0200) ? 6 : 4;
}

static uint32_t hgfs_errno(void)
{
    switch (errno) {
    case ENOENT: return 1;
    case EEXIST: return 4;
    case ENOTDIR: return 5;
    case ENOTEMPTY: return 6;
    case EACCES: case EPERM: return 8;
    case ENOSPC: return 12;
    default: return 10;
    }
}

/* One request: the packet starts with its number and operation; the answer with the number and a status. */
static uint32_t hgfs_request(const uint8_t *in, uint32_t size, uint8_t *out)
{
    uint32_t op, length = 8, status = 0, used;
    char path[1200], other[1200];
    bool root;
    struct stat st;
    int h;

    if (size < 8) {
        return 0;
    }
    op = get32(in + 4);
    put32(out, get32(in));
    switch (op) {
    case 0: /* open: mode, flags, permissions, name */
        if (size < 17 || !hgfs_path(in + 17, size - 17, path, sizeof(path), &used, &root) || root) {
            status = 7;
            break;
        } else {
            static const int flags[5] = { 0, O_TRUNC, O_CREAT, O_CREAT | O_EXCL, O_CREAT | O_TRUNC };
            uint32_t mode = get32(in + 8), how = get32(in + 12);
            int fd = open(path, (mode == 0 ? O_RDONLY : mode == 1 ? O_WRONLY : O_RDWR) | flags[how > 4 ? 0 : how], 0644);
            if (fd < 0) {
                status = hgfs_errno();
                break;
            }
            if (fstat(fd, &st) == 0 && S_ISDIR(st.st_mode)) {
                close(fd);
                status = 8;
                break;
            }
            h = hgfs_new();
            if (!h) {
                close(fd);
                status = 10;
                break;
            }
            handles[h].fd = fd;
            put32(out + 8, h);
            length = 12;
        }
        break;
    case 1: /* read: handle, offset, size */
        h = size >= 24 ? get32(in + 8) : 0;
        if (h <= 0 || h >= HGFS_HANDLES || !handles[h].used || handles[h].fd < 0) {
            status = 2;
        } else {
            uint32_t want = get32(in + 20);
            ssize_t got = pread(handles[h].fd, out + 12, want > 4096 ? 4096 : want, get64(in + 12));
            if (got < 0) {
                status = hgfs_errno();
            } else {
                put32(out + 8, got);
                length = 12 + got;
            }
        }
        break;
    case 2: /* write: handle, flags, offset, size, data */
        h = size >= 25 ? get32(in + 8) : 0;
        if (h <= 0 || h >= HGFS_HANDLES || !handles[h].used || handles[h].fd < 0 || get32(in + 21) > size - 25) {
            status = 2;
        } else {
            ssize_t put = pwrite(handles[h].fd, in + 25, get32(in + 21), get64(in + 13));
            if (put < 0) {
                status = hgfs_errno();
            } else {
                put32(out + 8, put);
                length = 12;
            }
        }
        break;
    case 3: /* close */
    case 6: /* search close */
        h = size >= 12 ? get32(in + 8) : 0;
        if (h <= 0 || h >= HGFS_HANDLES || !handles[h].used) {
            status = 2;
        } else {
            if (handles[h].fd >= 0) {
                close(handles[h].fd);
            }
            for (int i = 0; i < handles[h].count; i++) {
                free(handles[h].names[i]);
            }
            free(handles[h].names);
            handles[h].used = false;
        }
        break;
    case 4: /* search open: name */
        if (!hgfs_path(in + 8, size - 8, path, sizeof(path), &used, &root)) {
            status = 1;
            break;
        }
        h = hgfs_new();
        if (!h) {
            status = 10;
            break;
        }
        if (root) {
            handles[h].names = malloc(sizeof(char *));
            handles[h].names[0] = strdup("TEST");
            handles[h].count = getenv("PIXP_VMW_SHARE") ? 1 : 0;
        } else {
            DIR *dir = opendir(path);
            struct dirent *entry;
            if (!dir) {
                status = hgfs_errno();
                handles[h].used = false;
                break;
            }
            snprintf(handles[h].path, sizeof(handles[h].path), "%s", path);
            while ((entry = readdir(dir)) != NULL) {
                if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
                    continue;
                }
                handles[h].names = realloc(handles[h].names, (handles[h].count + 1) * sizeof(char *));
                handles[h].names[handles[h].count++] = strdup(entry->d_name);
            }
            closedir(dir);
        }
        put32(out + 8, h);
        length = 12;
        break;
    case 5: /* search read: handle, index */
        h = size >= 16 ? get32(in + 8) : 0;
        if (h <= 0 || h >= HGFS_HANDLES || !handles[h].used || handles[h].fd >= 0) {
            status = 2;
        } else {
            uint32_t index = get32(in + 12);
            memset(out + 8, 0, HGFS_ATTR + 5);
            length = 8 + HGFS_ATTR + 4 + 1;
            if (index < (uint32_t)handles[h].count) {
                const char *name = handles[h].names[index];
                if (handles[h].path[0]) {
                    snprintf(path, sizeof(path), "%.900s/%.250s", handles[h].path, name);
                } else {
                    snprintf(path, sizeof(path), "%s", getenv("PIXP_VMW_SHARE"));
                }
                if (stat(path, &st) == 0) {
                    hgfs_attr(out + 8, &st);
                }
                put32(out + 8 + HGFS_ATTR, strlen(name));
                memcpy(out + 8 + HGFS_ATTR + 4, name, strlen(name) + 1);
                length = 8 + HGFS_ATTR + 4 + strlen(name) + 1;
            }
        }
        break;
    case 7: /* attributes: name */
        if (!hgfs_path(in + 8, size - 8, path, sizeof(path), &used, &root)) {
            status = 1;
        } else if (root) {
            memset(out + 8, 0, HGFS_ATTR);
            put32(out + 8, 1);
            out[8 + 44] = 4;
            length = 8 + HGFS_ATTR;
        } else if (stat(path, &st) != 0) {
            status = hgfs_errno();
        } else {
            hgfs_attr(out + 8, &st);
            length = 8 + HGFS_ATTR;
        }
        break;
    case 8: /* set attributes: what, attributes, name */
        if (size < 8 + 1 + HGFS_ATTR ||
            !hgfs_path(in + 9 + HGFS_ATTR, size - 9 - HGFS_ATTR, path, sizeof(path), &used, &root) || root) {
            status = 7;
        } else if ((in[8] & 1) && truncate(path, get64(in + 9 + 4)) != 0) {
            status = hgfs_errno();
        } else if ((in[8] & 0x20) && chmod(path, (in[9 + 44] & 2) ? 0644 : 0444) != 0) {
            status = hgfs_errno();
        }
        break;
    case 9: /* make a directory: permissions, name */
        if (size < 9 || !hgfs_path(in + 9, size - 9, path, sizeof(path), &used, &root) || root) {
            status = 7;
        } else if (mkdir(path, 0755) != 0) {
            status = hgfs_errno();
        }
        break;
    case 10: /* delete a file */
    case 11: /* remove a directory */
        if (!hgfs_path(in + 8, size - 8, path, sizeof(path), &used, &root) || root) {
            status = 7;
        } else if ((op == 10 ? unlink(path) : rmdir(path)) != 0) {
            status = hgfs_errno();
        }
        break;
    case 12: /* rename: the old name, the new name */
        if (!hgfs_path(in + 8, size - 8, path, sizeof(path), &used, &root) || root || 8 + used > size ||
            !hgfs_path(in + 8 + used, size - 8 - used, other, sizeof(other), &used, &root) || root) {
            status = 7;
        } else if (rename(path, other) != 0) {
            status = hgfs_errno();
        }
        break;
    case 13: /* the size of the volume: name */
        {
            struct statvfs vfs;
            const char *share = getenv("PIXP_VMW_SHARE");
            if (!share || statvfs(share, &vfs) != 0) {
                status = 1;
            } else {
                put64(out + 8, (uint64_t)vfs.f_bavail * vfs.f_frsize);
                put64(out + 16, (uint64_t)vfs.f_blocks * vfs.f_frsize);
                length = 24;
            }
        }
        break;
    default:
        status = 7;
        break;
    }
    put32(out + 4, status);
    if (getenv("PIXP_VMW_DEBUG")) {
        fprintf(stderr, "pixp-vmw: hgfs op %u, %u bytes: status %u, answer %u bytes (word at 8: %x, at 12: %x)\n", op, size,
                status, status ? 8 : length, size >= 12 ? get32(in + 8) : 0, size >= 16 ? get32(in + 12) : 0);
    }
    return status ? 8 : length;
}

/* A message of the guest is whole: the answer to it, if the channel answers. */
static void vmw_message(VmwChannel *c)
{
    c->out_ready = false;
    c->out_sent = 0;
    if (c->protocol == 0x49435052) {
        /* a command of the guest */
        c->out[0] = '1';
        c->out[1] = ' ';
        c->out_size = 2;
        if (c->in_size >= 10 && c->in[0] == 'f' && c->in[1] == ' ') {
            c->out_size = 2 + hgfs_request(c->in + 2, c->in_size - 2, c->out + 2);
        }
        c->out_ready = true;
    } else {
        /* the guest answered a request of the host, or asks for one: the next of the script */
        const char *next = NULL;
        static char size[64];
        if (c->step == 0) {
            next = "reset";
        } else if (c->step == 1) {
            next = "Capabilities_Register";
        } else if (c->step == 2 && getenv("PIXP_VMW_SIZE")) {
            snprintf(size, sizeof(size), "Resolution_Set %s", getenv("PIXP_VMW_SIZE"));
            next = size;
        }
        if (next) {
            c->step++;
            c->out_size = strlen(next);
            memcpy(c->out, next, c->out_size);
            c->out_ready = true;
        }
    }
}

uint64_t pixp_vmw_call(CPUARMState *env);

uint64_t pixp_vmw_call(CPUARMState *env)
{
    uint32_t eax = env->xregs[0], ebx = env->xregs[1], ecx = env->xregs[2], edx = env->xregs[3];
    uint32_t command = ecx & 0xffff, kind = ecx >> 16, number = edx >> 16;
    VmwChannel *c;

    static time_t start;

    if (enabled < 0) {
        enabled = getenv("PIXP_VMW") != NULL;
        start = time(NULL) + (getenv("PIXP_VMW_AFTER") ? atoi(getenv("PIXP_VMW_AFTER")) : 0);
    }
    if (!enabled || time(NULL) < start || (env->xregs[7] >> 32) != 0x86 || eax != VMW_MAGIC) {
        return 0;
    }

    switch (command) {
    case 10: /* version */
        env->xregs[0] = 6;
        env->xregs[1] = VMW_MAGIC;
        env->xregs[2] = 4;
        break;
    case 23: /* time */
        {
            struct timeval now;
            gettimeofday(&now, NULL);
            env->xregs[0] = (uint32_t)now.tv_sec;
            env->xregs[1] = now.tv_usec;
            env->xregs[2] = 1000000;
        }
        break;
    case 6: /* length of the host's clipboard text: none */
        env->xregs[0] = 0xffffffffu;
        break;
    case 7:
    case 8:
    case 9:
        env->xregs[0] = 0;
        break;
    case 30: /* a message channel */
        env->xregs[2] = 0;
        if (kind == 0) {
            for (number = 0; number < VMW_CHANNELS && channels[number].open; number++) {
            }
            if (number == VMW_CHANNELS) {
                break;
            }
            c = &channels[number];
            memset(c, 0, sizeof(*c));
            c->open = true;
            c->protocol = ebx & 0x7fffffff;
            env->xregs[3] = number << 16;
            env->xregs[4] = 0x1234;
            env->xregs[5] = 0x5678;
            env->xregs[2] = 1 << 16;
            break;
        }
        if (number >= VMW_CHANNELS || !channels[number].open) {
            break;
        }
        c = &channels[number];
        switch (kind) {
        case 1: /* the size of a message of the guest */
            c->in_size = ebx < VMW_MESSAGE ? ebx : 0;
            c->in_have = 0;
            if (c->in_size == 0) {
                vmw_message(c);
            }
            env->xregs[2] = 1 << 16;
            break;
        case 2: /* four bytes of it */
            if (c->in_have < c->in_size) {
                memcpy(c->in + c->in_have, &ebx, 4);
                c->in_have += 4;
                if (c->in_have >= c->in_size) {
                    vmw_message(c);
                }
            }
            env->xregs[2] = 1 << 16;
            break;
        case 3: /* is there a message for the guest, and how long */
            if (c->out_ready) {
                env->xregs[1] = c->out_size;
                env->xregs[2] = 3 << 16;
                env->xregs[3] = 1 << 16;
            } else {
                env->xregs[2] = 1 << 16;
            }
            break;
        case 4: /* four bytes of it */
            {
                uint32_t word = 0;
                if (c->out_sent < c->out_size) {
                    memcpy(&word, c->out + c->out_sent,
                           c->out_size - c->out_sent < 4 ? c->out_size - c->out_sent : 4);
                    c->out_sent += 4;
                }
                env->xregs[1] = word;
                env->xregs[2] = 1 << 16;
                env->xregs[3] = 2 << 16;
            }
            break;
        case 5: /* taken */
            c->out_ready = false;
            env->xregs[2] = 1 << 16;
            break;
        case 6:
            c->open = false;
            env->xregs[2] = 1 << 16;
            break;
        }
        break;
    default:
        break;
    }
    return 0;
}
