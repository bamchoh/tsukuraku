// The sockets of the OS layer (src/os/net.hpp, issue #1005 stage 1): start, a connect with a time limit to a port that
// listens and to one that does not, non-blocking. On 127.0.0.1 only, each wait short (a small test).
#include <doctest.h>
#include "os/net_sys.hpp"

#include <chrono>
#include <cstring>

using namespace hml;
using Clock = std::chrono::steady_clock;

namespace {

long long ms_since(Clock::time_point t0) { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count(); }

// A socket that listens on 127.0.0.1, on a port the system chose.
struct Listener {
    os::socket_t s = os::invalid_socket;
    sockaddr_in addr{};
    Listener()
    {
        s = ::socket(AF_INET, SOCK_STREAM, 0);
        REQUIRE(s != os::invalid_socket);
        os::set_listen_options(s);
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        REQUIRE(::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
        REQUIRE(::listen(s, 4) == 0);
        socklen_t len = sizeof(addr);
        REQUIRE(::getsockname(s, reinterpret_cast<sockaddr*>(&addr), &len) == 0);
    }
    ~Listener() { if(s != os::invalid_socket) os::socket_close(s); }
};

} // namespace

TEST_CASE("os net: start, and a connect within a time limit to a port that listens")
{
    REQUIRE(os::net_start());
    CHECK(os::net_start());                                    // (again: still true)
    Listener l;
    const os::socket_t c = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(c != os::invalid_socket);
    const auto t0 = Clock::now();
    CHECK(os::socket_connect_within(c, &l.addr, static_cast<int>(sizeof(l.addr)), 1000) == 0);
    CHECK(ms_since(t0) < 1000);
    // the listener has it; a byte sent is read on the other side
    REQUIRE(os::wait_readable(l.s, 500) > 0);
    sockaddr_in peer{};
    socklen_t len = sizeof(peer);
    const os::socket_t a = ::accept(l.s, reinterpret_cast<sockaddr*>(&peer), &len);
    REQUIRE(a != os::invalid_socket);
    os::set_nodelay(c);
    os::set_send_timeout(c, 500);
    os::set_recv_timeout(a, 500);
    CHECK(::send(c, "x", 1, 0) == 1);
    CHECK(os::wait_readable(a, 500) > 0);
    char b = 0;
    CHECK(::recv(a, &b, 1, 0) == 1);
    CHECK(b == 'x');
    CHECK(os::wait_readable(a, 0) == 0);                       // (nothing more)
    os::socket_close(a);
    os::socket_close(c);
}

TEST_CASE("os net: a port another program listens on is not free, and is when it stopped")
{
    REQUIRE(os::net_start());
    uint16_t port = 0;
    {
        Listener l;
        port = ntohs(l.addr.sin_port);
        CHECK_FALSE(os::tcp_port_free_v4(port));
    }
    CHECK(os::tcp_port_free_v4(port));
}

TEST_CASE("os net: a connect to a port where nothing listens fails at once")
{
    REQUIRE(os::net_start());
    sockaddr_in addr{};
    {
        Listener l;                                            // (a port that was free a moment ago: closed again)
        addr = l.addr;
    }
    const os::socket_t c = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(c != os::invalid_socket);
    const auto t0 = Clock::now();
    // (Windows says "refused" only after about 2 s - os::min_connect_ms: within 300 ms it is "no answer")
    const int err = os::socket_connect_within(c, &addr, static_cast<int>(sizeof(addr)), 300);
    CHECK(ms_since(t0) < 1000);
    CHECK(err != 0);
    CHECK((err == os::err_conn_refused || err == os::err_timed_out));
#ifndef _WIN32
    CHECK(err == os::err_conn_refused);
#endif
    os::socket_close(c);
}

TEST_CASE("os net: keep_going ends the wait of a connect")
{
    REQUIRE(os::net_start());
    sockaddr_in addr{};
    {
        Listener l;
        addr = l.addr;
    }
    const os::socket_t c = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(c != os::invalid_socket);
    // stopped at once: no wait; the error is "timed out" or (when the OS answered before the first ask) "refused"
    const int err = os::socket_connect_within(c, &addr, static_cast<int>(sizeof(addr)), 5000, [] { return false; });
    CHECK((err == os::err_timed_out || err == os::err_conn_refused));
    os::socket_close(c);
}

TEST_CASE("os net: non-blocking: a read with nothing there returns at once")
{
    REQUIRE(os::net_start());
    Listener l;
    const os::socket_t c = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(c != os::invalid_socket);
    REQUIRE(os::socket_connect_within(c, &l.addr, static_cast<int>(sizeof(l.addr)), 1000) == 0);
    REQUIRE(os::wait_readable(l.s, 500) > 0);
    const os::socket_t a = ::accept(l.s, nullptr, nullptr);
    REQUIRE(a != os::invalid_socket);
    CHECK(os::set_nonblocking(c, true));
    char b = 0;
    const auto t0 = Clock::now();
    CHECK(::recv(c, &b, 1, 0) < 0);                             // (would block: no wait)
    CHECK(ms_since(t0) < 200);
    CHECK(os::set_nonblocking(c, false));
    os::set_recv_timeout(c, 100);                              // blocking again: waits for the time limit
    CHECK(::recv(c, &b, 1, 0) < 0);
    CHECK(ms_since(t0) >= 50);
    os::socket_shutdown(a);                                    // the peer ends: a read sees the end
    CHECK(os::wait_readable(c, 500) > 0);
    CHECK(::recv(c, &b, 1, 0) == 0);
    os::socket_close(a);
    os::socket_close(c);
}
