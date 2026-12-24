#!/usr/bin/env bash
# Generate the kit only from a regular image file. Never open a block device.
set -euo pipefail
if (( $# != 3 )); then
    echo "Usage: $0 ROCKNIX.img STATIC-AARCH64-BUSYBOX BOOTLOGO.bmp" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
device=$(dirname "$here")
root=$(realpath "$device/../..")
stock=$(realpath "$1")
busybox=$(realpath "$2")
logo=$(realpath "$3")
[[ -f $stock && -f $busybox && -f $logo ]]
file "$busybox" | grep -Eq 'ARM aarch64.*statically linked'
mkdir -p "$root/workspace"
tmp=$(mktemp -d "$root/workspace/boot.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
cd "$tmp"
mkdir package
cp -R "$here/initrd" rgds-boot
cp "$here/extlinux.conf" package/
cp "$logo" package/bootlogo.bmp
install -m755 "$busybox" rgds-boot/busybox
"${RGDS_CC:-aarch64-linux-gnu-gcc}" -static -Os -s -Wall -Werror "$here/splash.c" -o rgds-boot/splash
for script in "$here"/initrd/*; do sh -n "$script"; done
find rgds-boot -exec touch -h -d @0 {} +
find rgds-boot -print | LC_ALL=C sort | cpio --reproducible -o -H newc --owner=0:0 >package/rgds-boot.cpio

# The first 34 sectors belong to the GPT. Keep the original RK3568 loader.
dd if="$stock" of=loader bs=512 skip=34 count=$((32768-34)) status=none
mcopy -i "$stock@@16777216" ::/KERNEL package/Image
mcopy -i "$stock@@16777216" ::/device_trees/rk3568-anbernic-rg-ds.dtb package/rgds.dtb
sha256sum -c <<'SUMS'
08c1de3f86943f9b1caaa49d7108a8e3122a916200b3e1e37ab2bdd68eb7fe67  loader
cfc3cf8694866f5e521f4f0c0edb9332da958b32194edf114f81f28d305c3c6a  package/Image
3edcbc014e562fc84f1beb50c0888240e07e7c643ef44f140ff3d86f84a758e7  package/rgds.dtb
SUMS
rootid=$(sed -n 's/^  APPEND root=PARTUUID=\([^ ]*\) .*/\1/p' package/extlinux.conf)
[[ $rootid == 94f696c3-0b01-42f9-901d-9e28ab45dcef ]]
truncate -s 96M template.img
sgdisk -o -n 1:32768:+64M -t 1:0700 -c 1:BOOT -A 1:set:2 \
    -n 2:163840:+8M -t 2:8300 -c 2:ROOTFS -u "2:$rootid" \
    -n 3:180224:+4M -t 3:0700 -c 3:ROMS template.img >/dev/null
dd if=loader of=template.img bs=512 seek=34 conv=notrunc status=none
truncate -s 64M boot.fat
mformat -i boot.fat -F -v BOOT ::
mmd -i boot.fat ::/extlinux
dd if=boot.fat of=template.img bs=1M seek=16 conv=notrunc status=none
python3 "$root/lib/image/basekit.py" split template.img base ROOTFS
(cd package && sha256sum Image extlinux.conf rgds.dtb rgds-boot.cpio bootlogo.bmp > SHA256SUMS)
# Roux populates the empty FAT filesystem via DEVICE_BOOT_FILES.
mkdir -p "$device/base" "$device/files/package"
cp base/* "$device/base/"
cp package/* "$device/files/package/"
