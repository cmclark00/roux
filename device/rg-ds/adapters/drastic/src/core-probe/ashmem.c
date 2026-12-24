// Linux backing for the legacy Android ashmem requests made by this core.
#include <errno.h>
#include <fcntl.h>
#include <linux/memfd.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>

static const char region_name[] = "dijonds-ashmem";

int open(const char *path, int flags, ...) {
    if (strcmp(path, "dev/ashmem") == 0 || strcmp(path, "/dev/ashmem") == 0)
        return syscall(SYS_memfd_create, region_name, MFD_CLOEXEC);
    mode_t mode = 0;
    if ((flags & O_CREAT) || (flags & O_TMPFILE) == O_TMPFILE) {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, int);
        va_end(ap);
    }
    return syscall(SYS_openat, AT_FDCWD, path, flags, mode);
}

static int is_region(int fd) {
    char path[64], name[96];
    snprintf(path, sizeof(path), "/proc/self/fd/%d", fd);
    ssize_t n = readlink(path, name, sizeof(name)-1);
    if (n < 0) return 0;
    name[n] = 0;
    return strcmp(name, "/memfd:dijonds-ashmem (deleted)") == 0;
}

// Bionic arm64 passes the optional ioctl argument in x2. Use the fixed syscall
// ABI here so no-argument calls can pass through without a variadic read.
int dijon_ioctl(int fd, unsigned request, uintptr_t argument) __asm__("ioctl");
int dijon_ioctl(int fd, unsigned request, uintptr_t argument) {
    if (_IOC_TYPE(request) == 0x77 && is_region(fd)) {
        if (request == _IOW(0x77, 1, char[256])) return 0;
        if (request == _IOW(0x77, 3, size_t)) return ftruncate(fd, (off_t)argument);
        errno = ENOTTY;
        return -1;
    }
    return syscall(SYS_ioctl, fd, request, argument);
}
