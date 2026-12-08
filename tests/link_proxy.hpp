// A TCP relay between a driver and the fake device of a test (127.0.0.1): the driver connects to the relay, the relay to
// the device. It can make the device go away (every connection is dropped and new ones are refused) and come back, and it
// can make the device answer slowly (what the device sends is held that long) - for any TCP driver, whatever its fake
// device knows (tests/reconnect_read_first.hpp).
#pragma once
#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif
#include <doctest.h>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace hmltest {

class LinkProxy {
public:
#ifdef _WIN32
    using Sock = SOCKET;
    static constexpr Sock kNone = INVALID_SOCKET;
    static void close_it(Sock s) { closesocket(s); }
    static void cut(Sock s) { shutdown(s, SD_BOTH); }
#else
    using Sock = int;
    static constexpr Sock kNone = -1;
    static void close_it(Sock s) { close(s); }
    static void cut(Sock s) { shutdown(s, SHUT_RDWR); }
#endif
#ifdef MSG_NOSIGNAL
    static constexpr int kSendFlags = MSG_NOSIGNAL;           // (a side that is gone is an error here, not a SIGPIPE)
#else
    static constexpr int kSendFlags = 0;
#endif

    explicit LinkProxy(uint16_t target) : target_(target)
    {
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
        listen_ = open_listen(0);
        REQUIRE(listen_ != kNone);
        sockaddr_in a{};
        socklen_t len = sizeof(a);
        REQUIRE(getsockname(listen_, reinterpret_cast<sockaddr*>(&a), &len) == 0);
        port_ = ntohs(a.sin_port);
        running_ = true;
        accept_ = std::thread([this] { run(); });
    }
    ~LinkProxy()
    {
        running_ = false;
        if(accept_.joinable()) accept_.join();
        drop();
        std::vector<std::thread> pumps;
        { std::lock_guard<std::mutex> l(mu_); pumps.swap(pumps_); }
        for(std::thread& t : pumps) if(t.joinable()) t.join();
        { std::lock_guard<std::mutex> l(mu_); for(Sock s : open_) close_it(s); open_.clear(); }
        if(listen_ != kNone) close_it(listen_);
    }
    LinkProxy(const LinkProxy&) = delete;
    LinkProxy& operator=(const LinkProxy&) = delete;

    uint16_t port() const { return port_; }
    // true: the device is away - the connections are dropped, and a new one is refused (nobody listens on the port).
    // false: back, on the same port.
    void away(bool on)
    {
        away_ = on;
        if(on) drop();
    }
    // What the device sends reaches the driver `ms` later (0: at once).
    void slow(int ms) { slow_ms_ = ms; }
    int connections() const { return connections_.load(); }
    // true: a connection is taken and closed at once (a server that refuses it after the TCP handshake)
    void close_at_accept(bool on) { close_at_accept_ = on; }
    int accepted() const { return accepted_.load(); }                // (the TCP connections taken, closed at once or not)
    // What the device sends, in frames: frame(buf) says how long the frame at the start of buf is (0: not all of it is
    // there yet); a frame for which drop(frame) says true is not passed on - a device that stops answering one kind of
    // request and answers the others; drop may also change the frame it passes on. Set before the driver connects.
    void filter_answers(std::function<size_t(const std::string&)> frame, std::function<bool(std::string&)> drop)
    {
        std::lock_guard<std::mutex> l(mu_);
        frame_ = std::move(frame);
        drop_ = std::move(drop);
    }

private:
    static sockaddr_in loopback(uint16_t port)
    {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = htons(port);
        return a;
    }
    static bool readable(Sock s, int ms)
    {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(s, &set);
        timeval tv{ 0, ms * 1000 };
        return select(static_cast<int>(s + 1), &set, nullptr, nullptr, &tv) > 0;
    }
    void drop()
    {
        std::lock_guard<std::mutex> l(mu_);
        for(Sock s : open_) cut(s);
    }
    static Sock open_listen(uint16_t port)
    {
        Sock s = socket(AF_INET, SOCK_STREAM, 0);
        if(s == kNone) return kNone;
        int yes = 1;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
        sockaddr_in a = loopback(port);
        if(bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0 || listen(s, 4) != 0) { close_it(s); return kNone; }
        return s;
    }
    void run()
    {
        while(running_) {
            if(away_) {                                  // (a connection is refused, not taken and closed: no "connected" for a moment)
                if(listen_ != kNone) { close_it(listen_); listen_ = kNone; }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            if(listen_ == kNone) {
                listen_ = open_listen(port_);
                if(listen_ == kNone) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); continue; }
            }
            if(!readable(listen_, 20)) continue;
            Sock c = accept(listen_, nullptr, nullptr);
            if(c == kNone) continue;
            accepted_++;
            if(away_ || close_at_accept_) { close_it(c); continue; }
            Sock d = socket(AF_INET, SOCK_STREAM, 0);
            sockaddr_in a = loopback(target_);
            if(d == kNone || connect(d, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) {
                if(d != kNone) close_it(d);
                close_it(c);
                continue;
            }
            connections_++;
            std::lock_guard<std::mutex> l(mu_);
            open_.push_back(c);
            open_.push_back(d);
            pumps_.emplace_back([this, c, d] { pump(c, d, false); });
            pumps_.emplace_back([this, c, d] { pump(d, c, true); });
        }
    }
    // from -> to until either side closes; then both are cut (the other pump ends too)
    void pump(Sock from, Sock to, bool answers)
    {
        std::function<size_t(const std::string&)> frame;
        std::function<bool(std::string&)> drop;
        if(answers) { std::lock_guard<std::mutex> l(mu_); frame = frame_; drop = drop_; }
        auto send_all = [&](const char* p, int n) {
            int sent = 0;
            while(sent < n) {
                const int k = static_cast<int>(send(to, p + sent, n - sent, kSendFlags));
                if(k <= 0) break;
                sent += k;
            }
            return sent == n;
        };
        std::string held;                                    // (filter_answers: a frame not all there yet)
        char buf[8192];
        while(running_) {
            if(!readable(from, 20)) continue;
            const int n = static_cast<int>(recv(from, buf, sizeof(buf), 0));
            if(n <= 0) break;
            if(answers && slow_ms_ > 0) std::this_thread::sleep_for(std::chrono::milliseconds(slow_ms_.load()));
            if(!frame) {
                if(!send_all(buf, n)) break;
                continue;
            }
            held.append(buf, static_cast<size_t>(n));
            bool ok = true;
            for(size_t len; ok && (len = frame(held)) > 0 && len <= held.size();) {
                std::string f = held.substr(0, len);
                held.erase(0, len);
                if(!drop(f)) ok = send_all(f.data(), static_cast<int>(f.size()));
            }
            if(!ok) break;
        }
        cut(from);
        cut(to);
    }

    uint16_t target_, port_ = 0;
    Sock listen_ = kNone;
    std::atomic<bool> running_{ false }, away_{ false }, close_at_accept_{ false };
    std::atomic<int> slow_ms_{ 0 }, connections_{ 0 }, accepted_{ 0 };
    std::mutex mu_;
    std::vector<Sock> open_;               // (closed at the end: a pump only cuts them, so no handle is reused under it)
    std::vector<std::thread> pumps_;
    std::thread accept_;
    std::function<size_t(const std::string&)> frame_;    // (mu_)
    std::function<bool(std::string&)> drop_;
};

} // namespace hmltest
