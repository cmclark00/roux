#!/usr/bin/env bash
# Prepare local files before invoking Roux. Never stage a flashed card as input.
set -euo pipefail
if (( $# != 5 )); then
    echo "Usage: $0 WORKSPACE STOCK.img SYSTEM.sqfs STATIC-AARCH64-BUSYBOX INTERNAL" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
files=$here/../../packages/files/rgds-board
kit=$(realpath "$1")/rgds
mkdir -p "$kit"
logo=$5/share/bootlogo/640x480/bootlogo.bmp
printf '%s  %s\n' 2126c8e23898ca27d0c7ce17454aedd69f6a8aafd5ae515f29394fd9b5b34bff "$logo" | sha256sum -c -
"$here/boot/prepare.sh" "$2" "$4" "$logo"
bash "$files/stage-modules.sh" "$kit" "$3"
python3 "$files/stage-graphics.py" "$(realpath "$here/../..")" "$3"
bash "$files/stage-audio.sh" "$3" "$5/script/init/S80pipewire.sh" "$kit/audio"
