#!/bin/bash
# Use only the RK817 external-amp files from the matched local ROCKNIX SYSTEM.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
stock=$1
script=$2
dest=$3
printf '%s  %s\n' acec99751a03537ab842adc8cae9e18d94ab9acb9953a835b41965b0690f1082 "$script" | sha256sum -c -
mkdir -p "$dest/ucm2/conf.d/simple-card" "$dest/ucm2/lib" "$dest/ucm2/Rockchip/rk817-sound"
for item in ucm.conf lib/generic.conf Rockchip/rk817-sound/{rk817-sound,HiFi}.conf; do
    unsquashfs -cat "$stock" "usr/share/alsa/ucm2/$item" >"$dest/ucm2/$item"
    test -s "$dest/ucm2/$item"
done
cp "$dest/ucm2/Rockchip/rk817-sound/rk817-sound.conf" "$dest/ucm2/conf.d/simple-card/rk817_ext.conf"
grep -Fq 'Internal Speakers Switch' "$dest/ucm2/Rockchip/rk817-sound/HiFi.conf"
{
    head -1 "$script"
    cat "$here/rgds-audio.sh"
    tail -n +2 "$script" | sed '
        /^[[:space:]]*RECOVER_AUDIO_HARDWARE$/a\	RGDS_AUDIO_ROUTE
        /^[[:space:]]*ENSURE_AUDIO_OUTPUT 0$/i\	RGDS_ENSURE_SINK >/run/rgds-pw-start.log 2>\&1
    '
} >"$dest/S80pipewire.sh"
chmod 755 "$dest/S80pipewire.sh"
grep -Eq '^[[:space:]]+RGDS_AUDIO_ROUTE$' "$dest/S80pipewire.sh"
grep -Fq 'RGDS_ENSURE_SINK >/run/rgds-pw-start.log 2>&1' "$dest/S80pipewire.sh"
dash -n "$dest/S80pipewire.sh"
