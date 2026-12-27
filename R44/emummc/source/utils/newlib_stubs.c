/*
 * Minimal newlib support for building emummc with a stock aarch64-none-elf
 * toolchain (xPack / Arm GNU). devkitA64's libnx normally provides these.
 */
#if defined(EMUMMC_GNU_TOOLCHAIN)

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>

extern char *fake_heap_start;
extern char *fake_heap_end;

char *fake_heap_start = NULL;
char *fake_heap_end   = NULL;

static char *g_heap_ptr = NULL;

void *_sbrk(ptrdiff_t incr) {
    if (fake_heap_start == NULL || fake_heap_end == NULL) {
        errno = ENOMEM;
        return (void *)-1;
    }
    if (g_heap_ptr == NULL) {
        g_heap_ptr = fake_heap_start;
    }
    uintptr_t cur = (uintptr_t)g_heap_ptr;
    cur = (cur + 7u) & ~(uintptr_t)7u;
    uintptr_t next = cur + (uintptr_t)incr;
    if (next > (uintptr_t)fake_heap_end || next < cur) {
        errno = ENOMEM;
        return (void *)-1;
    }
    g_heap_ptr = (char *)next;
    return (void *)cur;
}

int _close(int fd) { (void)fd; errno = EBADF; return -1; }
int _fstat(int fd, struct stat *st) { (void)fd; (void)st; errno = EBADF; return -1; }
int _isatty(int fd) { (void)fd; return 0; }
int _lseek(int fd, int ptr, int dir) { (void)fd; (void)ptr; (void)dir; errno = EBADF; return -1; }
ssize_t _read(int fd, void *buf, size_t count) { (void)fd; (void)buf; (void)count; errno = EBADF; return -1; }
ssize_t _write(int fd, const void *buf, size_t count) { (void)fd; (void)buf; (void)count; errno = EBADF; return -1; }
int _open(const char *path, int flags, int mode) { (void)path; (void)flags; (void)mode; errno = ENOENT; return -1; }
int _link(const char *oldpath, const char *newpath) { (void)oldpath; (void)newpath; errno = EMLINK; return -1; }
int _unlink(const char *path) { (void)path; errno = ENOENT; return -1; }
int _stat(const char *path, struct stat *st) { (void)path; (void)st; errno = ENOENT; return -1; }
int _kill(int pid, int sig) { (void)pid; (void)sig; errno = EINVAL; return -1; }
int _getpid(void) { return 1; }
int _fork(void) { errno = EAGAIN; return -1; }
int _wait(int *status) { (void)status; errno = ECHILD; return -1; }
int _execve(const char *path, char *const argv[], char *const envp[]) { (void)path; (void)argv; (void)envp; errno = ENOEXEC; return -1; }
void _exit(int status) {
    (void)status;
    for (;;) { }
}

#endif /* EMUMMC_GNU_TOOLCHAIN */

/* Modified for SwitchSD-Boost DDR166 Idle V3 on 2026-12-17. */
