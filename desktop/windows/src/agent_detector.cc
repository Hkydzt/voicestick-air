#include "agent_detector.h"

#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <filesystem>
#include <cstdlib>

namespace voicestick {
namespace {
std::wstring Lower(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return (wchar_t)towlower(c); });
    return s;
}

void AddUnique(std::vector<DetectedAgent>* out, const std::string& id,
               const std::wstring& name, const std::wstring& path) {
    if (std::find_if(out->begin(), out->end(), [&](const DetectedAgent& a) { return a.id == id; }) != out->end()) return;
    out->push_back({id, name, path});
}
} // namespace

std::vector<DetectedAgent> DetectLocalAgents() {
    std::vector<DetectedAgent> result;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        if (Process32FirstW(snapshot, &entry)) {
            do {
                HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
                if (!process) continue;
                wchar_t path[4096] = {};
                DWORD len = 4096;
                if (QueryFullProcessImageNameW(process, 0, path, &len)) {
                    const std::wstring full(path);
                    const std::wstring lower = Lower(full);
                    const auto exe = std::filesystem::path(lower).filename();
                    if (exe == L"umacode.exe") {
                        AddUnique(&result, "umacode", L"UMACode", full);
                    } else if (exe == L"chatgpt.exe" || exe == L"codex.exe") {
                        AddUnique(&result, "chatgpt", L"ChatGPT（含 Codex）", full);
                    } else if (lower.find(L"windowsapps") != std::wstring::npos &&
                        lower.size() >= 9 && lower.substr(lower.size() - 9) == L"claude.exe") {
                        AddUnique(&result, "claude_desktop", L"Claude Desktop", full);
                    } else if (lower.find(L"claude-code") != std::wstring::npos ||
                               lower.find(L"claude-code") != std::wstring::npos) {
                        AddUnique(&result, "claude_code", L"Claude Code", full);
                    } else if (lower.find(L"deepseek harness.exe") != std::wstring::npos) {
                        AddUnique(&result, "dsh", L"DeepSeek Harness", full);
                    }
                }
                CloseHandle(process);
            } while (Process32NextW(snapshot, &entry));
        }
        CloseHandle(snapshot);
    }
    if (std::filesystem::exists(L"D:\\DSH\\DeepSeek Harness.exe")) {
        AddUnique(&result, "dsh", L"DeepSeek Harness", L"D:\\DSH\\DeepSeek Harness.exe");
    }
    std::error_code ec;
    if (const auto* app = _wgetenv(L"APPDATA")) {
        auto link = std::filesystem::path(app) / L"Microsoft/Windows/Start Menu/Programs/UMACode.lnk";
        if (std::filesystem::is_regular_file(link, ec))
            AddUnique(&result, "umacode", L"UMACode", link.wstring());
    }
    if (const auto* home = _wgetenv(L"USERPROFILE")) {
        auto sessions = std::filesystem::path(home) / L".codex/sessions";
        if (std::filesystem::is_directory(sessions, ec))
            AddUnique(&result, "chatgpt", L"ChatGPT（含 Codex）", sessions.wstring());
    }
    return result;
}

} // namespace voicestick
