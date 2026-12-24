#!/bin/bash
# Run in a separate build directory under Ubuntu with LLVM 21, the local meson venv,
# NDK r27d, unmodified libdrm-2.4.134 source and mesa.tar.xz.
set -euo pipefail
export PATH=$PWD/env/bin:/usr/lib/llvm-21/bin:/usr/bin:/bin
tc=${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to the r27d NDK}/toolchains/llvm/prebuilt/linux-x86_64
layer=android12/fe7545716e4357822cac8ae9cb8b4db5c59c71dd4f04d83d5545b587ac78a4e1
printf '%s  %s\n' "${layer##*/}" "$layer" bce5f7fbebb934373b86c999a064d52fb5065878dc57f287f95346648ec832e9 mesa.tar.xz | sha256sum -c -
mkdir -p runtime
tar xf "$layer" -C runtime --transform='s,.*/,,' \
    system/apex/com.android.runtime/bin/linker64 \
    system/apex/com.android.runtime/lib64/bionic/{libc,libdl,libm}.so system/lib64/libz.so
[[ -d mesa-26.2.4 ]] || tar xf mesa.tar.xz
cat >cross <<EOF
[binaries]
c = ['$tc/bin/clang','--target=aarch64-linux-android27','--sysroot=$tc/sysroot']
cpp = ['$tc/bin/clang++','--target=aarch64-linux-android27','--sysroot=$tc/sysroot']
ar = '/usr/bin/aarch64-linux-gnu-ar'
strip = '/usr/bin/aarch64-linux-gnu-strip'
pkg-config = '/usr/bin/pkg-config'
[host_machine]
system='linux'
cpu_family='aarch64'
cpu='aarch64'
endian='little'
[properties]
needs_exe_wrapper = true
pkg_config_libdir = '$PWD/target/lib/pkgconfig'
[built-in options]
cpp_link_args=['-static-libstdc++','-llog']
c_args=['-march=armv8-a','-mtune=cortex-a55']
cpp_args=['-march=armv8-a','-mtune=cortex-a55']
EOF
meson setup --reconfigure --cross-file cross drm libdrm-2.4.134 --prefix="$PWD/target" \
    --libdir=lib --buildtype=release -Dauto_features=disabled -Ddefault_library=static
ninja -C drm install
printf 'Name: zlib\nDescription: NDK zlib\nVersion: 1.2.13\nLibs: -lz\n' >target/lib/pkgconfig/zlib.pc
# The NDK supplies libc but Linux owns DRM. Use Linux sync_file fences,
# opaque buffers and no Vulkan display WSI. Nano does atomic commits itself.
sed -i 's/^#if defined(__ANDROID__) || defined(ANDROID)/#if defined(ANDROID)/' mesa-26.2.4/include/vulkan/vk_android_native_buffer.h
sed -i 's/^#if DETECT_OS_ANDROID$/#if 0/' mesa-26.2.4/src/util/libsync.h
sed -i 's/^if system_has_kms_drm and not with_platform_android$/if false/' mesa-26.2.4/src/vulkan/{,wsi/}meson.build
common=(-Dauto_features=disabled -Dplatforms=[] -Dgallium-drivers=[] -Dvulkan-drivers=panfrost
    -Dopengl=false -Dglx=disabled -Degl=disabled -Dgbm=disabled -Dgles1=disabled -Dgles2=disabled)
meson setup --reconfigure native mesa-26.2.4 --prefix="$PWD/env" --buildtype=plain \
    "${common[@]}" -Dllvm=enabled -Dshared-llvm=enabled -Dmesa-clc=enabled -Dinstall-mesa-clc=true -Dspirv-tools=enabled
helpers=(src/compiler/clc/mesa_clc src/compiler/spirv/vtn_bindgen2 src/panfrost/clc/panfrost_compile)
ninja -j6 -C native "${helpers[@]}"
for tool in "${helpers[@]}"; do cp "native/$tool" env/bin/; done
meson setup --reconfigure --cross-file cross pan mesa-26.2.4 --prefix="$PWD/target" --libdir=lib --buildtype=release \
    "${common[@]}" -Dmesa-clc=system -Dprecomp-compiler=system -Dllvm=disabled \
    -Dshared-glapi=disabled -Dlibunwind=disabled -Dbuild-tests=false -Dvideo-codecs=[]
ninja -j6 -C pan src/panfrost/vulkan/libvulkan_panfrost.so
aarch64-linux-gnu-strip --strip-unneeded pan/src/panfrost/vulkan/libvulkan_panfrost.so -o runtime/libvulkan_panfrost.so
