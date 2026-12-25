#!/bin/bash
# Exercise DSperate on two emulated panels with isolated data and a local ROM.
set -euo pipefail
[[ $# -ge 3 && $# -le 4 ]] || { echo "Usage: $0 AARCH64_OUTPUT ROOTFS ROM [PLAYER]"; exit 2; }
out=$(realpath "$1")
here=$(cd "$(dirname "$0")" && pwd)
sys=$out/platform/rgds/sysroot/dsperate
root=$(realpath "$2")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export HOME="$work" XDG_CACHE_HOME="$work/cache" XDG_CONFIG_HOME="$work/config"
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software
cc="$out/toolchain/bin/aarch64-roux-linux-gnu-gcc"
"$cc" --sysroot="$sys" -I"$sys/usr/include/SDL2" -Wall -Wextra -fPIC -shared \
    "$here/dsperate-roux.c" -ldl -o "$work/displays.so"
# Run the launcher itself. Only redirect device paths and replace muOS's
# variable service. The launcher must pass the actual video flags to the player.
export root work PLAYER="${4:-$root/usr/bin/dsperate}" FRAMES="${FRAMES:-30}"
launcher=${LAUNCHER:-$root/opt/muos/script/launch/ext-dsperate.sh}
mkdir -p "$work/mmc/MUOS/log"
cp "$3" "$work/test game.nds"
cat >"$work/launch.sh" <<'ENV'
FILE=$3
GET_VAR() { echo 'rgds,muOS-Keys,a:b2,b:b3,x:b4,y:b5,guide:b12,'; }
SET_VAR() { test "$3" = dsperate; }
ENV
sed -e "s|/opt/muos/script/var/launch.sh|$work/launch.sh|g" \
    -e "s|/var/lib/rgds-dsperate|$work/config|g" -e "s|/mnt/mmc|$work/mmc|g" \
    -e "s|/usr/bin/dsperate|$work/player|g" "$launcher" >"$work/launcher"
cat >"$work/player" <<'PLAYER'
#!/bin/bash
set -eu
[[ $DS_DUAL_SCREENS == upper=1,lower=0 && $DS_REN_THREAD == 0 ]]
[[ $SDL_GAMECONTROLLERCONFIG == *a:b1,b:b0,x:b3,y:b2,*start:b9,guide:b10,leftstick:b11,rightstick:b12,* ]]
[[ $* == *'--dual-window --fullscreen --sink renderer --no-vsync'* ]]
[[ $SDL_AUDIODRIVER == alsa && $AUDIODEV == pipewire && $DS_AUDIO_SDL == 1 ]]
if [[ -e $work/stall-audio && $* != *'--no-audio --no-mic'* ]]; then
    echo 'rgds: audio open' >&2
    exec sleep 90
fi
if [[ ${CHECK_PIPEWIRE:-0} != 1 ]]; then export SDL_AUDIODRIVER=dummy; fi
exec qemu-aarch64 -cpu cortex-a55 -L "$root" -E LD_PRELOAD="$work/displays.so" \
    "$PLAYER" "$@" --frames "$FRAMES" 2> >(tee "$work/log" >&2)
PLAYER
chmod +x "$work/player"
report="$work/mmc/MUOS/log/DSperate.txt"
timeout -k 3 120 dash "$work/launcher" Game ext-dsperate "$work/test game.nds" ||
    { tail -16 "$work/log" "$report"; exit 1; }
test -f "$work/config/dsperate/dsperate.ini"
grep -q '^startup: since boot' "$report"
grep -q '^Exit 0$' "$report"
grep -q '^rgds: audio ready' "$report" || { grep -E '^audio:|^ALSA lib' "$work/log" |head -10; exit 1; }
if [[ ${CHECK_PIPEWIRE:-0} == 1 ]]; then grep '^audio: alsa driver,' "$report"; fi
grep -q '^rgds: controllers' "$report"
grep -E 'startup:|DSperate panel|video:' "$work/log"
grep -q 'DSperate panel 0 rendered' "$work/log"
grep -q 'DSperate panel 1 rendered' "$work/log"
echo 'PASS packaged DSperate on two simulated displays'
if [[ ${CHECK_STALL:-0} == 1 ]]; then
    touch "$work/stall-audio"
    FRAMES=30 timeout -k 2 45 dash "$work/launcher" Game ext-dsperate "$work/test game.nds"
    grep -q '^Audio startup stalled' "$report"
    grep -q '^rgds: audio off' "$report"
    grep -q '^startup: since boot' "$report"
    grep -q '^Exit 0$' "$report"
    echo 'PASS audio stall retried once without sound and rendered a frame'
    echo '# preserve this' >>"$work/config/dsperate/dsperate.ini"
    printf '#!/bin/sh\nexec sleep 90\n' >"$work/player"
    rc=0
    timeout -k 2 40 dash "$work/launcher" Game ext-dsperate "$work/test game.nds" || rc=$?
    [[ $rc == 143 || $rc == 137 ]]
    grep -q '^No first frame in 30 seconds' "$report"
    grep -q '^# preserve this' "$work/config/dsperate/dsperate.ini"
    echo 'PASS stalled startup terminated and settings preserved'
fi
