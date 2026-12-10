#include "http_server.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <Windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace voicestick {

namespace {

std::string RandomToken() {
    std::random_device rd;
    std::mt19937_64 gen((static_cast<std::uint64_t>(rd()) << 32) ^ rd());
    std::uniform_int_distribution<int> dist(0, 15);
    static const char kHex[] = "0123456789abcdef";
    std::string token;
    token.reserve(16);
    for (int i = 0; i < 16; ++i) token.push_back(kHex[dist(gen)]);
    return token;
}

// Returns a usable (non-loopback, non-link-local) IPv4 address for the
// adapter, or false when it has none.
bool AdapterIpv4(const IP_ADAPTER_ADDRESSES* adapter, std::string* ip) {
    for (auto* unicast = adapter->FirstUnicastAddress; unicast; unicast = unicast->Next) {
        if (!unicast->Address.lpSockaddr) continue;
        if (unicast->Address.lpSockaddr->sa_family != AF_INET) continue;
        auto* sin = reinterpret_cast<sockaddr_in*>(unicast->Address.lpSockaddr);
        const std::uint32_t host_ip = ntohl(sin->sin_addr.s_addr);
        if ((host_ip >> 24) == 127) continue;                 // loopback
        if ((host_ip >> 16) == 0xA9FE) continue;              // 169.254.0.0/16 link-local
        if ((host_ip & 0xFFFE0000u) == 0xC6120000u) continue;  // 198.18.0.0/15 (VPN fake-ip)
        if ((host_ip & 0xFFC00000u) == 0x64400000u) continue;  // 100.64.0.0/10 (CGNAT/VPN)
        char text[INET_ADDRSTRLEN] = {0};
        if (inet_ntop(AF_INET, &sin->sin_addr, text, sizeof(text))) {
            *ip = text;
            return true;
        }
    }
    return false;
}

// True when the adapter has a real IPv4 default gateway (excludes Hyper-V /
// VirtualBox / VMware host-only adapters, which have no default gateway).
bool HasIpv4Gateway(const IP_ADAPTER_ADDRESSES* adapter) {
    for (auto* gw = adapter->FirstGatewayAddress; gw; gw = gw->Next) {
        if (!gw->Address.lpSockaddr) continue;
        if (gw->Address.lpSockaddr->sa_family != AF_INET) continue;
        auto* sin = reinterpret_cast<sockaddr_in*>(gw->Address.lpSockaddr);
        const std::uint32_t host_ip = ntohl(sin->sin_addr.s_addr);
        if (host_ip == 0 || (host_ip >> 16) == 0xA9FE) continue;
        return true;
    }
    return false;
}

bool IsPrivateIpv4(const std::string& ip) {
    unsigned a = 0, b = 0, c = 0, d = 0;
    if (std::sscanf(ip.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return false;
    if (a == 10) return true;                          // 10.0.0.0/8
    if (a == 192 && b == 168) return true;             // 192.168.0.0/16
    if (a == 172 && b >= 16 && b <= 31) return true;   // 172.16.0.0/12
    return false;
}

bool FindLocalIpv4(std::string* ip) {
    ULONG size = 0;
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER |
                       GAA_FLAG_INCLUDE_GATEWAYS;
    if (GetAdaptersAddresses(AF_INET, flags, nullptr, nullptr, &size) != ERROR_BUFFER_OVERFLOW) {
        return false;
    }
    std::vector<unsigned char> buffer(size);
    auto* addresses = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    if (GetAdaptersAddresses(AF_INET, flags, nullptr, addresses, &size) != NO_ERROR) {
        return false;
    }

    auto usable = [](const IP_ADAPTER_ADDRESSES* a) {
        if (a->OperStatus != IfOperStatusUp) return false;
        if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) return false;
        if (a->IfType == IF_TYPE_TUNNEL) return false;   // VPN / Clash TUN
        if (a->IfType == IF_TYPE_PPP) return false;      // PPP/VPN dial-up
        return true;
    };
    std::string cand;
    // 1) Up + real gateway + private LAN address (the ideal case).
    for (auto* a = addresses; a; a = a->Next) {
        if (!usable(a) || !HasIpv4Gateway(a)) continue;
        if (AdapterIpv4(a, &cand) && IsPrivateIpv4(cand)) { *ip = cand; return true; }
    }
    // 2) Up + real gateway (any address).
    for (auto* a = addresses; a; a = a->Next) {
        if (!usable(a) || !HasIpv4Gateway(a)) continue;
        if (AdapterIpv4(a, &cand)) { *ip = cand; return true; }
    }
    // 3) Up + private LAN address (no gateway reported).
    for (auto* a = addresses; a; a = a->Next) {
        if (!usable(a)) continue;
        if (AdapterIpv4(a, &cand) && IsPrivateIpv4(cand)) { *ip = cand; return true; }
    }
    // 4) Any usable address.
    for (auto* a = addresses; a; a = a->Next) {
        if (!usable(a)) continue;
        if (AdapterIpv4(a, &cand)) { *ip = cand; return true; }
    }
    return false;
}

bool ReadFileBytes(const std::wstring& path, std::vector<unsigned char>* out, std::string* error) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        if (error) *error = "无法打开固件文件。";
        return false;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(handle, &size) || size.QuadPart <= 0) {
        CloseHandle(handle);
        if (error) *error = "固件文件为空。";
        return false;
    }
    out->resize(static_cast<std::size_t>(size.QuadPart));
    DWORD read = 0;
    const BOOL ok = ReadFile(handle, out->data(), static_cast<DWORD>(out->size()), &read, nullptr);
    CloseHandle(handle);
    if (!ok || read != out->size()) {
        if (error) *error = "读取固件文件失败。";
        return false;
    }
    return true;
}

