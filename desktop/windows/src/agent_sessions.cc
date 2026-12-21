#include "agent_sessions.h"

#include "cJSON.h"
#include <zstd.h>
#include <zstd_errors.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <string_view>

namespace voicestick {
namespace {
namespace fs = std::filesystem;
constexpr size_t kReadLimit = 16 * 1024 * 1024;

bool FieldIs(const cJSON* obj, const char* key, std::string_view value) {
    auto field = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsString(field) && field->valuestring && value == field->valuestring;
}

bool Completed(std::string_view line, bool uma) {
    if (line.find(uma ? "turn/end" : "task_complete") == std::string_view::npos) return false;
    std::unique_ptr<cJSON, decltype(&cJSON_Delete)> root(
        cJSON_ParseWithLength(line.data(), line.size()), cJSON_Delete);
    if (!root) return false;
    if (!uma) {
        return FieldIs(root.get(), "type", "event_msg") &&
               FieldIs(cJSON_GetObjectItemCaseSensitive(root.get(), "payload"), "type", "task_complete");
    }
    auto data = cJSON_GetObjectItemCaseSensitive(root.get(), "data");
    return FieldIs(root.get(), "type", "turn/end") &&
           FieldIs(cJSON_GetObjectItemCaseSensitive(data, "reason"), "kind", "completed");
}

size_t ReadLines(std::string_view bytes, const std::string& id, std::vector<std::string>& events) {
    size_t pos = 0;
    while (pos < bytes.size()) {
        auto end = bytes.find('\n', pos);
        if (end == std::string_view::npos) break;
        if (Completed(bytes.substr(pos, end - pos), id == "umacode")) events.push_back(id);
        pos = end + 1;
    }
    return pos;
}

// UMACode appends independent Zstandard frames, each containing whole JSONL records.
// Commit only complete frames so the next poll can retry a concurrent write.
size_t ReadFrames(std::string_view bytes, std::vector<std::string>& events) {
    size_t pos = 0;
    std::string decoded(8192, '\0');
    while (pos < bytes.size()) {
        const auto* src = bytes.data() + pos;
        size_t frame = ZSTD_findFrameCompressedSize(src, bytes.size() - pos);
        if (ZSTD_isError(frame)) {
            if (ZSTD_getErrorCode(frame) == ZSTD_error_srcSize_wrong) break;
            // The baseline may have landed in an unfinished frame.
            auto next = bytes.find("\x28\xb5\x2f\xfd", pos + 1);
            if (next == std::string_view::npos) {
                if (bytes.size() - pos > 3) pos = bytes.size() - 3;
                break;
            }
            pos = next;
            continue;
        }
        size_t length;
        do {
            length = ZSTD_decompress(decoded.data(), decoded.size(), src, frame);
            if (ZSTD_getErrorCode(length) != ZSTD_error_dstSize_tooSmall ||
                decoded.size() >= kReadLimit) break;
            decoded.resize(decoded.size() * 2);
        } while (true);
        if (!ZSTD_isError(length)) ReadLines({decoded.data(), length}, "umacode", events);
        pos += frame;
    }
    return pos;
}
} // namespace

AgentSessions::AgentSessions(const fs::path& home, const std::vector<std::string>& enabled) {
    for (const auto& id : enabled) {
        if (id == "umacode") roots_[id] = home / ".uma/sessions";
        if (id == "chatgpt") roots_[id] = home / ".codex/sessions";
    }
}

std::vector<std::string> AgentSessions::Poll() {
    std::vector<std::string> events;
    for (const auto& [id, root] : roots_) {
        const bool uma = id == "umacode";
        std::error_code ec;
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec),
             end; !ec && it != end; it.increment(ec)) {
            const auto& path = it->path();
            if (uma ? path.filename() != "session.v4.jsonl.zstd" :
                (path.extension() != ".jsonl" || !path.filename().native().starts_with(L"rollout-"))) continue;
            if (!it->is_regular_file(ec)) continue;
            auto size = it->file_size(ec);
            if (ec) continue;
            auto& offset = offsets_[path];
            if (!initialized_ || size < offset) offset = size;
            if (size == offset) continue;
            std::ifstream stream(path, std::ios::binary);
            if (!stream.seekg(offset)) continue;
            std::string bytes(static_cast<size_t>(std::min<std::uintmax_t>(size - offset, kReadLimit)), '\0');
            if (!stream.read(bytes.data(), bytes.size())) continue;
            size_t used = uma ? ReadFrames(bytes, events) : ReadLines(bytes, id, events);
            // Never stall permanently on an oversized record.
            offset += !used && bytes.size() == kReadLimit ? bytes.size() : used;
        }
    }
    initialized_ = true;
    return events;
}

} // namespace voicestick
