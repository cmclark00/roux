#pragma once
#include <atomic>
#include <thread>

// One host worker owns the SDL device and acknowledges each emulator buffer
// after the audio queue has consumed it. The session owns the socket.
class SessionAudio {
public:
    explicit SessionAudio(int socket);
    ~SessionAudio();
    SessionAudio(const SessionAudio&) = delete;
private:
    void run();
    int socket;
    std::atomic<bool> stopping{false};
    std::thread worker;
};
