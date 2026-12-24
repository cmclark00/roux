#pragma once
#include <cstdio>
#include <linux/memfd.h>
#include <sys/syscall.h>
#include <unistd.h>

// Gamma's JNI adapter uses the platform log header and a newer libc wrapper.
#define ALOGI(...) do { std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); } while (0)
#define ALOGW(...) ALOGI(__VA_ARGS__)
#define ALOGE(...) ALOGI(__VA_ARGS__)
#if __ANDROID_API__ < 30
inline int dijonMemfd(const char* name, unsigned flags) {
    return static_cast<int>(syscall(SYS_memfd_create, name, flags));
}
#define memfd_create dijonMemfd
#endif
