#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

namespace voicestick {

// Receives the high-rate air-mouse packets (move/wheel) from the device over
// UDP on the local LAN. Finds the PC's LAN IPv4 so the device can be told where
// to send.
class MouseUdpServer {
public:
    ~MouseUdpServer();
    bool Start(std::string* ip, int* port, std::string* error);
    void Stop();
    // type: 1=move,(a=dx,b=dy)  2=wheel,(a=delta)
    std::function<void(int type, int a, int b)> on_event;

private:
    void Loop();
    std::uintptr_t sock_ = static_cast<std::uintptr_t>(~0ull);
    std::atomic_bool running_{false};
    std::thread thread_;
    int port_ = 0;
};

}  // namespace voicestick
