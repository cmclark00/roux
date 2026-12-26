#!/usr/bin/env bash
# Test the packed ARM64 binaries against the actual startup table as a regular user.
set -euo pipefail
cpio_file=$(realpath "$1")
table=$(realpath "$2")
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
cd "$temp"
cpio --quiet -id --no-absolute-filenames <"$cpio_file"
bb=(qemu-aarch64 -cpu cortex-a55 rgds-boot/busybox)
"${bb[@]}" --list >applets
for applet in mount umount switch_root sh tr sleep mkdir cp; do grep -Fxq "$applet" applets; done
"${bb[@]}" sh -n rgds-boot/init
"${bb[@]}" sh rgds-boot/prepare-inittab <"$table" >actual
[[ $(grep -Fxc '::sysinit:/bin/sh /dev/rgds-boot/sysinit' actual) == 1 ]]
if grep -Fq 'devtmpfs devtmpfs /dev' actual; then exit 1; fi
if "${bb[@]}" sh rgds-boot/prepare-inittab <actual >/dev/null; then
    echo 'Unexpected acceptance of an already transformed startup table' >&2
    exit 1
fi
echo "Boot handoff passed for $table"
