#!/bin/bash
set -euo pipefail
if (( $# != 2 )); then
    echo "Usage: $0 OUTPUT-DIRECTORY ROCKNIX-SYSTEM.sqfs" >&2
    exit 2
fi
device=$(realpath "$1")
system=$(realpath "$2")
expected=0b693172efbb3bbf3ce25f77b79b649206156b647cf1d5340f2a073bdf45c5d3
printf '%s  %s\n' "$expected" "$system" | sha256sum -c -
src=usr/lib/kernel-overlays/base/lib/modules
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
unsquashfs -no-progress -no-xattrs -processors 2 -d "$work/files" "$system" "$src"
modules="$work/files/$src/7.2.11"
test -s "$modules/modules.dep"
test -s "$modules/kernel/drivers/gpu/drm/panfrost/panfrost.ko"
mkdir -p "$device/kernel-modules"
cp -a "$modules" "$device/kernel-modules/"
