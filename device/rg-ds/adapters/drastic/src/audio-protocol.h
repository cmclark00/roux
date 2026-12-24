#pragma once
#include <stdint.h>

enum AudioMessage { AUDIO_FORMAT=1, AUDIO_PCM, AUDIO_PLAY, AUDIO_PAUSE, AUDIO_CLEAR, AUDIO_DONE };
struct AudioPacket {
    uint32_t kind;
    uint32_t epoch;
    uint32_t rate;
    uint32_t channels;
};
enum { AUDIO_MAX_BYTES=65536 };
