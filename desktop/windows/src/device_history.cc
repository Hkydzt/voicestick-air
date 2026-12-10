#include "device_history.h"
#include "app_config.h"

#include <ctime>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace voicestick {

namespace {
std::filesystem::path HistoryPath() {
    return AppConfig::ConfigDirectory() / L"device_history.log";
}
}  // namespace

std::string DeviceHistoryPathUtf8() {
    const auto p = HistoryPath().u8string();
    return std::string(reinterpret_cast<const char*>(p.c_str()));
}

void DeviceHistoryAppend(const std::string& device_id, const std::string& category,
                         const std::string& message) {
    if (message.empty()) return;
    try {
        std::error_code ec;
        const auto dir = AppConfig::ConfigDirectory();
        std::filesystem::create_directories(dir, ec);
        const auto path = HistoryPath();
        // Rotate when the log grows too large.
        std::error_code size_ec;
        const auto size = std::filesystem::file_size(path, size_ec);
        if (!size_ec && size > 512 * 1024) {
            std::filesystem::rename(path, path.string() + ".1", ec);
        }
        std::ofstream out(path, std::ios::app | std::ios::binary);
        if (!out) return;
        std::time_t t = std::time(nullptr);
        std::tm tmv{};
        localtime_s(&tmv, &t);
        char ts[32] = {0};
        std::strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmv);
        std::string clean = message;
        for (char& c : clean) {
            if (c == '\r' || c == '\n' || c == '\t') c = ' ';
        }
        out << ts << " [" << (device_id.empty() ? "app" : device_id) << "] ["
            << category << "] " << clean << "\n";
    } catch (...) {
    }
}

}  // namespace voicestick
