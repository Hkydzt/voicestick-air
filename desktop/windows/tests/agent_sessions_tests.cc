#include "agent_sessions.h"
#include <zstd.h>

#include <cassert>
#include <chrono>
#include <fstream>

namespace fs = std::filesystem;

static std::string Frame(std::string line) {
    std::string out(ZSTD_compressBound(line.size()), '\0');
    auto n = ZSTD_compress(out.data(), out.size(), line.data(), line.size(), 1);
    assert(!ZSTD_isError(n));
    out.resize(n);
    return out;
}

int main() {
    const auto home = fs::temp_directory_path() /
        ("vs-sessions-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(home));
    auto codex = home / ".codex/sessions/2026/12/20/rollout-test.jsonl";
    auto uma = home / ".uma/sessions/work/session-1/session.v4.jsonl.zstd";
    fs::create_directories(codex.parent_path());
    fs::create_directories(uma.parent_path());
    const std::string done = R"({"type":"event_msg","payload":{"type":"task_complete"}})";
    const auto completed = Frame(R"({"type":"turn/end","data":{"reason":{"kind":"completed"}}})" "\n");
    const auto aborted = Frame(R"({"type":"turn/end","data":{"reason":{"kind":"aborted"}}})" "\n");
    std::ofstream(codex) << done << '\n';
    voicestick::AgentSessions both(home, {"chatgpt", "umacode"});
    voicestick::AgentSessions only_uma(home, {"umacode"});
    assert(both.Poll().empty() && only_uma.Poll().empty());
    std::ofstream(codex, std::ios::app) << R"({"type":"response_item","payload":{"type":"task_complete"}})" << '\n' << done;
    std::ofstream(uma, std::ios::binary) << aborted << completed.substr(0, 10);
    assert(both.Poll().empty());
    std::ofstream(codex, std::ios::app) << '\n';
    std::ofstream(uma, std::ios::app | std::ios::binary) << completed.substr(10) << completed;
    assert((both.Poll() == std::vector<std::string>{"chatgpt", "umacode", "umacode"}));
    assert((only_uma.Poll() == std::vector<std::string>{"umacode", "umacode"}));
    assert(both.Poll().empty());
    std::ofstream(uma, std::ios::app | std::ios::binary) << completed.substr(10) << completed;
    assert((both.Poll() == std::vector<std::string>{"umacode"}));
    fs::remove_all(home);
}
