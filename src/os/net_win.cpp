// os/net.hpp on Windows (Winsock).
#include "os/net_sys.hpp"

#include <mbedtls/net_sockets.h>

#include <mutex>

namespace hml::os {

const int err_conn_refused = WSAECONNREFUSED;
const int err_host_unreach = WSAEHOSTUNREACH;
const int err_net_unreach = WSAENETUNREACH;
const int err_timed_out = WSAETIMEDOUT;
const int err_udp_refused = WSAECONNRESET;
const unsigned min_connect_ms = 2500;

bool net_start()
{
    static std::mutex mu;
    static bool started = false;
    std::lock_guard<std::mutex> lock(mu);
    if(!started) {
        WSADATA wsa;
        started = WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
    }
    return started;
}

void socket_close(socket_t s) { closesocket(s); }
void socket_shutdown(socket_t s) { shutdown(s, SD_BOTH); }
int last_error() { return WSAGetLastError(); }

bool set_nonblocking(socket_t s, bool on)
{
    u_long nb = on ? 1 : 0;
    return ioctlsocket(s, FIONBIO, &nb) == 0;
}

void set_recv_timeout(socket_t s, unsigned ms)
{
    DWORD tv = ms;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
}

void set_send_timeout(socket_t s, unsigned ms)
{
    DWORD tv = ms;
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
}

void set_nodelay(socket_t s)
{
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
}

void set_keepalive(socket_t s, int idle_s, int interval_s, int count)
{
    DWORD on = 1;
    setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, reinterpret_cast<const char*>(&on), sizeof(on));
#ifdef TCP_KEEPIDLE
    DWORD idle = static_cast<DWORD>(idle_s);
    setsockopt(s, IPPROTO_TCP, TCP_KEEPIDLE, reinterpret_cast<const char*>(&idle), sizeof(idle));
#else
    (void)idle_s;
#endif
#ifdef TCP_KEEPINTVL
    DWORD intvl = static_cast<DWORD>(interval_s);
    setsockopt(s, IPPROTO_TCP, TCP_KEEPINTVL, reinterpret_cast<const char*>(&intvl), sizeof(intvl));
#else
    (void)interval_s;
#endif
#ifdef TCP_KEEPCNT
    DWORD cnt = static_cast<DWORD>(count);
    setsockopt(s, IPPROTO_TCP, TCP_KEEPCNT, reinterpret_cast<const char*>(&cnt), sizeof(cnt));
#else
    (void)count;
#endif
}

void set_listen_options(socket_t s)
{
    BOOL excl = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&excl), sizeof(excl));
}

int wait_readable(socket_t s, int ms)
{
    fd_set r;
    FD_ZERO(&r);
    FD_SET(s, &r);
    timeval tv{ ms / 1000, (ms % 1000) * 1000 };
    return select(static_cast<int>(s) + 1, &r, nullptr, nullptr, &tv);
}

int socket_connect_within(socket_t s, const void* addr, int addrlen, unsigned timeout_ms, const std::function<bool()>& keep_going)
{
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    const int rc = ::connect(s, static_cast<const sockaddr*>(addr), addrlen);
    int err = rc == 0 ? 0 : WSAGetLastError();
    if(rc != 0 && (err == WSAEWOULDBLOCK || err == WSAEINPROGRESS)) {
        err = WSAETIMEDOUT;
        // (in slices of 50 ms when it can be stopped; else one wait)
        const unsigned slice = keep_going ? 50u : timeout_ms;
        for(unsigned waited = 0; waited < timeout_ms; waited += slice) {
            if(keep_going && !keep_going()) break;
            const unsigned ms = timeout_ms - waited < slice ? timeout_ms - waited : slice;
            fd_set wr, ex;
            FD_ZERO(&wr); FD_ZERO(&ex);
            FD_SET(s, &wr); FD_SET(s, &ex);
            timeval tv;
            tv.tv_sec = static_cast<long>(ms / 1000);
            tv.tv_usec = static_cast<long>((ms % 1000) * 1000);
            const int n = select(static_cast<int>(s) + 1, nullptr, &wr, &ex, &tv);
            if(n == 0) continue;
            if(n < 0) break;
            int so = 0;
            int sl = sizeof so;
            getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&so), &sl);
            err = so;
            break;
        }
    }
    nb = 0;
    ioctlsocket(s, FIONBIO, &nb);
    return err;
}

bool tcp_port_free_v4(std::uint16_t port)
{
    // SO_REUSEADDR on Windows would take a port over from its holder: ask with SO_EXCLUSIVEADDRUSE
    mbedtls_net_context init;                                  // (mbedTLS starts Winsock)
    mbedtls_net_init(&init);
    mbedtls_net_free(&init);
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if(s == INVALID_SOCKET) return true;                       // (cannot ask: let open62541 try)
    BOOL one = TRUE;
    ::setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&one), sizeof(one));
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    const bool ok = ::bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0;
    ::closesocket(s);
    return ok;
}

std::string host_name()
{
    char host[256] = "";
    if(gethostname(host, sizeof(host) - 1) != 0) return "";
    return host;
}

std::vector<std::string> local_ipv4_addresses()
{
    std::vector<std::string> ips;
    net_start();
    char host[256] = "";
    if(gethostname(host, sizeof(host)) == 0) {
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo* res = nullptr;
        if(getaddrinfo(host, nullptr, &hints, &res) == 0) {
            for(addrinfo* ai = res; ai; ai = ai->ai_next) {
                char txt[INET_ADDRSTRLEN] = "";
                auto* sin = reinterpret_cast<sockaddr_in*>(ai->ai_addr);
                if(inet_ntop(AF_INET, &sin->sin_addr, txt, sizeof(txt))) ips.push_back(txt);
            }
            freeaddrinfo(res);
        }
    }
    return ips;
}

} // namespace hml::os
