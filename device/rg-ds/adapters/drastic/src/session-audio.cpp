#include "session-audio.h"
#include "audio-protocol.h"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <deque>
#include <poll.h>
#include <sys/socket.h>

SessionAudio::SessionAudio(int fd) : socket(fd), worker(&SessionAudio::run,this) {}
SessionAudio::~SessionAudio() {
    stopping=true;
    shutdown(socket,SHUT_RD);
    worker.join();
}

void SessionAudio::run() {
    using Clock=std::chrono::steady_clock;
    struct Chunk { std::uint64_t end; std::uint32_t epoch; };
    std::deque<Chunk> chunks;
    struct { AudioPacket header; std::array<unsigned char,AUDIO_MAX_BYTES> samples; } packet{};
    SDL_AudioDeviceID device=0;
    std::uint64_t submitted=0, consumed=0;
    unsigned bytesPerSecond=0;
    bool playing=false;
    auto last=Clock::now();
    while (!stopping) {
        auto now=Clock::now();
        if (device) consumed=submitted-SDL_GetQueuedAudioSize(device);
        else if (playing && bytesPerSecond) {
            // Keep the core's callbacks paced when the host has no audio device.
            auto elapsed=std::chrono::duration<double>(now-last).count();
            consumed=std::min(submitted,consumed+static_cast<std::uint64_t>(elapsed*bytesPerSecond));
        }
        last=now;
        while (!chunks.empty() && chunks.front().end<=consumed) {
            AudioPacket done{AUDIO_DONE,chunks.front().epoch,0,0};
            if (send(socket,&done,sizeof(done),MSG_NOSIGNAL)!=sizeof(done)) break;
            chunks.pop_front();
        }
        pollfd fd{socket,POLLIN,0};
        int count=poll(&fd,1,chunks.empty() || !playing ? -1 : 5);
        if (count<0 && errno==EINTR) continue;
        if (count<0) break;
        if (!count) continue;
        auto length=recv(socket,&packet,sizeof(packet),MSG_TRUNC);
        if (length<static_cast<ssize_t>(sizeof(AudioPacket)) || length>static_cast<ssize_t>(sizeof(packet))) break;
        const auto& h=packet.header;
        auto bytes=static_cast<unsigned>(length-sizeof(AudioPacket));
        switch (h.kind) {
        case AUDIO_FORMAT: {
            if (device) SDL_CloseAudioDevice(device);
            device=0; chunks.clear(); consumed=submitted=0;
            if (h.rate<8000 || h.rate>192000 || (h.channels!=1 && h.channels!=2)) break;
            bytesPerSecond=h.rate*h.channels*2;
            SDL_AudioSpec wanted{};
            wanted.freq=static_cast<int>(h.rate); wanted.format=AUDIO_S16LSB;
            wanted.channels=static_cast<Uint8>(h.channels); wanted.samples=512;
            device=SDL_OpenAudioDevice(nullptr,0,&wanted,nullptr,0);
            if (device) SDL_PauseAudioDevice(device,playing ? 0 : 1);
            else std::fprintf(stderr,"dijon: audio unavailable: %s\n",SDL_GetError());
            break;
        }
        case AUDIO_PLAY: case AUDIO_PAUSE:
            playing=h.kind==AUDIO_PLAY;
            if (device) SDL_PauseAudioDevice(device,playing ? 0 : 1);
            break;
        case AUDIO_CLEAR:
            if (device) SDL_ClearQueuedAudio(device);
            submitted=consumed=0;
            chunks.clear();
            break;
        case AUDIO_PCM:
            if (!bytes || !bytesPerSecond) break;
            if (device && SDL_QueueAudio(device,packet.samples.data(),bytes)<0) {
                std::fprintf(stderr,"dijon: audio queue failed: %s\n",SDL_GetError());
                SDL_CloseAudioDevice(device); device=0;
            }
            submitted+=bytes;
            chunks.push_back({submitted,h.epoch});
            break;
        }
    }
    if (device) SDL_CloseAudioDevice(device);
}
