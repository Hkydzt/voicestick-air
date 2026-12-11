#include "mouse_udp.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <Windows.h>

#include <cstdio>
#include <cstring>
#include <vector>

namespace voicestick {

namespace {

bool IsPrivateIpv4(std::uint32_t host) {
    const unsigned a = (host >> 24) & 0xFF, b = (host >> 16) & 0xFF;
    if (a == 10) return true;
    if (a == 192 && b == 168) return true;
    if (a == 172 && b >= 16 && b <= 31) return true;
    return false;
}

bool FindLocalIpv4(std::string* ip) {
    ULONG size = 0;
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    if (GetAdaptersAddresses(AF_INET, flags, nullptr, nullptr, &size) != ERROR_BUFFER_OVERFLOW) return false;
    std::vector<unsigned char> buf(size);
    auto* addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    if (GetAdaptersAddresses(AF_INET, flags, nullptr, addrs, &size) != NO_ERROR) return false;
    auto read = [](const IP_ADAPTER_ADDRESSES* a, std::string* out) -> bool {
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            if (!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family != AF_INET) continue;
            auto* sin = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
            const std::uint32_t host = ntohl(sin->sin_addr.s_addr);
            if ((host >> 24) == 127) continue;
            if ((host >> 16) == 0xA9FE) continue;
            if ((host & 0xFFFE0000u) == 0xC6120000u) continue;  // 198.18/15
            if ((host & 0xFFC00000u) == 0x64400000u) continue;  // 100.64/10
            char t[INET_ADDRSTRLEN] = {0};
            if (inet_ntop(AF_INET, &sin->sin_addr, t, sizeof(t))) { *out = t; return true; }
        }
        return false;
    };
    for (auto* a = addrs; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK || a->IfType == IF_TYPE_TUNNEL || a->IfType == IF_TYPE_PPP) continue;
        std::string cand;
        if (read(a, &cand) && IsPrivateIpv4(ntohl(inet_addr(cand.c_str())))) { *ip = cand; return true; }
    }
    for (auto* a = addrs; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        if (read(a, ip)) return true;
    }
    return false;
}

}  // namespace

MouseUdpServer::~MouseUdpServer() { Stop(); }

bool MouseUdpServer::Start(std::string* ip, int* port, std::string* error) {
    Stop();
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);

    SOCKET s = INVALID_SOCKET;
    int chosen = 0;
    for (int p = 47823; p < 47843; ++p) {
        s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s == INVALID_SOCKET) break;
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(static_cast<u_short>(p));
        if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) { chosen = p; break; }
        closesocket(s);
        s = INVALID_SOCKET;
    }
    if (s == INVALID_SOCKET || chosen == 0) {
        if (error) *error = "无法绑定 UDP 端口（防火墙或占用）。";
        return false;
    }
    std::string local;
    if (!FindLocalIpv4(&local)) {
        if (error) *error = "找不到本机局域网 IP。";
        closesocket(s);
        return false;
    }
    sock_ = static_cast<std::uintptr_t>(s);
    port_ = chosen;
    if (ip) *ip = local;
    if (port) *port = chosen;
    running_ = true;
    thread_ = std::thread(&MouseUdpServer::Loop, this);
    return true;
}

void MouseUdpServer::Stop() {
    running_ = false;
    if (sock_ != static_cast<std::uintptr_t>(~0ull)) {
        closesocket(static_cast<SOCKET>(sock_));
        sock_ = static_cast<std::uintptr_t>(~0ull);
    }
    if (thread_.joinable()) thread_.join();
}

void MouseUdpServer::Loop() {
    SOCKET s = static_cast<SOCKET>(sock_);
    unsigned char buf[64];
    while (running_) {
        sockaddr_in from{};
        int fromlen = sizeof(from);
        const int n = recvfrom(s, reinterpret_cast<char*>(buf), sizeof(buf), 0,
                               reinterpret_cast<sockaddr*>(&from), &fromlen);
        if (n < 5) {
            if (!running_) break;
            continue;
        }
        const int type = buf[0];
        const std::int16_t a = static_cast<std::int16_t>(buf[1] | (buf[2] << 8));
        const std::int16_t b = static_cast<std::int16_t>(buf[3] | (buf[4] << 8));
        if (on_event) on_event(type, a, b);
    }
}

}  // namespace voicestick
