#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace voicestick {

// One cursor per session. An empty first poll establishes the startup baseline.
class AgentSessions {
public:
    AgentSessions(const std::filesystem::path& home, const std::vector<std::string>& enabled);
    std::vector<std::string> Poll();

private:
    std::map<std::string, std::filesystem::path> roots_;
    std::map<std::filesystem::path, std::uintmax_t> offsets_;
    bool initialized_ = false;
};

} // namespace voicestick
