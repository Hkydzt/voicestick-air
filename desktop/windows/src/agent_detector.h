#pragma once

#include <string>
#include <vector>

namespace voicestick {

struct DetectedAgent {
    std::string id;
    std::wstring name;
    std::wstring path;
};

std::vector<DetectedAgent> DetectLocalAgents();

} // namespace voicestick
