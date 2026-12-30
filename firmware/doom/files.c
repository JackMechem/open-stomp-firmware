/* The files the game asks its C library for: its data where it was sent, and a few small ones in RAM (its settings and the
 * saved games: gone at power-off, like all of it). And the C library's memory: what follows the data. */
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include "doom_abi.h"

#define CALL ((struct doom_call *)DOOM_RAM)
#define FILES 10
#define ROOM  0x2C000u                                     /* a saved game: 176 KB at most */
#define STORE (DOOM_END - FILES * ROOM)
extern char port_wad[];
void port_leave(void);
static struct { char name[40]; uint32_t size; } file[FILES];
static struct { int used, f; uint32_t at; } fd[12];        /* f: -1: the game's data */

void *_sbrk(ptrdiff_t n)
{
    static uint32_t brk;
    if (!brk) brk = (DOOM_WAD + CALL->wad_size + 63u) & ~63u;
    if (n > 0 && (uint32_t)n > STORE - brk) { errno = ENOMEM; return (void *)-1; }
    void *p = (void *)brk;
    brk += (uint32_t)n;
    return p;
}
static const char *plain(const char *n) { while (n[0] == '.' && n[1] == '/') n += 2; return n; }
static int find(const char *n)
{
    n = plain(n);
    for (int i = 0; i < FILES; i++) if (file[i].name[0] && !strcmp(file[i].name, n)) return i;
    return -1;
}
int _open(const char *n, int flags, ...)
{
    int f = -1, k = 0;
    n = plain(n);
    if (strcmp(n, port_wad)) {
        f = find(n);
        if (f < 0) {
            if (!(flags & O_CREAT) || !n[0] || strlen(n) >= sizeof file[0].name) { errno = ENOENT; return -1; }
            for (f = 0; f < FILES && file[f].name[0]; f++) { }
            if (f == FILES) { errno = ENOSPC; return -1; }
            strcpy(file[f].name, n);
            file[f].size = 0;
        }
        if (flags & O_TRUNC) file[f].size = 0;
    }
    while (k < 12 && fd[k].used) k++;
    if (k == 12) { errno = EMFILE; return -1; }
    fd[k].used = 1; fd[k].f = f; fd[k].at = 0;
    return k + 3;
}
#define FD(n) if ((n) < 3 || (n) >= 15 || !fd[(n) - 3].used) { errno = EBADF; return -1; }
static uint32_t size_of(int f) { return f < 0 ? CALL->wad_size : file[f].size; }
int _close(int n) { FD(n) fd[n - 3].used = 0; return 0; }
int _read(int n, char *p, int len)
{
    FD(n)
    int f = fd[n - 3].f;
    uint32_t at = fd[n - 3].at, size = size_of(f), left = at < size ? size - at : 0;
    if ((uint32_t)len > left) len = (int)left;
    memcpy(p, (const char *)(f < 0 ? DOOM_WAD : STORE + (uint32_t)f * ROOM) + at, (size_t)len);
    fd[n - 3].at += (uint32_t)len;
    return len;
}
int _write(int n, const char *p, int len)
{
    if (n == 1 || n == 2) return len;                      /* (the game talks a lot) */
    FD(n)
    int f = fd[n - 3].f;
    uint32_t at = fd[n - 3].at;
    if (f < 0 || at > ROOM || (uint32_t)len > ROOM - at) { errno = ENOSPC; return -1; }
    memcpy((char *)(STORE + (uint32_t)f * ROOM) + at, p, (size_t)len);
    fd[n - 3].at += (uint32_t)len;
    if (fd[n - 3].at > file[f].size) file[f].size = fd[n - 3].at;
    return len;
}
int _lseek(int n, int off, int how)
{
    FD(n)
    uint32_t base = how == 0 ? 0 : how == 1 ? fd[n - 3].at : size_of(fd[n - 3].f);
    return (int)(fd[n - 3].at = base + (uint32_t)off);
}
int _fstat(int n, struct stat *s)
{
    memset(s, 0, sizeof *s);
    if (n < 3) { s->st_mode = S_IFCHR; return 0; }
    FD(n)
    s->st_mode = S_IFREG;
    s->st_size = (off_t)size_of(fd[n - 3].f);
    s->st_blksize = 1024;
    return 0;
}
int _isatty(int n) { return n < 3; }
int _unlink(const char *n)
{
    int f = find(n);
    if (f < 0) { errno = ENOENT; return -1; }
    file[f].name[0] = 0;
    return 0;
}
int rename(const char *from, const char *to)
{
    int f = find(from);
    to = plain(to);
    if (f < 0 || strlen(to) >= sizeof file[0].name) return -1;
    _unlink(to);
    strcpy(file[f].name, to);
    return 0;
}
int mkdir(const char *n, mode_t m) { (void)n; (void)m; return 0; }
int _getpid(void) { return 1; }
int _kill(int p, int s) { (void)p; (void)s; return -1; }
void _exit(int c) { (void)c; port_leave(); for (;;) { } }   /* (Quit Game ends here) */
