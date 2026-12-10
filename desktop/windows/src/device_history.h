#pragma once

#include <string>

namespace voicestick {

// Append one line to the local device-history log (rotated at ~512 KB).
void DeviceHistoryAppend(const std::string& device_id, const std::string& category,
                         const std::string& message);
std::string DeviceHistoryPathUtf8();

}  // namespace voicestick
