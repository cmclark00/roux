#!/usr/bin/env bash
# Exercise packaged binaries and the two emulators' different SDL conventions.
set -euo pipefail
if (( $# < 3 || $# > 4 )); then
    echo "Usage: $0 SDK ROOTFS TEST.nds [DSPERATE]" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
sdk=$(realpath "$1")
root=$(realpath "$2")
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
muos=$root/opt/muos
launch=$muos/script/launch
mapdir=$muos/device/control
if [[ -d $muos/rgds-control ]]; then mapdir=$muos/rgds-control; fi
"$sdk/toolchain/bin/aarch64-roux-linux-gnu-gcc" --sysroot="$sdk/sysroot" \
    -I"$sdk/sysroot/usr/include/SDL2" -Wall "$here/pad-test.c" -lSDL2 -o "$temp/pad"
for name in gamma-rgds dsperate; do
    mode=retro
    positional=0
    if [[ $name == dsperate ]]; then mode=modern; positional=1; fi
    row=$(sed -n "s/^SDL_GAMECONTROLLERCONFIG='\\(.*\\)'/\\1/p" "$launch/ext-$name.sh")
    grep -Fxq "$row" "$mapdir/gamecontrollerdb/$mode.txt"
    qemu-aarch64 -cpu cortex-a55 -L "$root" "$temp/pad" "$row" "$positional"
done
grep -q '^input_player1_l3_btn = "11"' "$mapdir/retroarch.device.cfg"
grep -q '^input_player1_r3_btn = "12"' "$mapdir/retroarch.device.cfg"
grep -A20 '^\[muOS-Keys\]' "$mapdir/Default-InputAutoCfg.ini" | grep -Fxq 'Start = button(9)'
test -s "$root/lib/firmware/rtw88/rtw8821c_fw.bin"
test -s "$root/usr/share/alsa/ucm2/conf.d/simple-card/rk817_ext.conf"
test ! -e "$root/usr/share/rgds/nano105.tgz"
python3 - "$muos/share/info/manifest/core/Nintendo/Nintendo DS.json" <<'PY'
import json
import sys
from pathlib import Path
ds = json.loads(Path(sys.argv[1]).read_text())
assert ds["default"] == "gamma-rgds"
assert ds["external"]["dsperate"]["core"] == "ext-dsperate"
assert "melonds-nano" not in ds["external"]
PY
"$here/dsperate.sh" "$@"
