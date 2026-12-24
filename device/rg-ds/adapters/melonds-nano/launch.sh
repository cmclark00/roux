#!/bin/sh
umask 077
. /opt/muos/script/var/launch.sh
set -eu
root=/mnt/mmc/MUOS
report=$root/log/melonDS-Nano.txt
mkdir -p "$root/log"
exec >"$report" 2>&1
echo 'RG DS melonDS-Nano 1.0.5 test 1'
[ -r "$FILE" ] || { echo 'Game unavailable'; exit 1; }
SET_VAR system foreground_process melonds-nano
unset LD_PRELOAD
bundle=/usr/share/rgds/nano105.tgz
[ -f "$bundle" ] || bundle="$root/rgds/nano105.tgz"
tmp=$(mktemp -d /run/rgds-nano.XXXXXX)
cleanup(){
    trap - EXIT INT TERM HUP
    for child in "${watch:-}" "${player:-}" "${sink:-}"; do
        if [ -n "$child" ]; then kill "$child" 2>/dev/null || :; fi
    done
    if [ -L /system/etc/melonds-nano ] && [ "$(readlink /system/etc/melonds-nano)" = "$tmp/files/system/etc/melonds-nano" ]; then
        rm /system/etc/melonds-nano
    fi
    rm -rf "$tmp"
}
trap cleanup EXIT
trap 'exit 1' INT TERM HUP
cp "$bundle" "$tmp/pkg"
printf '%s  %s\n' @PACKAGE_HASH@ "$tmp/pkg" | sha256sum -c - || exit 1
tar -xzf "$tmp/pkg" -C "$tmp"
rm "$tmp/pkg"
mkdir -p "$root/save/melonds-nano/states" "$root/cache/melonds-nano"
mkdir -p /data/system /data/local/tmp /system/etc || :
if [ -d /data/system ] && [ ! -e /data/system/melonds-nano ]; then
    ln -s "$root/save/melonds-nano/private" /data/system/melonds-nano || :
fi
mkdir -p "$root/save/melonds-nano/private"
if [ -d /system/etc ] && [ ! -e /system/etc/melonds-nano ]; then
    ln -s "$tmp/files/system/etc/melonds-nano" /system/etc/melonds-nano || :
fi
export XDG_CACHE_HOME="$root/cache/melonds-nano"
export RGDS_PCM="$tmp/pcm"
mkfifo "$RGDS_PCM"
aplay -q -D pipewire -t raw -f S16_LE -r 48000 -c 2 --buffer-time=40000 --period-time=5000 <"$RGDS_PCM" &
sink=$!
# Scope the experimental driver and Android runtime to this one process.
echo 'Starting dual-panel Vulkan at 1x'
LD_LIBRARY_PATH="$tmp" PAN_I_WANT_A_BROKEN_VULKAN_DRIVER=1 \
    "$tmp/linker64" "$tmp/melonds-nano" "$FILE" --scale 1 --allow-smart --no-rt \
    --user-folder "$root/save/melonds-nano" --state-dir "$root/save/melonds-nano/states" &
player=$!
"$tmp/exit-watch" "$player" &
watch=$!
rc=0
wait "$player" || rc=$?
player=
echo "Exit $rc"
exit "$rc"
