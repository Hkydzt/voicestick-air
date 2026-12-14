#include "agent_detector.h"

#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <filesystem>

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
                    if (lower.find(L"windowsapps") != std::wstring::npos &&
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
    return result;
}

} // namespace voicestick
