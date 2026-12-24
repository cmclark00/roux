#!/bin/sh
umask 077
report=/mnt/mmc/MUOS/log/DSperate.txt
if ! { echo 'RG DS DSperate SDL launcher' >"$report"; }; then report=/dev/null; fi
. /opt/muos/script/var/launch.sh
set -eu
game=$FILE
[ -r "$game" ] || { echo 'Cannot read the selected game' >>"$report"; exit 1; }
export XDG_CONFIG_HOME=/var/lib/rgds-dsperate
export XDG_CACHE_HOME=/mnt/mmc/MUOS/cache
data=/mnt/mmc/MUOS/save/dsperate
mkdir -p "$XDG_CONFIG_HOME/dsperate" "$XDG_CACHE_HOME/dsperate" "$data/saves" "$data/states"
config="$XDG_CONFIG_HOME/dsperate/dsperate.ini"
[ -f "$config" ] || : >"$config"
# Nano maps Nintendo labels, DSperate expects SDL button positions.
SDL_GAMECONTROLLERCONFIG='060000006d750000043500006f730000,muOS-Keys,a:b1,b:b0,x:b3,y:b2,leftshoulder:b4,rightshoulder:b5,lefttrigger:b6,righttrigger:b7,back:b8,start:b9,guide:b10,leftstick:b11,rightstick:b12,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,leftx:a0,lefty:a1,platform:Linux,'
export SDL_GAMECONTROLLERCONFIG
export DS_DUAL_SCREENS=upper=1,lower=0 DS_REN_THREAD=0
# Use the same SDL window/texture path as Nano. Avoid direct KMS scanout and
# separate vsync waits for the two DSI connectors. DSperate still paces the game.
SET_VAR system foreground_process dsperate
# Use the same PipeWire ALSA PCM that muOS uses to prime its output.
# Avoid SDL's native PipeWire default-device query and DSperate's direct ALSA path.
export SDL_AUDIODRIVER=alsa AUDIODEV=pipewire DS_AUDIO_SDL=1
# Only use the physical PCM if no output exists. Leave muted sinks alone.
if [ -c /dev/snd/pcmC0D0p ] && [ "$(cat /proc/asound/card0/id)" = rk817ext ]; then
    # This wpctl build exits 0 even for a missing default (-1).
    if ! timeout 2 wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>>"$report" | grep -q '^Volume:'; then
        if [ "$(GET_VAR config settings/general/volume)" -gt 0 ] 2>/dev/null &&
            grep -qx closed /proc/asound/card0/pcm0p/sub0/status &&
            timeout 2 pw-dump 2>/dev/null | jq -e 'all(.[]; .info.props["media.class"] != "Audio/Sink")' >/dev/null; then
            export AUDIODEV=plughw:0,0
        fi
    fi
fi
echo "Audio device $AUDIODEV" >>"$report"
tmp=$(mktemp -d /tmp/dsperate.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
log=$tmp/stderr
snapshot() {
    grep -E '^(rgds: |audio: |ALSA lib |startup: since boot|video: |gl: |SDL_[A-Za-z]+:|DS_DUAL_SCREENS:|--dual-window |dual-window:|accelerated renderer unavailable)' "$log" |
        head -48 | cut -c1-200 >>"$report"
}
monitor_startup() {
    elapsed=0
    while kill -0 "$pid" 2>/dev/null; do
        if grep -q '^startup: since boot, .*first frame ' "$log"; then
            snapshot
            touch "$tmp/started"
            return
        fi
        if [ "$elapsed" -ge 10 ] && [ "$attempt" = normal ]; then
            case "$(grep '^rgds: ' "$log" | tail -1)" in
                'rgds: audio init'|'rgds: audio open')
                    touch "$tmp/retry"
                    break ;;
            esac
        fi
        [ "$elapsed" -lt 30 ] || break
        sleep 1
        elapsed=$((elapsed + 1))
    done
    kill -0 "$pid" 2>/dev/null || return 0
    echo "No first frame in $elapsed seconds" >>"$report"
    for task in /proc/"$pid"/task/*; do
        [ -r "$task/wchan" ] || continue
        printf 'Wait %s %s\n' "$(cat "$task/comm" 2>/dev/null)" "$(cat "$task/wchan" 2>/dev/null)" >>"$report"
    done
    kill -TERM "$pid" 2>/dev/null || return 0
    sleep 2
    kill -KILL "$pid" 2>/dev/null || :
}

for attempt in normal silent; do
    set --
    if [ "$attempt" = silent ]; then
        [ -f "$tmp/retry" ] || break
        echo 'Audio startup stalled, retrying once without sound' >>"$report"
        set -- --no-audio --no-mic
    fi
    echo "Starting dual SDL renderers ($attempt)" >>"$report"
    : >"$log"
    /usr/bin/dsperate "$game" --dual-window --fullscreen --sink renderer --no-vsync \
        --config "$config" --saves "$data/saves" --states "$data/states" "$@" 2>"$log" &
    pid=$!
    trap 'kill -TERM "$pid" 2>/dev/null || :; rm -f "$tmp/retry"' HUP INT TERM
    monitor_startup &
    watch=$!
    status=0
    wait "$pid" || status=$?
    kill "$watch" 2>/dev/null || :
    wait "$watch" 2>/dev/null || :
    trap - HUP INT TERM
    [ -f "$tmp/started" ] || snapshot
    echo "Exit $status" >>"$report"
done
exit "$status"
