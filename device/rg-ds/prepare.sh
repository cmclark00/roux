#!/usr/bin/env bash
# Prepare local files before invoking Roux. Never stage a flashed card as input.
set -euo pipefail
if (( $# != 4 )); then
    echo "Usage: $0 WORKSPACE STOCK.img SYSTEM.sqfs STATIC-AARCH64-BUSYBOX" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
files=$here/../../packages/files/rgds-runtime
kit=$(realpath "$1")/rgds
muos=$kit/runtime/opt/muos
for path in runtime/usr/bin/gamma-rgds sysroot/usr/include/SDL2/SDL.h \
    toolchain/bin/aarch64-roux-linux-gnu-gcc DSperate/.git; do
    [[ -e $kit/$path ]] || { echo "Missing RG DS input: $kit/$path" >&2; exit 1; }
done
git -C "$kit/DSperate" cat-file -e '6e87946d10732cd6d56b6399bdf4d53029086b42^{commit}'
"$here/boot/prepare.sh" "$2" "$4" "$muos/share/bootlogo/640x480/bootlogo.bmp"
bash "$files/stage-modules.sh" "$kit" "$3"
python3 "$files/stage_wifi.py" "$3" "$kit"
bash "$files/stage-audio.sh" "$3" "$muos/script/init/S80pipewire.sh" "$kit/audio"
