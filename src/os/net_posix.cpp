// os/net.hpp on Linux and macOS (BSD sockets).
#include "os/net_sys.hpp"

#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>

#include <mbedtls/net_sockets.h>

namespace hml::os {

const int err_conn_refused = ECONNREFUSED;
const int err_host_unreach = EHOSTUNREACH;
const int err_net_unreach = ENETUNREACH;
const int err_timed_out = ETIMEDOUT;
const int err_udp_refused = ECONNREFUSED;
const unsigned min_connect_ms = 1000;

bool net_start() { return true; }

void socket_close(socket_t s) { ::close(s); }
void socket_shutdown(socket_t s) { shutdown(s, SHUT_RDWR); }
int last_error() { return errno; }

bool set_nonblocking(socket_t s, bool on)
{
    const int fl = fcntl(s, F_GETFL, 0);
    if(fl < 0) return false;
    return fcntl(s, F_SETFL, on ? (fl | O_NONBLOCK) : (fl & ~O_NONBLOCK)) == 0;
}

void set_recv_timeout(socket_t s, unsigned ms)
{
    timeval tv;
    tv.tv_sec = ms / 1000;
    tv.tv_usec = static_cast<suseconds_t>((ms % 1000) * 1000);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
}

void set_send_timeout(socket_t s, unsigned ms)
{
    timeval tv;
    tv.tv_sec = ms / 1000;
    tv.tv_usec = static_cast<suseconds_t>((ms % 1000) * 1000);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

void set_nodelay(socket_t s)
{
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
}

void set_keepalive(socket_t s, int idle_s, int interval_s, int count)
{
    int on = 1;
    setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof(on));
#ifdef TCP_KEEPIDLE
    setsockopt(s, IPPROTO_TCP, TCP_KEEPIDLE, &idle_s, sizeof(idle_s));
#else
    (void)idle_s;
#endif
#ifdef TCP_KEEPINTVL
    setsockopt(s, IPPROTO_TCP, TCP_KEEPINTVL, &interval_s, sizeof(interval_s));
#else
    (void)interval_s;
#endif
#ifdef TCP_KEEPCNT
    setsockopt(s, IPPROTO_TCP, TCP_KEEPCNT, &count, sizeof(count));
#else
    (void)count;
#endif
}

void set_listen_options(socket_t s)
{
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
}

int wait_readable(socket_t s, int ms)
{
    fd_set r;
    FD_ZERO(&r);
    FD_SET(s, &r);
    timeval tv{ ms / 1000, (ms % 1000) * 1000 };
    return select(s + 1, &r, nullptr, nullptr, &tv);
}

int socket_connect_within(socket_t s, const void* addr, int addrlen, unsigned timeout_ms, const std::function<bool()>& keep_going)
{
    const int fl = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, fl | O_NONBLOCK);
    const int rc = ::connect(s, static_cast<const sockaddr*>(addr), static_cast<socklen_t>(addrlen));
    int err = rc == 0 ? 0 : errno;
    if(rc != 0 && err == EINPROGRESS) {
        err = ETIMEDOUT;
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
            const int n = select(s + 1, nullptr, &wr, &ex, &tv);
            if(n == 0) continue;
            if(n < 0) break;
            int so = 0;
            socklen_t sl = sizeof so;
            getsockopt(s, SOL_SOCKET, SO_ERROR, &so, &sl);
            err = so;
            break;
        }
    }
    fcntl(s, F_SETFL, fl);
    return err;
}

bool tcp_port_free_v4(std::uint16_t port)
{
    mbedtls_net_context probe;                                 // SO_REUSEADDR, as open62541 binds
    mbedtls_net_init(&probe);
    const int r = mbedtls_net_bind(&probe, "0.0.0.0", std::to_string(port).c_str(), MBEDTLS_NET_PROTO_TCP);
    mbedtls_net_free(&probe);
    return r == 0;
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
    ifaddrs* list = nullptr;
    if(getifaddrs(&list) == 0) {
        for(ifaddrs* a = list; a; a = a->ifa_next) {
            if(!a->ifa_addr || a->ifa_addr->sa_family != AF_INET) continue;
            if(a->ifa_flags & IFF_LOOPBACK) continue;
            char txt[INET_ADDRSTRLEN] = "";
            auto* sin = reinterpret_cast<sockaddr_in*>(a->ifa_addr);
            if(inet_ntop(AF_INET, &sin->sin_addr, txt, sizeof(txt))) ips.push_back(std::string(txt) + " (" + a->ifa_name + ")");
        }
        freeifaddrs(list);
    }
    return ips;
}

} // namespace hml::os
