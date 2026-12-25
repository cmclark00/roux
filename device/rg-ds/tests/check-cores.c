// Query the frontend API without loading any content or initialising video.
#include <stdbool.h>
#include <stdio.h>
#include <dlfcn.h>

struct system_info {
    const char *name, *version, *extensions;
    bool need_fullpath, block_extract;
};

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    void *core = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!core) {
        fprintf(stderr, "%s: %s\n", argv[1], dlerror());
        return 1;
    }
    unsigned (*version)(void) = dlsym(core, "retro_api_version");
    void (*describe)(struct system_info *) = dlsym(core, "retro_get_system_info");
    if (!version || version() != 1 || !describe || !dlsym(core, "retro_run")) return 1;
    struct system_info info = {0};
    describe(&info);
    if (!info.name || !info.name[0] || !info.extensions || !info.extensions[0]) return 1;
    printf("Libretro API v1  %s  %s\n", info.name, info.version ? info.version : "");
    dlclose(core);
    return 0;
}
