#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace voicestick {

struct LatestReleaseInfo {
    std::string version;
    std::string html_url;
};

std::optional<LatestReleaseInfo> ParseLatestReleaseInfo(std::string_view json);
std::optional<LatestReleaseInfo> FetchLatestReleaseInfo(std::string& error);

}  // namespace voicestick
