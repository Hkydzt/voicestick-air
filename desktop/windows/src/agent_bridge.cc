#include "agent_sessions.h"
#include <cstdlib>
#include "agent_bridge.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <Windows.h>
#include <shellapi.h>

#include "cJSON.h"
#include "app_config.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <cwchar>
#include <cwctype>
#include <mutex>
#include <string_view>
#include <thread>

namespace voicestick {
namespace {

constexpr uint16_t kDevicePort = 17861;
constexpr uint16_t kAckPort = 17862;

std::string Base64Decode(const std::string& in) {
    static const signed char table[256] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
        52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-1,-1,-1,
        -1,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,
        15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
        41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
    };
    std::string out;
    int val = 0, bits = -8;
    for (unsigned char ch : in) {
        if (ch >= 128 || table[ch] < 0) continue;
        val = (val << 6) + table[ch];
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<char>((val >> bits) & 0xff));
            bits -= 8;
        }
    }
    return out;
}

std::string Base64Encode(const std::vector<uint8_t>& data) {
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < data.size(); i += 3) {
        const unsigned v = (static_cast<unsigned>(data[i]) << 16) |
                           (i + 1 < data.size() ? static_cast<unsigned>(data[i + 1]) << 8 : 0) |
                           (i + 2 < data.size() ? data[i + 2] : 0);
        out.push_back(table[(v >> 18) & 63]);
        out.push_back(table[(v >> 12) & 63]);
        out.push_back(i + 1 < data.size() ? table[(v >> 6) & 63] : '=');
        out.push_back(i + 2 < data.size() ? table[v & 63] : '=');
    }
    return out;
}

std::string JsonString(cJSON* root, const char* key) {
    cJSON* item = cJSON_GetObjectItemCaseSensitive(root, key);
    return cJSON_IsString(item) && item->valuestring ? item->valuestring : "";
}

std::string CanonicalAgentKey(std::string_view text) {
    std::string key;
    for (char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c)) key.push_back(static_cast<char>(std::tolower(c)));
    }
    if (key == "deepseekharness" || key == "deepseek") return "dsh";
    /* The Claude Code Stop hook historically posts agent="Claude" (not "Claude Code");
     * treat that bare name as Claude Code, not Claude Desktop. */
    if (key == "claude" || key == "claudecli" || key == "claudecodecli") return "claudecode";
    if (key == "openaicodex" || key == "openaicodexcli") return "codexcli";
    if (key == "githubcopilotcli" || key == "githubcopilot" || key == "copilotcli" || key == "copilot") return "githubcopilot";
    if (key == "cursoragent" || key == "cursorcli") return "cursor";
    if (key == "geminicli") return "geminicli";
    if (key == "qwen" || key == "qwencodecli") return "qwencode";
    return key;
}

std::string CanonicalDeviceId(std::string_view text) {
    std::string key;
    for (unsigned char c : text) {
        if (!std::isspace(c)) key.push_back(static_cast<char>(std::toupper(c)));
    }
    return key;
}

bool EndsWithIgnoreCase(const std::wstring& text, const wchar_t* suffix) {
    const std::size_t n = std::wcslen(suffix);
    if (text.size() < n) return false;
    for (std::size_t i = 0; i < n; ++i) {
        if (std::towlower(text[text.size() - n + i]) != std::towlower(suffix[i])) return false;
    }
    return true;
}

std::wstring Utf8ToWide(std::string_view text) {
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
    return wide;
}

void ShowAndForegroundWindow(HWND hwnd, bool maximize) {
    /* Windows foreground lock: a background sender's SetForegroundWindow normally
     * fails. Attach to the current foreground thread's input queue so the call is
     * permitted, then always bring the window back as a maximized top-level. */
    const HWND foreground = GetForegroundWindow();
    const DWORD foreground_thread = foreground ? GetWindowThreadProcessId(foreground, nullptr) : 0;
    const DWORD current_thread = GetCurrentThreadId();
    const bool attached = foreground_thread != 0 && foreground_thread != current_thread &&
        AttachThreadInput(current_thread, foreground_thread, TRUE) != FALSE;
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    ShowWindow(hwnd, maximize ? SW_SHOWMAXIMIZED : SW_SHOW);
    BringWindowToTop(hwnd);
    const BOOL foregrounded = SetForegroundWindow(hwnd);
    if (!foregrounded) {
        /* Last resort for weird foreground locks: briefly elevate topmost. */
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        SetForegroundWindow(hwnd);
    }
    if (attached) AttachThreadInput(current_thread, foreground_thread, FALSE);
}

