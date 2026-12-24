#!/bin/bash
# Private RG DS build; use the pinned Gamma module without modifying its ELF.
# Run inside the WSL cross-build directory after building the PanVK driver.
set -euo pipefail
src=$(cd "$(dirname "$0")" && pwd)
if (( $# != 2 )); then
    echo "Usage: $0 OUTPUT GAMMA-MODULE.gmod" >&2
    exit 2
fi
out=$(realpath -m "$1")
mkdir -p "$out"
tc=${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to the r27d NDK}/toolchains/llvm/prebuilt/linux-x86_64
cc=("$tc/bin/clang" --target=aarch64-linux-android27 --sysroot="$tc/sysroot" -fPIC -O2)
mod=$(realpath "$2")
printf '%s  %s\n' 3fb27b58e8c7c86a5c7f0ac916e97940bc1282908ab88c106c912a036f7723ea "$mod" | sha256sum -c -
w=$(mktemp -d)
trap 'rm -rf -- "$w"' EXIT
unzip -q "$mod" 'files/system/bin/melonds-nano' 'files/system/etc/*' module.prop module.sig -d "$w"
mv "$w/files/system/bin/melonds-nano" "$w/melonds-nano"
chmod 755 "$w/melonds-nano"
install -m755 runtime/linker64 "$w/"
install -m644 runtime/{libc,libdl,libm,libz,libvulkan_panfrost}.so "$w/"
for lib in log aaudio vulkan; do
    libs=()
    if [[ $lib == vulkan ]]; then libs=(-L"$w" -lvulkan_panfrost); fi
    "${cc[@]}" -shared -Wl,--no-undefined,-soname,lib"$lib".so "$src/$lib.c" "${libs[@]}" -lm -o "$w/lib$lib.so"
done
/usr/bin/aarch64-linux-gnu-gcc -static -Os -s -Wall -Werror "$src/exit.c" -o "$w/exit-watch"
cd "$w"
ulimit -c 0
qemu-aarch64 -cpu cortex-a55 -E LD_LIBRARY_PATH="$w" "$w/linker64" "$w/melonds-nano" --help >usage 2>&1 || :
grep 'usage: melonds-nano' usage
rm usage
tar --sort=name --owner=0 --group=0 --mtime=@0 -cf - . | gzip -n -6 >"$out/nano105.tgz"
sed "s/@PACKAGE_HASH@/$(sha256sum "$out/nano105.tgz" | cut -d' ' -f1)/" "$src/launch.sh" >"$out/ext-melonds-nano.sh"
chmod 755 "$out/ext-melonds-nano.sh"
sha256sum "$out/nano105.tgz"
