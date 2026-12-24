#!/usr/bin/env bash
# Work on a pinned snapshot. Do not patch the contributor's own checkout.
set -euo pipefail
kit=$1
out=$2
jobs=$3
rev=6e87946d10732cd6d56b6399bdf4d53029086b42
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out/source"
git -C "$kit/DSperate" archive "$rev" | tar -x -C "$out/source"
patch -d "$out/source" -p1 <"$here/rgds-startup.patch"
sys=$kit/sysroot
tc=$kit/toolchain/bin/aarch64-roux-linux-gnu
unset CFLAGS CXXFLAGS CPPFLAGS LDFLAGS CC CXX AR LD CMAKE_TOOLCHAIN_FILE
export PKG_CONFIG_SYSROOT_DIR="$sys" PKG_CONFIG_LIBDIR="$sys/usr/lib/pkgconfig:$sys/usr/share/pkgconfig" PKG_CONFIG_PATH=
cmake -S "$out/source" -B "$out/build" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
    -DCMAKE_SYSROOT="$sys" -DCMAKE_FIND_ROOT_PATH="$sys" \
    -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
    -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY -DCMAKE_C_COMPILER="$tc-gcc" \
    -DCMAKE_CXX_COMPILER="$tc-g++" -DDSPERATE_TUNE=-mtune=cortex-a55 \
    -DDSPERATE_TESTS=OFF -DDSPERATE_WAYLAND=OFF -DDSPERATE_CHEEVOS=ON \
    -DDSPERATE_SDL=ON -DDSPERATE_HEADLESS=ON -DDSPERATE_JIT=ON \
    -DDSPERATE_NEON=ON -DDSPERATE_NET=ON
cmake --build "$out/build" --parallel "$jobs"
