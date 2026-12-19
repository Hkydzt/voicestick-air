#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace voicestick {

// Embedded Agent completion bridge: local HTTP ingress + WiFi UDP to VoiceStick.
class AgentBridge {
public:
    AgentBridge();
    ~AgentBridge();

    AgentBridge(const AgentBridge&) = delete;
    AgentBridge& operator=(const AgentBridge&) = delete;

    bool Start(uint16_t http_port, const std::vector<std::string>& enabled, std::string* error);
    void Stop();
    bool running() const { return running_; }

private:
    struct Item {
        std::string id;
        std::string agent;
        std::string title;
        std::string message;
        std::string open_kind;
        std::string open_url;
        std::vector<uint8_t> icon;
    };
    class Impl;
    std::unique_ptr<Impl> impl_;
    bool running_ = false;
};

} // namespace voicestick
