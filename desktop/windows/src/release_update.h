#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace voicestick {

struct LatestReleaseInfo {
    std::string version;
    std::string html_url;
    std::string client_zip_url;
    std::string client_zip_sha256;
    std::uint64_t client_zip_size = 0;
};

std::optional<LatestReleaseInfo> ParseLatestReleaseInfo(std::string_view json);
std::optional<LatestReleaseInfo> FetchLatestReleaseInfo(std::string& error);
bool DownloadUrlToFile(std::string_view url, const std::wstring& path, std::string& error);
bool VerifyFileSha256(const std::wstring& path, std::string_view expected_hex, std::string& error);

}  // namespace voicestick