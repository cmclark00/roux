#!/bin/bash
# Run both packaged ARM64 executables together, isolating saves and account state.
set -euo pipefail
[[ $# == 4 ]] || { echo "Usage: $0 SDK ROOTFS BINARIES HOMEBREW.nds" >&2; exit 2; }
out=$(realpath "$1")
export BINARIES=$(realpath "$3")
rom=$(realpath "$4")
here=$(cd "$(dirname "$0")" && pwd)
sys="$out/sysroot"
export ROOTFS=$(realpath "$2")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
"$out/toolchain/bin/aarch64-roux-linux-gnu-gcc" --sysroot="$sys" -I"$sys/usr/include/SDL2" \
    -Wall -Wextra -fPIC -shared "$here/nano-roux.c" -ldl -o "$work/displays.so"
export DATA="$work/data" DIJON_RA_VOLATILE=1 DIJON_SESSION="$work/adapter"
export SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy
cp -r "$ROOTFS/usr/lib/dijonds/data" "$DATA"
cat >"$DIJON_SESSION" <<'LAUNCH'
#!/bin/bash
set -eu
cd "$DATA"
bundle="$ROOTFS/usr/lib/dijonds"
exec qemu-aarch64 -cpu cortex-a55 -L "$ROOTFS" -E LD_LIBRARY_PATH=/usr/lib/dijonds/runtime \
    "$BINARIES/probe" "$bundle/core" "$DATA" "$1" --live "$2" "$3" "$4"
LAUNCH
chmod +x "$DIJON_SESSION"
timeout -k 2 60 qemu-aarch64 -cpu cortex-a55 -L "$ROOTFS" -E LD_PRELOAD="$work/displays.so" \
    "$BINARIES/gamma-rgds" "$rom" >"$work/test.log" 2>&1 ||
    { tail -15 "$work/test.log"; exit 1; }
grep -F 'Nano ARM64 preview passed' "$work/test.log"
python3 - "$DATA/nano-v2.bin" <<'PY'
import sys
from pathlib import Path
settings=Path(sys.argv[1]).read_bytes()
assert len(settings)==48 and settings[5]==3 and settings[46:]==bytes([1,1]),settings
print("PASS packaged Nano host, bridge, Scale2x, internal 2x selection and popup mode")
PY
