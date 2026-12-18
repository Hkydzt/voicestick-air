#include "release_update.h"

#include "cJSON.h"

#include <Windows.h>
#include <winhttp.h>

#include <cstdlib>
#include <string>
#include <utility>

namespace voicestick {
namespace {

std::wstring WideFromUtf8(std::string_view text) {
    if (text.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), n);
    return out;
}

std::string JsonString(const cJSON* root, const char* key) {
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(root, key);
    return cJSON_IsString(item) && item->valuestring ? item->valuestring : "";
}

std::string FetchUrl(const std::wstring& url, std::string& error) {
    URL_COMPONENTSW parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = (DWORD)-1;
    parts.dwHostNameLength = (DWORD)-1;
    parts.dwUrlPathLength = (DWORD)-1;
    parts.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(url.c_str(), (DWORD)url.size(), 0, &parts)) {
        error = "更新服务器地址无效。";
        return {};
    }
    std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
    path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    HINTERNET session = WinHttpOpen(L"VoiceStick/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { error = "无法启动更新检查网络会话。"; return {}; }
    WinHttpSetTimeouts(session, 5000, 10000, 10000, 15000);
    HINTERNET connect = WinHttpConnect(session, host.c_str(), parts.nPort, 0);
    if (!connect) { WinHttpCloseHandle(session); error = "无法连接更新服务器。"; return {}; }
    HINTERNET request = WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!request) { WinHttpCloseHandle(connect); WinHttpCloseHandle(session); error = "无法创建更新检查请求。"; return {}; }
    const wchar_t* headers = L"User-Agent: VoiceStick\r\nAccept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\nCache-Control: no-cache\r\n";
    std::string body;
    if (!WinHttpSendRequest(request, headers, (DWORD)-1, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request, nullptr)) {
        error = "无法获取最新版本信息。";
    } else {
        DWORD status = 0, status_size = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX);
        if (status < 200 || status >= 300) {
            error = "更新服务器返回 HTTP " + std::to_string(status) + "。";
        } else {
            for (;;) {
                DWORD available = 0;
                if (!WinHttpQueryDataAvailable(request, &available) || available == 0) break;
                std::string chunk(available, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(request, chunk.data(), available, &read) || read == 0) break;
                chunk.resize(read);
                body += chunk;
            }
        }
    }
    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return body;
}

}  // namespace

std::optional<LatestReleaseInfo> ParseLatestReleaseInfo(std::string_view json) {
    const std::string text(json);
    cJSON* root = cJSON_Parse(text.c_str());
    if (!root || !cJSON_IsObject(root)) { if (root) cJSON_Delete(root); return std::nullopt; }
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "draft")) ||
        cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "prerelease"))) {
        cJSON_Delete(root);
        return std::nullopt;
    }
    std::string tag = JsonString(root, "tag_name");
    std::string html = JsonString(root, "html_url");
    cJSON_Delete(root);
    if (tag.size() > 1 && (tag[0] == 'v' || tag[0] == 'V')) tag.erase(0, 1);
    if (tag.empty()) return std::nullopt;
    if (html.empty()) html = "https://github.com/Hkydzt/voicestick-air/releases/tag/v" + tag;
    return LatestReleaseInfo{std::move(tag), std::move(html)};
}

std::optional<LatestReleaseInfo> FetchLatestReleaseInfo(std::string& error) {
    const std::wstring url = L"https://api.github.com/repos/Hkydzt/voicestick-air/releases/latest";
    auto body = FetchUrl(url, error);
    if (!error.empty() || body.empty()) return std::nullopt;
    auto info = ParseLatestReleaseInfo(body);
    if (!info) error = "最新版本信息格式无效。";
    return info;
}

}  // namespace voicestick