bool SendAll(SOCKET socket, const char* data, std::size_t size) {
    std::size_t sent = 0;
    while (sent < size) {
        const int chunk = static_cast<int>(std::min<std::size_t>(size - sent, 1 << 20));
        const int n = send(socket, data + sent, chunk, 0);
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

} // namespace

LocalHttpServer::~LocalHttpServer() { Stop(); }

bool LocalHttpServer::Start(const std::wstring& file_path, std::string* url, std::string* error) {
    Stop();
    if (!ReadFileBytes(file_path, &file_bytes_, error)) return false;

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        if (error) *error = "初始化网络失败。";
        return false;
    }
    wsa_started_ = true;

    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET) {
        if (error) *error = "无法创建网络套接字。";
        WSACleanup();
        wsa_started_ = false;
        return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = 0;
    if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        if (error) *error = "无法绑定网络端口。";
        closesocket(listener);
        WSACleanup();
        wsa_started_ = false;
        return false;
    }
    if (listen(listener, SOMAXCONN) == SOCKET_ERROR) {
        if (error) *error = "无法监听网络端口。";
        closesocket(listener);
        WSACleanup();
        wsa_started_ = false;
        return false;
    }

    sockaddr_in bound{};
    int bound_len = sizeof(bound);
    if (getsockname(listener, reinterpret_cast<sockaddr*>(&bound), &bound_len) == SOCKET_ERROR) {
        if (error) *error = "无法获取网络端口。";
        closesocket(listener);
        WSACleanup();
        wsa_started_ = false;
        return false;
    }
    const int port = ntohs(bound.sin_port);

    std::string local_ip;
    if (!FindLocalIpv4(&local_ip)) {
        if (error) *error = "未找到可用的局域网 IPv4 地址。";
        closesocket(listener);
        WSACleanup();
        wsa_started_ = false;
        return false;
    }

    const std::string token = RandomToken();
    expected_path_ = "/" + token + ".bin";
    listen_socket_ = static_cast<std::uintptr_t>(listener);
    running_.store(true);
    if (url) *url = "http://" + local_ip + ":" + std::to_string(port) + expected_path_;
    thread_ = std::thread(&LocalHttpServer::ServeLoop, this);
    return true;
}

void LocalHttpServer::Stop() {
    running_.store(false);
    const auto listener = static_cast<SOCKET>(listen_socket_);
    if (listener != INVALID_SOCKET) {
        closesocket(listener);
        listen_socket_ = static_cast<std::uintptr_t>(~0ull);
    }
    if (thread_.joinable()) thread_.join();
    if (wsa_started_) {
        WSACleanup();
        wsa_started_ = false;
    }
    file_bytes_.clear();
    file_bytes_.shrink_to_fit();
}

void LocalHttpServer::ServeLoop() {
    const SOCKET listener = static_cast<SOCKET>(listen_socket_);
    while (running_.load()) {
        fd_set read_set;
        FD_ZERO(&read_set);
        FD_SET(listener, &read_set);
        timeval timeout{};
        timeout.tv_sec = 0;
        timeout.tv_usec = 200000;
        const int ready = select(0, &read_set, nullptr, nullptr, &timeout);
        if (!running_.load()) break;
        if (ready <= 0) continue;
        const SOCKET client = accept(listener, nullptr, nullptr);
        if (client == INVALID_SOCKET) continue;
        HandleClient(static_cast<std::uintptr_t>(client));
        closesocket(client);
    }
}

void LocalHttpServer::HandleClient(std::uintptr_t client_socket) {
    const SOCKET client = static_cast<SOCKET>(client_socket);
    const int nodelay = 1;
    setsockopt(client, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nodelay),
               sizeof(nodelay));
    const int sndbuf = 1 << 20;  // 1 MiB: keep the pipe full for fast bulk transfer.
    setsockopt(client, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&sndbuf),
               sizeof(sndbuf));
    const DWORD io_timeout_ms = 10000;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&io_timeout_ms),
               sizeof(io_timeout_ms));
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&io_timeout_ms),
               sizeof(io_timeout_ms));
    char buffer[8192] = {0};
    const int received = recv(client, buffer, sizeof(buffer) - 1, 0);
    if (received <= 0) return;

    std::string request(buffer, static_cast<std::size_t>(received));
    std::string method;
    std::string path;
    {
        const auto line_end = request.find("\r\n");
        const std::string request_line =
            line_end == std::string::npos ? request : request.substr(0, line_end);
        const auto first_space = request_line.find(' ');
        if (first_space == std::string::npos) return;
        method = request_line.substr(0, first_space);
        const auto second_space = request_line.find(' ', first_space + 1);
        path = request_line.substr(first_space + 1,
                                   second_space == std::string::npos
                                       ? std::string::npos
                                       : second_space - first_space - 1);
    }
    const auto query = path.find('?');
    if (query != std::string::npos) path = path.substr(0, query);

    if (method != "GET" || path != expected_path_) {
        const char* not_found =
            "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        SendAll(client, not_found, std::strlen(not_found));
        return;
    }

    const std::string header =
        "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: " +
        std::to_string(file_bytes_.size()) + "\r\nConnection: close\r\n\r\n";
    if (!SendAll(client, header.data(), header.size())) return;
    if (!file_bytes_.empty()) {
        SendAll(client, reinterpret_cast<const char*>(file_bytes_.data()), file_bytes_.size());
    }
}

} // namespace voicestick
