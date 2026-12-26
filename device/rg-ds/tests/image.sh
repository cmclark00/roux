#!/usr/bin/env bash
# Inspect only a trusted, locally built raw image. Never use a physical drive.
set -euo pipefail
[[ $# == 2 && -f $1 && $2 =~ ^rgds-(full|gamma)$ ]] || {
    echo "Usage: sudo $0 IMAGE.img rgds-full|rgds-gamma" >&2
    exit 2
}
image=$(realpath "$1")
device=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
root=$work/root
loop=
cleanup() {
    if mountpoint -q "$root"; then umount "$root" || return 1; fi
    if [[ -n $loop ]]; then losetup -d "$loop"; fi
    rm -rf -- "$work"
}
trap cleanup EXIT
mkdir "$root"
sgdisk -v "$image" | grep 'No problems found'
read -r boot offset size uuid < <(sfdisk -J "$image" | python3 -c '
import json, sys
table = json.load(sys.stdin)["partitiontable"]
a, b, c = table["partitions"]
assert table["label"] == "gpt" and a["name"] == "BOOT" and b["name"] == "ROOTFS"
sector = table["sectorsize"]
print(a["start"]*sector, b["start"]*sector, b["size"]*sector, b["uuid"].lower())
')
for file in Image rgds.dtb rgds-boot.cpio bootlogo.bmp extlinux/extlinux.conf; do
    mtype -i "$image@@$boot" "::/$file" | cmp - "$device/files/package/${file##*/}"
done
grep -Fq "root=PARTUUID=$uuid " "$device/files/package/extlinux.conf"
loop=$(losetup --find --show --read-only --offset "$offset" --sizelimit "$size" "$image")
e2fsck -fn "$loop"
mount -o ro,noload,nosuid,nodev,noexec "$loop" "$root"
# Exercise the actual handoff rule with the image's inittab before flashing.
kit=$device/files/package/rgds-boot.cpio
for script in init prepare-inittab; do
    cpio --quiet -i --to-stdout "rgds-boot/$script" <"$kit" | cmp - "$device/boot/initrd/$script"
done
sh "$device/boot/initrd/prepare-inittab" <"$root/etc/inittab" >"$work/inittab"
[[ $(grep -Fxc '::sysinit:/bin/sh /dev/rgds-boot/sysinit' "$work/inittab") == 1 ]]
if grep -Fq 'devtmpfs devtmpfs /dev' "$work/inittab"; then exit 1; fi
test -f "$root/opt/muos/script/init/sysinit"
opt=$root/opt/muos
[[ $(cat "$opt/device/config/board/name") == rg-ds ]]
[[ $(cat "$opt/config/settings/general/brightness") == 204 ]]
[[ $(cat "$opt/config/settings/advanced/audio_ready") == 0 ]]
[[ $(cat "$opt/device/config/network/module") == rtw88_8821cs ]]
test -s "$root/lib/firmware/rtw88/rtw8821c_fw.bin"
test -s "$root/usr/share/alsa/ucm2/conf.d/simple-card/rk817_ext.conf"
test -n "$(find "$root/lib/modules" -name rtw88_8821cs.ko -print -quit)"
grep -aq 'rgds-panel' "$opt/frontend/lib/libmuxcom.so"
grep -Fq 'input_player1_l3_btn = "11"' "$opt/device/control/retroarch.device.cfg"
grep -Fq 'input_player1_r3_btn = "12"' "$opt/device/control/retroarch.device.cfg"
test -s "$root/usr/bin/dsperate"
test ! -e "$root/usr/share/rgds/nano105.tgz"
if [[ $2 == rgds-gamma ]]; then
    test -s "$root/usr/bin/gamma-rgds"
    test -s "$root/usr/lib/dijonds/probe"
else
    test ! -e "$root/usr/bin/gamma-rgds"
    test ! -e "$root/usr/lib/dijonds"
fi
unzip -tq "$opt/share/archive/muos.init.zip"
echo "PASS $2 boot files, partition, installed controls, hardware and first-run archive"
