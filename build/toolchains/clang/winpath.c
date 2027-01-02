// winpath.c: file names as Windows has them, for the Linux programs of LLVM: a name that is not there is looked
// for whatever its case, "\" parts a path, and a directory that is not there may be left again by "..". Loaded
// under clang, lld and the others (LD_PRELOAD, wrap.sh):
// the headers of the tree are included by names in any case, and build as they are under Wine.
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

// The names of each directory asked for, read once a process (what the process itself writes it finds by its name).
struct dir { struct dir *next; char *path, **name; size_t count; };
static struct dir *cache[4096];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static int cmp(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }
static int key(const void *a, const void *b) { return strcasecmp(a, *(char *const *)b); }

static struct dir *names(const char *path)
{
    unsigned h = 5381; const char *p; struct dir *d; DIR *s; struct dirent *e; size_t room = 0;
    for (p = path; *p; p++) h = h * 33 + (unsigned char)*p;
    h &= 4095;
    for (d = cache[h]; d; d = d->next) if (!strcmp(d->path, path)) return d;
    d = calloc(1, sizeof *d); d->path = strdup(path);
    if ((s = opendir(*path ? path : ".")) != NULL) {
        while ((e = readdir(s)) != NULL) {
            if (d->count == room) d->name = realloc(d->name, (room = room ? room * 2 : 64) * sizeof(char *));
            d->name[d->count++] = strdup(e->d_name);
        }
        closedir(s);
        qsort(d->name, d->count, sizeof(char *), cmp);
    }
    d->next = cache[h]; cache[h] = d;
    return d;
}

// The name there is for a name: 1 when there is one (in out) other than the name given.
static int find(const char *in, char *out)
{
    char part[NAME_MAX + 1]; const char *p = in, *q; size_t n = 0, l; int changed = 0; struct stat st;
    if (strlen(in) >= PATH_MAX - 1) return 0;
    if (*p == '/' || *p == '\\') { out[n++] = '/'; while (*p == '/' || *p == '\\') p++; }
    out[n] = 0;
    while (*p) {
        for (q = p; *q && *q != '/' && *q != '\\'; q++) ;
        l = q - p; if (l > NAME_MAX) return 0;
        memcpy(part, p, l); part[l] = 0;
        memcpy(out + n, part, l + 1);
        if (fstatat(AT_FDCWD, out, &st, AT_SYMLINK_NOFOLLOW) != 0) {
            struct dir *d; char **m; char at = out[n]; out[n] = 0;
            d = names(out); out[n] = at;
            if (!d->count || !(m = bsearch(part, d->name, d->count, sizeof(char *), key))) {
                // Windows takes "missing\.." out of a name before it looks: dnslib\riscv64\..\..\resolver
                const char *r = q; while (*r == '/' || *r == '\\') r++;
                if (r == q || r[0] != '.' || r[1] != '.' || r[2] && r[2] != '/' && r[2] != '\\') return 0;
                for (p = r + 2; *p == '/' || *p == '\\'; p++) ;
                out[n] = 0; changed = 1; continue;
            }
            while (m > d->name && !strcasecmp(m[-1], part)) m--;      // the same one each time
            strcpy(out + n, *m); changed = 1;
        }
        n += l;
        if (*q) { if (*q == '\\') changed = 1; while (*q == '/' || *q == '\\') q++; if (*q) out[n++] = '/'; out[n] = 0; }
        p = q;
    }
    return changed || strcmp(in, out);
}
static int other(const char *in, char *out)
{
    int e = errno, r;
    if (!in || e != ENOENT && e != ENOTDIR) return 0;
    pthread_mutex_lock(&lock); r = find(in, out); pthread_mutex_unlock(&lock);
    errno = e; return r;
}

#define REAL(ret, name, ...) static ret (*real)(__VA_ARGS__); if (!real) real = dlsym(RTLD_NEXT, #name)
#define MODE mode_t m = 0; if (f & (O_CREAT | O_TMPFILE)) { va_list a; va_start(a, f); m = va_arg(a, int); va_end(a); }
#define OPEN(name) int name(const char *p, int f, ...) { char o[PATH_MAX]; MODE REAL(int, name, const char *, int, ...); \
    int r = real(p, f, m); return r < 0 && !(f & O_CREAT) && other(p, o) ? real(o, f, m) : r; }
#define OPENAT(name) int name(int d, const char *p, int f, ...) { char o[PATH_MAX]; MODE REAL(int, name, int, const char *, int, ...); \
    int r = real(d, p, f, m); return r < 0 && !(f & O_CREAT) && d == AT_FDCWD && other(p, o) ? real(d, o, f, m) : r; }
OPEN(open) OPEN(open64) OPENAT(openat) OPENAT(openat64)
#define STAT(name, type) int name(const char *p, type *s) { char o[PATH_MAX]; REAL(int, name, const char *, type *); \
    int r = real(p, s); return r < 0 && other(p, o) ? real(o, s) : r; }
STAT(stat, struct stat) STAT(stat64, struct stat64) STAT(lstat, struct stat) STAT(lstat64, struct stat64)
int access(const char *p, int k) { char o[PATH_MAX]; REAL(int, access, const char *, int); int r = real(p, k); return r < 0 && other(p, o) ? real(o, k) : r; }
