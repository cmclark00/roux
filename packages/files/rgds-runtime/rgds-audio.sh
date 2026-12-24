# Added to S80pipewire.sh, after ALSA state restore. WirePlumber
# uses the matching rk817_ext profile for speaker / headphone changes.
RGDS_AUDIO_ROUTE() {
    [ "$BOARD_NAME" = rg-ds ] || return 0
    grep -q 'rk817_ext' /proc/asound/cards || return 0
    # The two external amplifiers are wired to HPOL/HPOR on this board.
    amixer -q -c 0 cset "name='Playback Mux'" HP || :
    jack=$(amixer -c 0 cget "iface=CARD,name='Headphones Jack'" 2>/dev/null)
    case "$jack" in
        *": values=off"*) amixer -q -c 0 cset "name='Internal Speakers Switch'" on || : ;;
        *": values=on"*) amixer -q -c 0 cset "name='Internal Speakers Switch'" off || : ;;
    esac
    # Only recover a zeroed hardware gain, leaving the saved muOS volume alone.
    case "$(amixer -c 0 cget "name='Master Playback Volume'" 2>/dev/null)" in
        *": values=0,0"|*": values=0")
            if [ "$(GET_SAVED_AUDIO_VOLUME)" -gt 0 ]; then
                amixer -q -c 0 -- sset Master -20dB || :
            fi ;;
    esac
    return 0
}

# PipeWire can start without any nodes when device discovery misses card0.
# Only add the adapter on this board, after giving normal discovery a chance.
RGDS_ENSURE_SINK() {
    [ "$BOARD_NAME" = rg-ds ] && [ "$(cat /proc/asound/card0/id 2>/dev/null)" = rk817ext ] || return 0
    [ -c /dev/snd/pcmC0D0p ] || { echo 'Missing card0 playback PCM'; return 0; }
    name=alsa_output.rgds.stereo
    sleep 1
    sinks=$(timeout 2 pw-dump | jq -er '[
        .[] | select(.type=="PipeWire:Interface:Node" and .info.props["media.class"]=="Audio/Sink")
        | .info.props["node.name"]] | if length==0 then "none" else .[] end') ||
        { echo 'Cannot query audio nodes'; return 0; }
    if [ "$sinks" != none ]; then
        echo 'Keeping existing audio output'
        [ "$sinks" != "$name" ] || PF_INTERNAL=$name
        return 0
    fi
    echo 'Registering RK817 stereo output'
    timeout 3 pw-cli create-node adapter '{
        factory.name = api.alsa.pcm.sink
        node.name = alsa_output.rgds.stereo
        node.description = "RG DS Speakers"
        media.class = Audio/Sink
        api.alsa.path = "hw:0,0"
        audio.format = S16LE
        audio.rate = 48000
        audio.channels = 2
        audio.position = [ FL FR ]
        object.linger = true
        session.suspend-timeout-seconds = 3
    }' || { echo 'Could not create RK817 output'; return 0; }
    PF_INTERNAL=$name
    # Let muOS select the node and restore volume through FINALISE_AUDIO.
    return 0
}
