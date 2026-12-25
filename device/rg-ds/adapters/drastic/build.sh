#!/usr/bin/env bash
# Build the Android adapter. External cores and JNI sources stay local.
set -euo pipefail
if (( $# != 3 )); then
    echo "Usage: $0 FAKEJNI-SOURCE RCHEEVOS-CHECKOUT OUTPUT" >&2
    exit 2
fi
jni=$(realpath "$1")
rc=$(realpath "$2")
out=$(realpath -m "$3")
here=$(cd "$(dirname "$0")" && pwd)
src="$here/src/core-probe"
tc=${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to the r27d NDK}/toolchains/llvm/prebuilt/linux-x86_64
flags=(--target=aarch64-linux-android27 --sysroot="$tc/sysroot" -O2 -ffunction-sections -fdata-sections)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
git -C "$rc" archive 1376722fa59c223a7e7e79edc978e1c5fb6f74aa | tar -x
mkdir fakejni obj
cp "$jni"/FakeJNI.{h,cpp} fakejni/
patch -s -d fakejni -p1 < "$src/shared-arrays.patch"
for f in src/{api,client,runtime,hash,util}/*.c "$src"/{ashmem,silent-audio,output-audio}.c; do
    obj=obj/$(basename "$f" .c).o
    "$tc/bin/clang" "${flags[@]}" -Iinclude -c "$f" -o "$obj"
done
"$tc/bin/clang++" "${flags[@]}" -std=c++17 -DDIJON_NANO -static-libstdc++ -I"$src" -Ifakejni -Iinclude \
    "$src/main.cpp" fakejni/FakeJNI.cpp obj/*.o -lOpenSLES -ldl -Wl,--gc-sections -Wl,-s \
    -Wl,--export-dynamic-symbol=open,--export-dynamic-symbol=ioctl,--export-dynamic-symbol=slCreateEngine \
    -Wl,--dynamic-linker=/usr/lib/dijonds/runtime/linker64 -o probe
mkdir -p "$out"
install -m755 probe "$out/"
install -m644 LICENSE "$out/LICENSE-rcheevos"