bool ActivateWindowForExecutable(const wchar_t* exe_suffix, bool maximize = false) {
    struct State { const wchar_t* suffix; bool maximize; bool found; } state{exe_suffix, maximize, false};
    EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
        auto* state = reinterpret_cast<State*>(lp);
        /* Include hidden/minimized main windows: DSH may be in the background or
         * tray. Do not reject visible-only; a titleless Electron helper is skipped
         * by the title check below. */
        if (GetWindowTextLengthW(hwnd) == 0) return TRUE;
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (!pid) return TRUE;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process) return TRUE;
        wchar_t path[4096] = {};
        DWORD len = 4096;
        const BOOL ok = QueryFullProcessImageNameW(process, 0, path, &len);
        CloseHandle(process);
        if (!ok) return TRUE;
        const std::wstring name(path);
        if (!EndsWithIgnoreCase(name, state->suffix)) return TRUE;
        ShowAndForegroundWindow(hwnd, state->maximize);
        state->found = true;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&state));
    return state.found;
}

void OpenTarget(const std::string& kind, const std::string& url) {
    if (kind == "umacode" || kind == "chatgpt") {
        const bool uma = kind == "umacode";
        if (uma ? ActivateWindowForExecutable(L"\\UMACode.exe") :
                  (ActivateWindowForExecutable(L"\\ChatGPT.exe") ||
                   ActivateWindowForExecutable(L"\\Codex.exe"))) return;
        const auto target = uma ? L"shell:AppsFolder\\studio.uma.desktop" :
                                  L"shell:AppsFolder\\OpenAI.Codex_2p2nqsd0c76g0!App";
        ShellExecuteW(nullptr, L"open", target, nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    if (kind == "claude_desktop") {
        if (ActivateWindowForExecutable(L"claude.exe")) return;
        ShellExecuteW(nullptr, L"open", L"claude://", nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    std::string lower_url = url;
    std::transform(lower_url.begin(), lower_url.end(), lower_url.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const bool is_dsh = kind == "dsh" || lower_url.find("deepseek harness.exe") != std::string::npos;
    if (is_dsh) {
        if (ActivateWindowForExecutable(L"DeepSeek Harness.exe", true)) return;
        if (!url.empty()) {
            const std::wstring wide = Utf8ToWide(url);
            ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        return;
    }
    if (!url.empty()) {
        const std::wstring wide = Utf8ToWide(url);
        ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

} // namespace

class AgentBridge::Impl {
public:
    ~Impl() { Stop(); }

    bool Start(uint16_t http_port, std::string* error,
               const std::vector<std::string>& allowed_agents = {},
               const std::vector<std::string>& target_device_ids = {}) {
        allowed_agent_keys_.clear();
        for (const auto& agent : allowed_agents) allowed_agent_keys_.push_back(CanonicalAgentKey(agent));
        target_device_ids_.clear();
        for (const auto& id : target_device_ids) {
            auto key = CanonicalDeviceId(id);
            if (!key.empty()) target_device_ids_.push_back(std::move(key));
        }
        device_addresses_.clear();
        LoadQueue();
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            if (error) *error = "WSAStartup failed";
            return false;
        }
        http_socket_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        udp_socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (http_socket_ == INVALID_SOCKET || udp_socket_ == INVALID_SOCKET) {
            if (error) *error = "socket create failed";
            Stop();
            return false;
        }
        BOOL reuse = TRUE;
        setsockopt(http_socket_, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof(reuse));
        setsockopt(udp_socket_, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof(reuse));
        BOOL broadcast = TRUE;
        setsockopt(udp_socket_, SOL_SOCKET, SO_BROADCAST, (const char*)&broadcast, sizeof(broadcast));

        sockaddr_in http_addr{};
        http_addr.sin_family = AF_INET;
        http_addr.sin_addr.s_addr = htonl(INADDR_ANY);
        http_addr.sin_port = htons(http_port);
        if (bind(http_socket_, (sockaddr*)&http_addr, sizeof(http_addr)) != 0 ||
            listen(http_socket_, 8) != 0) {
            if (error) *error = "HTTP port bind failed";
            Stop();
            return false;
        }
        sockaddr_in udp_addr{};
        udp_addr.sin_family = AF_INET;
        udp_addr.sin_addr.s_addr = htonl(INADDR_ANY);
        udp_addr.sin_port = htons(kAckPort);
        if (bind(udp_socket_, (sockaddr*)&udp_addr, sizeof(udp_addr)) != 0) {
            if (error) *error = "UDP ack port bind failed";
            Stop();
            return false;
        }
        running_ = true;
        const auto* home = _wgetenv(L"USERPROFILE");
        if (home && (std::find(allowed_agents.begin(), allowed_agents.end(), "umacode") != allowed_agents.end() ||
                     std::find(allowed_agents.begin(), allowed_agents.end(), "chatgpt") != allowed_agents.end())) {
            session_thread_ = std::thread([this, sessions = AgentSessions(home, allowed_agents)]() mutable {
                unsigned sequence = 0;
                while (running_) {
                    for (const auto& id : sessions.Poll()) {
                        Item item;
                        item.id = id + "-" + std::to_string(GetTickCount64()) + "-" + std::to_string(++sequence);
                        item.agent = id == "umacode" ? "UMACode" : "ChatGPT";
                        item.title = "任务完成";
                        item.message = item.agent + " 已完成任务";
                        item.agent_id = id;
                        item.open_kind = id;
                        Enqueue(std::move(item));
                    }
                    for (int i = 0; running_ && i < 20; ++i)
                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
            });
        }
        http_thread_ = std::thread([this] { HttpLoop(); });
        udp_thread_ = std::thread([this] { UdpLoop(); });
        return true;
    }

    void Stop() {
        if (!running_) return;
        running_ = false;
        if (http_socket_ != INVALID_SOCKET) {
            shutdown(http_socket_, SD_BOTH);
            closesocket(http_socket_);
            http_socket_ = INVALID_SOCKET;
        }
        if (udp_socket_ != INVALID_SOCKET) {
            closesocket(udp_socket_);
            udp_socket_ = INVALID_SOCKET;
        }
        if (session_thread_.joinable()) session_thread_.join();
        if (http_thread_.joinable()) http_thread_.join();
        if (udp_thread_.joinable()) udp_thread_.join();
        WSACleanup();
    }

private:
    void HttpLoop() {
        while (running_) {
            SOCKET client = accept(http_socket_, nullptr, nullptr);
            if (client == INVALID_SOCKET) break;
            std::string request;
            char buffer[4096];
            int n;
            while ((n = recv(client, buffer, sizeof(buffer), 0)) > 0) {
                request.append(buffer, n);
                if (request.find("\r\n\r\n") != std::string::npos) break;
            }
            const auto split = request.find("\r\n\r\n");
            std::string body;
            std::string path;
            std::string method;
            if (split != std::string::npos) {
                const std::string headers = request.substr(0, split);
                const auto line_end = headers.find("\r\n");
                const std::string first_line = headers.substr(0, line_end);
                const auto first_space = first_line.find(' ');
                const auto second_space = first_line.find(' ', first_space + 1);
                if (first_space != std::string::npos && second_space != std::string::npos) {
                    method = first_line.substr(0, first_space);
                    path = first_line.substr(first_space + 1, second_space - first_space - 1);
                }
                const auto marker = headers.find("Content-Length:");
                if (marker != std::string::npos) {
                    const int length = std::atoi(headers.c_str() + marker + 15);
                    body = request.substr(split + 4);
                    while ((int)body.size() < length && (n = recv(client, buffer, sizeof(buffer), 0)) > 0) {
                        body.append(buffer, n);
                    }
                    if ((int)body.size() > length) body.resize(length);
                }
            }
            bool ok = false;
            std::string reply = "{}";
            if (method == "POST" && path == "/agent/complete" && !body.empty()) {
                HandleComplete(body);
                ok = true;
            } else if (method == "GET" && path.rfind("/agent/pending", 0) == 0) {
                reply = PendingJson();
                ok = true;
            }
            std::string response = "HTTP/1.1 " + std::string(ok ? "200 OK" : "400 Bad Request") +
                "\r\nContent-Type: application/json\r\nContent-Length: " +
                std::to_string(reply.size()) + "\r\nConnection: close\r\n\r\n" + reply;
            send(client, response.c_str(), (int)response.size(), 0);
            closesocket(client);
        }
    }

    void HandleComplete(const std::string& body) {
        cJSON* root = cJSON_Parse(body.c_str());
        if (!root) return;
        Item item;
        item.id = JsonString(root, "id");
        item.agent = JsonString(root, "agent");
        item.agent_id = JsonString(root, "agent_id");
        item.title = JsonString(root, "title");
        item.message = JsonString(root, "message");
        cJSON* open = cJSON_GetObjectItemCaseSensitive(root, "open");
        if (cJSON_IsObject(open)) {
            item.open_kind = JsonString(open, "kind");
            item.open_url = JsonString(open, "url");
        }
        const std::string icon_b64 = JsonString(root, "icon_rgb565_base64");
        if (!icon_b64.empty()) {
            auto icon = Base64Decode(icon_b64);
            if (icon.size() >= 2048) {
                icon.resize(2048);
                item.icon.assign(icon.begin(), icon.end());
            }
        }
        cJSON_Delete(root);
        Enqueue(std::move(item));
    }

    void Enqueue(Item item) {
        if (item.id.empty()) return;
        const std::string agent_key = CanonicalAgentKey(item.agent_id.empty() ? item.agent : item.agent_id);
        if (!allowed_agent_keys_.empty() &&
            std::find(allowed_agent_keys_.begin(), allowed_agent_keys_.end(), agent_key) ==
                allowed_agent_keys_.end()) {
            return;
        }
        std::lock_guard lock(mutex_);
        for (auto& existing : queue_) {
            if (existing.id == item.id) {
                existing = item;
                PersistQueueLocked();
                return;
            }
        }
        queue_.push_back(std::move(item));
        PersistQueueLocked();
    }

    void LoadQueue() {
        std::error_code ec;
        const auto path = AppConfig::ConfigDirectory() / L"agent_queue.json";
        if (!std::filesystem::exists(path, ec)) return;
        std::ifstream in(path, std::ios::binary);
        if (!in) return;
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        cJSON* arr = cJSON_Parse(text.c_str());
        if (!cJSON_IsArray(arr)) {
            if (arr) cJSON_Delete(arr);
            return;
        }
        std::lock_guard lock(mutex_);
        queue_.clear();
        cJSON* element = nullptr;
        cJSON_ArrayForEach(element, arr) {
            Item item;
            item.id = JsonString(element, "id");
            item.agent = JsonString(element, "agent");
            item.agent_id = JsonString(element, "agent_id");
            item.title = JsonString(element, "title");
            item.message = JsonString(element, "message");
            cJSON* open = cJSON_GetObjectItemCaseSensitive(element, "open");
            if (cJSON_IsObject(open)) {
                item.open_kind = JsonString(open, "kind");
                item.open_url = JsonString(open, "url");
            }
            const std::string icon_b64 = JsonString(element, "icon_rgb565_base64");
            if (!icon_b64.empty()) {
                auto icon = Base64Decode(icon_b64);
                if (icon.size() >= 2048) {
                    icon.resize(2048);
                    item.icon.assign(icon.begin(), icon.end());
                }
            }
            if (!item.id.empty()) queue_.push_back(std::move(item));
        }
        cJSON_Delete(arr);
    }

    void PersistQueueLocked() {
        cJSON* arr = cJSON_CreateArray();
        if (!arr) return;
        for (const auto& item : queue_) {
            cJSON* o = cJSON_CreateObject();
            if (!o) continue;
            cJSON_AddStringToObject(o, "id", item.id.c_str());
            cJSON_AddStringToObject(o, "agent", item.agent.c_str());
            cJSON_AddStringToObject(o, "agent_id", item.agent_id.c_str());
            cJSON_AddStringToObject(o, "title", item.title.c_str());
            cJSON_AddStringToObject(o, "message", item.message.c_str());
            cJSON* open = cJSON_CreateObject();
            cJSON_AddStringToObject(open, "kind", item.open_kind.c_str());
            cJSON_AddStringToObject(open, "url", item.open_url.c_str());
            cJSON_AddItemToObject(o, "open", open);
            if (!item.icon.empty()) {
                const std::string b64 = Base64Encode(item.icon);
                cJSON_AddStringToObject(o, "icon_rgb565_base64", b64.c_str());
            }
            cJSON_AddItemToArray(arr, o);
        }
        char* text = cJSON_PrintUnformatted(arr);
        cJSON_Delete(arr);
        if (!text) return;
        const auto dir = AppConfig::ConfigDirectory();
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        const auto path = dir / L"agent_queue.json";
        const auto temp = dir / L"agent_queue.json.tmp";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (out) out.write(text, static_cast<std::streamsize>(std::strlen(text)));
        }
        if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            std::error_code rename_ec;
            std::filesystem::rename(temp, path, rename_ec);
        }
        cJSON_free(text);
    }

    std::string PendingJson() {
        std::lock_guard lock(mutex_);
        if (queue_.empty()) return "{\"pending\":false}";
        const Item& item = queue_.front();
        cJSON* root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "type", "agent");
        cJSON_AddStringToObject(root, "id", item.id.c_str());
        cJSON_AddStringToObject(root, "agent", item.agent.c_str());
        cJSON_AddStringToObject(root, "title", item.title.c_str());
        cJSON_AddStringToObject(root, "message", item.message.c_str());
        cJSON_AddNumberToObject(root, "index", 1);
        cJSON_AddNumberToObject(root, "count", (double)queue_.size());
        cJSON_AddNumberToObject(root, "icon_chunks", item.icon.empty() ? 0 : 2);
        char* text = cJSON_PrintUnformatted(root);
        cJSON_Delete(root);
        if (!text) return "{\"pending\":false}";
        std::string json(text);
        cJSON_free(text);
        return json;
    }

    void UdpLoop() {
        uint8_t buffer[2048];
        auto last_broadcast = std::chrono::steady_clock::now() - std::chrono::seconds(10);
        while (running_) {
            timeval tv{0, 100000};
            fd_set set;
            FD_ZERO(&set);
            FD_SET(udp_socket_, &set);
            if (select(0, &set, nullptr, nullptr, &tv) > 0) {
                sockaddr_in peer{};
                int peer_len = sizeof(peer);
                int n = recvfrom(udp_socket_, (char*)buffer, sizeof(buffer), 0,
                                 (sockaddr*)&peer, &peer_len);
                if (n > 0) {
                    cJSON* root = cJSON_ParseWithLength((const char*)buffer, n);
                    if (root) {
                        const std::string type = JsonString(root, "type");
                        const std::string id = JsonString(root, "id");
                        const std::string device_id = JsonString(root, "device_id");
                        cJSON_Delete(root);
                        if (type == "agent.pending" || type == "agent.pending_request") {
                            if (!IsTargetDeviceId(device_id)) continue;
                            const std::string key = CanonicalDeviceId(device_id);
                            if (!key.empty()) device_addresses_[key] = peer;
                            SendCurrentTo(peer, device_id);
                            last_broadcast = std::chrono::steady_clock::now();
                        } else if (type == "ack" && IsTargetDeviceId(device_id)) {
                            Item done;
                            bool found = false;
                            {
                                std::lock_guard lock(mutex_);
                                if (!queue_.empty() && queue_.front().id == id) {
                                    done = queue_.front();
                                    queue_.erase(queue_.begin());
                                    PersistQueueLocked();
                                    found = true;
                                }
                            }
                            if (found) OpenTarget(done.open_kind, done.open_url);
                            last_broadcast = std::chrono::steady_clock::now() - std::chrono::seconds(10);
                        }
                    }
                }
            }
            if (std::chrono::steady_clock::now() - last_broadcast >= std::chrono::milliseconds(2500)) {
                BroadcastCurrent();
                last_broadcast = std::chrono::steady_clock::now();
            }
        }
    }

    bool IsTargetDeviceId(const std::string& id) const {
        if (target_device_ids_.empty()) return true;  /* backwards compatible */
        if (id.empty()) return false;
        return std::find(target_device_ids_.begin(), target_device_ids_.end(),
                         CanonicalDeviceId(id)) != target_device_ids_.end();
    }

    void SendCurrentTo(const sockaddr_in& addr, const std::string& device_id = std::string()) {
        Item item;
        int count = 0;
        {
            std::lock_guard lock(mutex_);
            if (queue_.empty()) return;
            item = queue_.front();
            count = (int)queue_.size();
        }
        cJSON* root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "type", "agent");
        if (!device_id.empty()) cJSON_AddStringToObject(root, "device_id", device_id.c_str());
        cJSON_AddStringToObject(root, "id", item.id.c_str());
        cJSON_AddStringToObject(root, "agent", item.agent.c_str());
        cJSON_AddStringToObject(root, "agent_id", item.agent_id.c_str());
        cJSON_AddStringToObject(root, "title", item.title.c_str());
        cJSON_AddStringToObject(root, "message", item.message.c_str());
        cJSON_AddNumberToObject(root, "index", 1);
        cJSON_AddNumberToObject(root, "count", count);
        cJSON_AddNumberToObject(root, "icon_chunks", item.icon.empty() ? 0 : 2);
        char* text = cJSON_PrintUnformatted(root);
        cJSON_Delete(root);
        if (!text) return;
        sendto(udp_socket_, text, (int)strlen(text), 0, (sockaddr*)&addr, sizeof(addr));
        cJSON_free(text);
        for (int i = 0; i < 2 && !item.icon.empty(); ++i) {
            uint8_t packet[8 + 1024] = {'A','I','V','S',2,(uint8_t)i,2,0};
            const int off = i * 1024;
            memcpy(packet + 8, item.icon.data() + off, 1024);
            sendto(udp_socket_, (const char*)packet, sizeof(packet), 0,
                   (sockaddr*)&addr, sizeof(addr));
        }
    }

    void BroadcastCurrent() {
        if (!target_device_ids_.empty()) {
            /* Unicast only to paired devices that have asked us from this LAN.
             * No 255.255.255.255 flood: other VoiceStick units on the same LAN
             * must never receive this client's reminder. */
            for (const auto& id : target_device_ids_) {
                auto it = device_addresses_.find(id);
                if (it != device_addresses_.end()) SendCurrentTo(it->second, id);
            }
            return;
        }
        /* Legacy fallback when no paired-device list exists. */
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(kDevicePort);
        addr.sin_addr.s_addr = htonl(INADDR_BROADCAST);
        SendCurrentTo(addr);
    }

    std::atomic<bool> running_{false};
    SOCKET http_socket_ = INVALID_SOCKET;
    SOCKET udp_socket_ = INVALID_SOCKET;
    std::thread session_thread_;
    std::thread http_thread_;
    std::thread udp_thread_;
    std::mutex mutex_;
    std::vector<Item> queue_;
    std::vector<std::string> allowed_agent_keys_;
    std::vector<std::string> target_device_ids_;
    std::map<std::string, sockaddr_in> device_addresses_;
};

AgentBridge::AgentBridge() : impl_(std::make_unique<Impl>()) {}
AgentBridge::~AgentBridge() = default;
bool AgentBridge::Start(uint16_t http_port, std::string* error,
                         const std::vector<std::string>& allowed_agents,
                         const std::vector<std::string>& target_device_ids) {
    running_ = impl_->Start(http_port, error, allowed_agents, target_device_ids);
    return running_;
}
void AgentBridge::Stop() {
    impl_->Stop();
    running_ = false;
}

} // namespace voicestick