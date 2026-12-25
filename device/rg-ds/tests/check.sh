#!/usr/bin/env bash
# Exercise packaged binaries and the two emulators' different SDL conventions.
set -euo pipefail
if (( $# < 3 || $# > 4 )); then
    echo "Usage: $0 AARCH64_OUTPUT ROOTFS TEST.nds [DSPERATE]" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
out=$(realpath "$1")
sys=$out/platform/rgds/sysroot/dsperate
root=$(realpath "$2")
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
muos=$root/opt/muos
launch=$muos/script/launch
mapdir=$muos/device/control
if [[ -d $muos/rgds-control ]]; then mapdir=$muos/rgds-control; fi
"$out/toolchain/bin/aarch64-roux-linux-gnu-gcc" --sysroot="$sys" \
    -I"$sys/usr/include/SDL2" -Wall "$here/pad-test.c" -lSDL2 -o "$temp/pad"
for name in gamma-rgds dsperate; do
    [[ -f $launch/ext-$name.sh || $name == dsperate ]] || continue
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
python3 - "$muos/share/info/manifest/core/Nintendo/Nintendo DS.json" "$root" <<'PY'
import json
import sys
from pathlib import Path
ds = json.loads(Path(sys.argv[1]).read_text())
gamma = (Path(sys.argv[2]) / "usr/bin/gamma-rgds").is_file()
assert ds["default"] == ("gamma-rgds" if gamma else "dsperate")
assert ("gamma-rgds" in ds["external"]) == gamma
assert "melonds" in ds["libretro"]
assert ds["external"]["dsperate"]["core"] == "ext-dsperate"
assert "melonds-nano" not in ds["external"]
PY
"$here/dsperate.sh" "$@"
if [[ -x $root/usr/bin/gamma-rgds ]]; then
    "$here/../adapters/drastic/test.sh" "$1" "$2" "$3"
fi

# Validate the rest of the image without booting commercial software.
qemu=(qemu-aarch64 -cpu cortex-a55 -L "$root")
ra="$muos/share/emulator/retroarch/retroarch-rg"
"${qemu[@]}" "$ra" --version
"${qemu[@]}" "$ra" --features >"$temp/features"
for feature in SDL2 UDEV OpenGLES KMS SSL; do
    grep -E "^[[:space:]]+$feature[[:space:]].*yes$" "$temp/features"
done
"$out/toolchain/bin/aarch64-roux-linux-gnu-gcc" -Wall -Wextra -O2 "$here/check-cores.c" -ldl -o "$temp/check"
for name in gambatte fceumm mgba snes9x picodrive pcsx_rearmed melonds melondsds; do
    "${qemu[@]}" "$temp/check" "$muos/share/core/${name}_libretro.so"
done
