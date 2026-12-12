// MQTT client: packets byte by byte (mqtt.hpp), and the driver end to end against an in-process
// fake broker, plain TCP and TLS (mbedTLS server, test certificates in tests/assets/mqtt).
// Grouped by ISO/IEC 25010 characteristic.
#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <netinet/in.h>
#  include <sys/socket.h>
#endif

#include <doctest.h>
#include "driver.hpp"
#include "driver_flow.hpp"
#include "lvgl_fixture.hpp"
#include "mqtt.hpp"
#include "project.hpp"
#include "tag.hpp"
#include "util.hpp"

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

#ifndef HML_TEST_SOURCE_DIR
#  error "HML_TEST_SOURCE_DIR must point at the repository root"
#endif

using namespace hml;
using hmltest::Runtime;

namespace {

using Bytes = std::vector<uint8_t>;

std::string cert(const char* name)
{
    const char* env = std::getenv("HML_TEST_SOURCE_DIR");
    return std::string(env && *env ? env : HML_TEST_SOURCE_DIR) + "/tests/assets/mqtt/" + name;
}

Bytes bytes(std::initializer_list<int> l) { Bytes b; for(int v : l) b.push_back(static_cast<uint8_t>(v)); return b; }
Bytes cat(Bytes a, const std::string& s) { a.insert(a.end(), s.begin(), s.end()); return a; }

// ---------------------------------------------------------------- log capture

std::mutex g_log_mu;
std::vector<std::string> g_log;
void capture(LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(g_log_mu); g_log.push_back(m); }
struct LogCapture {
    LogCapture() { { std::lock_guard<std::mutex> l(g_log_mu); g_log.clear(); } set_log_sink(capture); }
    ~LogCapture() { set_log_sink(nullptr); }
    bool has(const std::string& part) const
    {
        std::lock_guard<std::mutex> l(g_log_mu);
        for(const auto& m : g_log) if(m.find(part) != std::string::npos) return true;
        return false;
    }
};

// ---------------------------------------------------------------- fake broker

struct Got { std::string topic, payload; uint8_t qos; bool retain, dup; uint16_t id; };
struct ConnectInfo { std::string client_id, username, password, will_topic, will_payload; bool has_user = false, has_pass = false, will_retain = false; uint16_t keepalive = 0; };

class FakeBroker {
public:
    explicit FakeBroker(bool tls, const char* server_cert = "server") : tls_(tls)
    {
        psa_crypto_init();
        mbedtls_net_init(&listen_);
        // TLS: on "localhost" (the name in the certificate), the first address it resolves to, which is
        // the one the client tries first (no wait for a refused ::1 on Windows)
        REQUIRE(mbedtls_net_bind(&listen_, tls ? "localhost" : "127.0.0.1", "0", MBEDTLS_NET_PROTO_TCP) == 0);
        sockaddr_storage a{};
        socklen_t al = sizeof(a);
        REQUIRE(getsockname(listen_.fd, reinterpret_cast<sockaddr*>(&a), &al) == 0);
        port = ntohs(reinterpret_cast<sockaddr_in*>(&a)->sin_port);      // (same place in sockaddr_in6)
        mbedtls_net_set_nonblock(&listen_);
        if(tls_) {
            mbedtls_ssl_config_init(&conf_);
            mbedtls_x509_crt_init(&crt_);
            mbedtls_pk_init(&key_);
            mbedtls_entropy_init(&entropy_);
            mbedtls_ctr_drbg_init(&drbg_);
            REQUIRE(mbedtls_ctr_drbg_seed(&drbg_, mbedtls_entropy_func, &entropy_, nullptr, 0) == 0);
            REQUIRE(mbedtls_x509_crt_parse_file(&crt_, cert((std::string(server_cert) + ".pem").c_str()).c_str()) == 0);
            REQUIRE(mbedtls_pk_parse_keyfile(&key_, cert((std::string(server_cert) + ".key").c_str()).c_str(), nullptr, mbedtls_ctr_drbg_random, &drbg_) == 0);
            REQUIRE(mbedtls_ssl_config_defaults(&conf_, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT) == 0);
            mbedtls_ssl_conf_rng(&conf_, mbedtls_ctr_drbg_random, &drbg_);
            REQUIRE(mbedtls_ssl_conf_own_cert(&conf_, &crt_, &key_) == 0);
            mbedtls_ssl_conf_read_timeout(&conf_, 20);
        }
        thread_ = std::thread([this] { run(); });
    }
    ~FakeBroker()
    {
        running_ = false;
        thread_.join();
        mbedtls_net_free(&listen_);
        if(tls_) {
            mbedtls_ssl_config_free(&conf_);
            mbedtls_x509_crt_free(&crt_);
            mbedtls_pk_free(&key_);
            mbedtls_ctr_drbg_free(&drbg_);
            mbedtls_entropy_free(&entropy_);
        }
    }

    uint16_t port = 0;
    std::atomic<int> connects{ 0 };            // CONNECT packets received
    std::atomic<int> tcp_accepts{ 0 };
    std::atomic<int> handshake_failures{ 0 };
    std::atomic<int> pubacks{ 0 };
    std::atomic<int> connack_code{ 0 };
    std::atomic<bool> ack_qos1{ true };
    std::atomic<bool> accepting{ true };       // false: every connection is closed at once
    std::atomic<bool> answer_ping{ true };     // false: a PINGREQ gets no PINGRESP (the broker hangs)
    std::atomic<bool> hold_suback{ false };    // true: the SUBACK waits until release_suback()
    std::atomic<bool> reading{ true };         // false: the broker hangs - reads nothing, answers nothing, the connection stays open
    std::atomic<int> rcvbuf{ 0 };              // > 0: the receive buffer of an accepted connection (a full TCP window comes soon)

    std::vector<Got> got() { std::lock_guard<std::mutex> l(mu_); return got_; }
    std::vector<Got> got(const std::string& topic)
    {
        std::vector<Got> r;
        for(auto& g : got()) if(g.topic == topic) r.push_back(g);
        return r;
    }
    std::vector<std::string> subscriptions() { std::lock_guard<std::mutex> l(mu_); return subs_; }
    ConnectInfo last_connect() { std::lock_guard<std::mutex> l(mu_); return connect_; }
    void send(const Bytes& b) { std::lock_guard<std::mutex> l(mu_); out_.push_back(b); }
    void drop() { drop_ = true; }
    void refuse(const std::string& topic) { std::lock_guard<std::mutex> l(mu_); refuse_.push_back(topic); }   // SUBACK 0x80
    void allow_all() { std::lock_guard<std::mutex> l(mu_); refuse_.clear(); }
    void release_suback() { std::lock_guard<std::mutex> l(mu_); for(auto& b : held_) out_.push_back(b); held_.clear(); }
    std::atomic<int> pings{ 0 };
    bool online() const { return online_; }

private:
    void run()
    {
        while(running_) {
            mbedtls_net_context c;
            mbedtls_net_init(&c);
            const int rc = mbedtls_net_accept(&listen_, &c, nullptr, 0, nullptr);
            if(rc != 0) { mbedtls_net_free(&c); sleep_ms(5); continue; }
            tcp_accepts++;
            mbedtls_net_set_block(&c);
            if(const int rb = rcvbuf) setsockopt(c.fd, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&rb), sizeof(rb));
            if(accepting) serve(c);
            mbedtls_net_free(&c);
        }
    }

    void serve(mbedtls_net_context& c)
    {
        mbedtls_ssl_context ssl;
        mbedtls_ssl_init(&ssl);
        if(tls_) {
            mbedtls_ssl_setup(&ssl, &conf_);
            mbedtls_ssl_set_bio(&ssl, &c, mbedtls_net_send, nullptr, mbedtls_net_recv_timeout);
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            int rc;
            while((rc = mbedtls_ssl_handshake(&ssl)) != 0) {
                if((rc == MBEDTLS_ERR_SSL_TIMEOUT || rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE)
                   && running_ && std::chrono::steady_clock::now() < until) continue;
                handshake_failures++;
                mbedtls_ssl_free(&ssl);
                return;
            }
        }
        auto io_read = [&](uint8_t* b, size_t n) -> int {
            int r = tls_ ? mbedtls_ssl_read(&ssl, b, n) : mbedtls_net_recv_timeout(&c, b, n, 20);
            if(r == MBEDTLS_ERR_SSL_TIMEOUT || r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) return 0;
            return r > 0 ? r : -1;
        };
        auto io_write = [&](const Bytes& b) {
            size_t done = 0;
            while(done < b.size()) {
                int r = tls_ ? mbedtls_ssl_write(&ssl, b.data() + done, b.size() - done) : mbedtls_net_send(&c, b.data() + done, b.size() - done);
                if(r == MBEDTLS_ERR_SSL_WANT_WRITE || r == MBEDTLS_ERR_SSL_WANT_READ) continue;
                if(r <= 0) return false;
                done += static_cast<size_t>(r);
            }
            return true;
        };
        Bytes in;
        drop_ = false;
        { std::lock_guard<std::mutex> l(mu_); held_.clear(); }
        while(running_ && !drop_) {
            if(!reading) { sleep_ms(10); continue; }
            {
                std::vector<Bytes> o;
                { std::lock_guard<std::mutex> l(mu_); o.swap(out_); }
                for(auto& b : o) if(!io_write(b)) goto done;
            }
            uint8_t buf[4096];
            const int n = io_read(buf, sizeof(buf));
            if(n < 0) break;
            in.insert(in.end(), buf, buf + n);
            while(in.size() >= 2) {
                size_t len = 0;
                const int lb = mqtt::remaining_length(in.data() + 1, in.size() - 1, &len);
                if(lb <= 0 || in.size() < 1 + lb + len) break;
                Bytes pk(in.begin(), in.begin() + 1 + lb + static_cast<long>(len));
                in.erase(in.begin(), in.begin() + static_cast<long>(pk.size()));
                if(!handle(pk.data()[0], pk.data() + 1 + lb, len, io_write)) goto done;
            }
        }
    done:
        online_ = false;
        if(tls_) mbedtls_ssl_close_notify(&ssl);
        mbedtls_ssl_free(&ssl);
    }

    template <class W> bool handle(uint8_t first, const uint8_t* b, size_t len, W& write)
    {
        auto u16 = [&](size_t at) { return static_cast<uint16_t>(b[at] << 8 | b[at + 1]); };
        auto str = [&](size_t& at) { const size_t n = u16(at); std::string s(reinterpret_cast<const char*>(b + at + 2), n); at += 2 + n; return s; };
        switch(first >> 4) {
            case mqtt::CONNECT: {
                size_t at = 0;
                str(at);                                     // "MQTT"
                at++;                                        // level
                const uint8_t flags = b[at++];
                ConnectInfo ci;
                ci.keepalive = u16(at); at += 2;
                ci.client_id = str(at);
                if(flags & 0x04) { ci.will_topic = str(at); ci.will_payload = str(at); ci.will_retain = flags & 0x20; }
                if(flags & 0x80) { ci.username = str(at); ci.has_user = true; }
                if(flags & 0x40) { ci.password = str(at); ci.has_pass = true; }
                { std::lock_guard<std::mutex> l(mu_); connect_ = ci; }
                connects++;
                const int code = connack_code;
                if(!write(bytes({ 0x20, 2, 0, code }))) return false;
                if(code) return false;
                online_ = true;
                return true;
            }
            case mqtt::PUBLISH: {
                Got g{};
                g.qos = (first >> 1) & 3;
                g.retain = first & 1;
                g.dup = first & 8;
                size_t at = 0;
                g.topic = str(at);
                if(g.qos) { g.id = u16(at); at += 2; }
                g.payload.assign(reinterpret_cast<const char*>(b + at), len - at);
                { std::lock_guard<std::mutex> l(mu_); got_.push_back(g); }
                if(g.qos == 1 && ack_qos1) return write(mqtt::puback(g.id));
                return true;
            }
            case mqtt::PUBACK: pubacks++; return true;
            case mqtt::SUBSCRIBE: {
                const uint16_t id = u16(0);
                size_t at = 2;
                Bytes ack = bytes({ 0x90, 0, id >> 8, id & 0xFF });
                while(at < len) {
                    std::string t = str(at);
                    at++;
                    std::lock_guard<std::mutex> l(mu_);
                    subs_.push_back(t);
                    ack.push_back(std::find(refuse_.begin(), refuse_.end(), t) != refuse_.end() ? 0x80 : 1);
                }
                ack[1] = static_cast<uint8_t>(ack.size() - 2);
                if(hold_suback) { std::lock_guard<std::mutex> l(mu_); held_.push_back(ack); return true; }
                return write(ack);
            }
            case mqtt::PINGREQ: pings++; return answer_ping ? write(bytes({ 0xD0, 0 })) : true;
            case mqtt::DISCONNECT: return false;
            default: return false;
        }
    }

    bool tls_;
    mbedtls_net_context listen_;
    mbedtls_ssl_config conf_;
    mbedtls_x509_crt crt_;
    mbedtls_pk_context key_;
    mbedtls_entropy_context entropy_;
    mbedtls_ctr_drbg_context drbg_;
    std::thread thread_;
    std::atomic<bool> running_{ true }, drop_{ false }, online_{ false };
    std::mutex mu_;
    std::vector<Got> got_;
    std::vector<std::string> subs_;
    std::vector<Bytes> out_, held_;
    std::vector<std::string> refuse_;
    ConnectInfo connect_;
};

int start(Runtime& rt, const json& cfg) { json arr = json::array({ cfg }); return rt.drivers.load(&arr); }

// Wait for cond, dispatching tag changes (the driver sees them on the UI thread).
bool wait_for(Runtime& rt, const std::function<bool()>& cond, uint32_t ms = 5000)
{
    const uint32_t t0 = millis();
    while(millis() - t0 < ms) {
        rt.pump();
        if(cond()) return true;
        sleep_ms(5);
    }
    rt.pump();
    return cond();
}

json plain_cfg(uint16_t port)
{
    return json{ { "type", "mqtt" }, { "host", "127.0.0.1" }, { "port", port }, { "tls", false }, { "reconnect_ms", 100 },
                 { "client_id", "hml-test" }, { "topic_prefix", "plant/p1/" }, { "status_topic", "status" }, { "status_tag", "online" } };
}

json tls_cfg(uint16_t port, const char* ca = "ca.pem")
{
    json c = plain_cfg(port);
    c["host"] = "localhost";
    c["tls"] = true;
    // (a certificate is a file inside the project folder - review 4 SEC1: the folder of the test certificates here)
    const std::string full = cert(ca);
    hml::project().set_dir(full.substr(0, full.find_last_of('/')));
    c["ca_file"] = ca;
    c["timeout_ms"] = 3000;
    return c;
}

} // namespace

// ================================================================ functional suitability: packets

TEST_CASE("mqtt: packets byte by byte (MQTT 3.1.1)")
{
    mqtt::Connect c;
    c.client_id = "c1";
    Bytes want = cat(bytes({ 0x10, 14, 0, 4 }), "MQTT");
    for(int v : { 4, 0x02, 0, 30, 0, 2 }) want.push_back(static_cast<uint8_t>(v));
    want = cat(want, "c1");
    CHECK(mqtt::connect(c) == want);

    c.username = "u"; c.has_username = true;
    c.password = "p"; c.has_password = true;
    c.will_topic = "s"; c.will_payload = "offline";
    const Bytes full = mqtt::connect(c);
    CHECK(full[9] == 0xE6);                                 // clean, will, will retain, user, password
    // a password without a user name is not sent (3.1.1)
    c.has_username = false;
    CHECK((mqtt::connect(c)[9] & 0xC0) == 0);

    CHECK(mqtt::publish("a/b", "1", 0, true, 0) == cat(cat(bytes({ 0x31, 6, 0, 3 }), "a/b"), "1"));
    CHECK(mqtt::publish("a/b", "1", 1, false, 10) == cat(cat(cat(bytes({ 0x32, 8, 0, 3 }), "a/b"), std::string("\0\x0A", 2)), "1"));
    CHECK(mqtt::publish("a", "", 1, false, 7, true)[0] == 0x3A);                    // DUP
    CHECK(mqtt::subscribe(1, { { "x", 1 } }) == bytes({ 0x82, 6, 0, 1, 0, 1, 'x', 1 }));
    CHECK(mqtt::puback(0x1234) == bytes({ 0x40, 2, 0x12, 0x34 }));
    CHECK(mqtt::pingreq() == bytes({ 0xC0, 0 }));
    CHECK(mqtt::disconnect() == bytes({ 0xE0, 0 }));
    // a long payload: two length bytes
    const Bytes big = mqtt::publish("t", std::string(200, 'x'), 0, false, 0);
    CHECK(big[1] == (203 % 128 | 0x80));
    CHECK(big[2] == 203 / 128);
}

TEST_CASE("mqtt: remaining length, the edges")
{
    size_t v = 0;
    auto rl = [&](Bytes b, size_t have) { return mqtt::remaining_length(b.data(), have, &v); };
    CHECK(rl(bytes({ 0x00 }), 1) == 1); CHECK(v == 0);
    CHECK(rl(bytes({ 0x7F }), 1) == 1); CHECK(v == 127);
    CHECK(rl(bytes({ 0x80, 0x01 }), 2) == 2); CHECK(v == 128);
    CHECK(rl(bytes({ 0xFF, 0x7F }), 2) == 2); CHECK(v == 16383);
    CHECK(rl(bytes({ 0x80, 0x80, 0x01 }), 3) == 3); CHECK(v == 16384);
    CHECK(rl(bytes({ 0x80 }), 1) == 0);                                 // more bytes needed
    CHECK(rl(bytes({ 0x80, 0x80, 0x04 }), 3) == 3); CHECK(v == mqtt::kMaxIncoming);   // 64 KiB: the largest taken
    CHECK(rl(bytes({ 0x81, 0x80, 0x04 }), 3) == -1);                    // one more: refused
    CHECK(rl(bytes({ 0xFF, 0xFF, 0xFF, 0x7F }), 4) == -1);              // 256 MiB
    CHECK(rl(bytes({ 0x80, 0x80, 0x80, 0x80, 0x01 }), 5) == -1);        // five bytes
}

TEST_CASE("mqtt: packets a client receives are parsed, broken ones refused")
{
    auto parse = [](const Bytes& b) { return mqtt::parse(b.data(), b.size()); };
    auto ca = parse(bytes({ 0x20, 2, 1, 5 }));
    REQUIRE(ca);
    CHECK(ca->session_present);
    CHECK(ca->return_code == 5);
    CHECK(mqtt::connack_text(5) == "not authorized");
    auto pub = parse(cat(cat(bytes({ 0x33, 8, 0, 3 }), "a/b"), std::string("\0\x07" "v", 3)));
    REQUIRE(pub);
    CHECK(pub->topic == "a/b");
    CHECK(pub->payload == "v");
    CHECK(pub->qos == 1);
    CHECK(pub->retain);
    CHECK(pub->packet_id == 7);
    auto sa = parse(bytes({ 0x90, 4, 0, 1, 1, 0x80 }));
    REQUIRE(sa);
    CHECK(sa->granted == std::vector<uint8_t>{ 1, 0x80 });

    std::string err;
    auto refused = [&](const Bytes& b) { return !mqtt::parse(b.data(), b.size(), &err); };
    CHECK(refused(bytes({ 0x20, 2, 0 })));                                       // shorter than it says
    CHECK(refused(bytes({ 0x20, 3, 0, 0, 0 })));                                 // CONNACK of 3 bytes
    CHECK(refused(bytes({ 0x21, 2, 0, 0 })));                                    // flags
    CHECK(refused(cat(bytes({ 0x34, 4, 0, 1, 'a' }), "v")));                     // QoS 2
    CHECK(refused(cat(bytes({ 0x36, 4, 0, 1, 'a' }), "v")));                     // QoS 3
    CHECK(refused(cat(bytes({ 0x30, 4, 0, 1, '#' }), "v")));                     // wildcard in a received topic
    CHECK(refused(cat(bytes({ 0x30, 4, 0, 1, '+' }), "v")));
    CHECK(refused(bytes({ 0x30, 3, 0, 1, 0x00 })));                              // NUL
    CHECK(refused(bytes({ 0x30, 3, 0, 1, 0xC0 })));                              // not UTF-8
    CHECK(refused(bytes({ 0x30, 4, 0, 2, 0xED, 0xA0 })));                        // truncated
    CHECK(refused(bytes({ 0x30, 2, 0, 0 })));                                    // empty topic
    CHECK(refused(bytes({ 0x30, 3, 0, 9, 'a' })));                               // topic longer than the packet
    CHECK(refused(bytes({ 0x32, 5, 0, 1, 'a', 0, 0 })));                         // packet id 0
    CHECK(refused(bytes({ 0x90, 3, 0, 1, 7 })));                                 // SUBACK code 7
    CHECK(refused(bytes({ 0x10, 0 })));                                          // a CONNECT (server side packet)
    CHECK(refused(bytes({ 0x00, 0 })));
    CHECK(refused(bytes({ 0xF0, 0 })));
    CHECK(refused(bytes({ 0xD0, 1, 0 })));                                       // PINGRESP with a body
    CHECK_FALSE(err.empty());

    CHECK(mqtt::valid_utf8("温度/℃"));
    CHECK_FALSE(mqtt::valid_utf8(std::string("\xC0\xAF", 2)));                   // overlong "/"
    CHECK_FALSE(mqtt::valid_utf8(std::string("\xED\xA0\x80", 3)));               // surrogate
    CHECK_FALSE(mqtt::valid_topic(std::string(mqtt::kMaxTopic + 1, 'a')));
}

// ================================================================ security: fuzzing the parser

TEST_CASE("mqtt: random packets never crash the parser")
{
    std::mt19937 rng(12345);
    int accepted = 0;
    for(int i = 0; i < 100000; i++) {
        Bytes b(2 + rng() % 40);
        for(auto& x : b) x = static_cast<uint8_t>(rng());
        if(i % 2) {                                               // a plausible header: the length fits
            b[1] = static_cast<uint8_t>(b.size() - 2);
            b[0] = static_cast<uint8_t>((rng() % 16) << 4 | (rng() % 4 == 0 ? rng() % 16 : 0));
        }
        size_t v;
        mqtt::remaining_length(b.data() + 1, b.size() - 1, &v);
        if(mqtt::parse(b.data(), b.size())) accepted++;
    }
    MESSAGE("random packets accepted as well-formed: " << accepted);
    CHECK(accepted < 100000);
}

// ================================================================ functional suitability: driver

TEST_CASE("mqtt: values go out, online status and last will, commands come in")
{
    FakeBroker broker(false);
    Runtime rt;
    Tag* temp = rt.tag("temp", TagType::Float, 21.5);
    Tag* sp = rt.tag("speed_sp", TagType::Int, 10, 0, 100);
    Tag* run = rt.tag("run", TagType::Bool, 0);
    Tag* online = rt.tag("online", TagType::Bool, 0);
    rt.tag("label", "x");
    json cfg = plain_cfg(broker.port);
    cfg["publish"] = json::array({ "temp", json{ { "tag", "speed_sp" }, { "retain", true } } });
    cfg["subscribe"] = json::array({ json{ { "tag", "speed_sp" }, { "topic", "cmd/speed_sp" } }, "run", "label" });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.online() && broker.subscriptions().size() == 3; }));
    CHECK(wait_for(rt, [&] { return online->get_number() == 1; }));

    const ConnectInfo ci = broker.last_connect();
    CHECK(ci.client_id == "hml-test");
    CHECK(ci.will_topic == "plant/p1/status");
    CHECK(ci.will_payload == "offline");
    CHECK(ci.will_retain);
    CHECK(ci.keepalive == 30);
    CHECK(broker.subscriptions() == std::vector<std::string>{ "plant/p1/cmd/speed_sp", "plant/p1/run", "plant/p1/label" });
    CHECK(wait_for(rt, [&] { return !broker.got("plant/p1/status").empty(); }));
    CHECK(broker.got("plant/p1/status")[0].payload == "online");
    CHECK(broker.got("plant/p1/status")[0].retain);

    // the values at start, then changes
    REQUIRE(wait_for(rt, [&] { return !broker.got("plant/p1/temp").empty() && !broker.got("plant/p1/speed_sp").empty(); }));
    CHECK(broker.got("plant/p1/temp")[0].payload == temp->get().format());
    CHECK(broker.got("plant/p1/speed_sp")[0].retain);
    temp->set_number(22.25, nullptr);
    CHECK(wait_for(rt, [&] { auto g = broker.got("plant/p1/temp"); return g.size() >= 2 && g.back().payload == "22.25"; }));
    temp->set_number(1234567.891, nullptr);                              // every digit (it was 1.23457e+06: review 5, FR1)
    CHECK(wait_for(rt, [&] { return broker.got("plant/p1/temp").back().payload == "1234567.891"; }));

    // commands
    broker.send(mqtt::publish("plant/p1/cmd/speed_sp", "55", 0, false, 0));
    CHECK(wait_for(rt, [&] { return sp->get_number() == 55; }));
    broker.send(mqtt::publish("plant/p1/run", "true", 1, false, 3));
    CHECK(wait_for(rt, [&] { return run->get_number() == 1 && broker.pubacks == 1; }));     // QoS 1 acknowledged
    broker.send(mqtt::publish("plant/p1/label", "{\"v\":\"auto\",\"ts\":1}", 0, false, 0));
    CHECK(wait_for(rt, [&] { return tags().find("label")->get().str == "auto"; }));
    // a command is not sent back as a value
    sleep_ms(200); rt.pump(); sleep_ms(100);
    for(const Got& g : broker.got("plant/p1/speed_sp")) CHECK(g.payload != "55");
}

TEST_CASE("mqtt: values go out in the order they were written, not in the order of \"publish\" (#452 P8)" * doctest::test_suite("safety"))
{
    FakeBroker broker(false);
    Runtime rt;
    Tag* go = rt.tag("go", TagType::Int, 0);
    Tag* sp = rt.tag("sp", TagType::Int, 0);
    rt.tag("online", TagType::Bool, 0);
    json cfg = plain_cfg(broker.port);
    cfg["publish"] = json::array({ "go", "sp" });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return !broker.got("plant/p1/go").empty() && !broker.got("plant/p1/sp").empty(); }));
    auto values = [&](size_t from) {
        std::vector<std::string> r;
        const auto all = broker.got();
        for(size_t i = from; i < all.size(); i++)
            if(all[i].topic == "plant/p1/go" || all[i].topic == "plant/p1/sp") r.push_back(all[i].topic.substr(9) + "=" + all[i].payload);
        return r;
    };
    size_t from = broker.got().size();
    sp->set_number(42, nullptr);
    go->set_number(1, nullptr);
    REQUIRE(wait_for(rt, [&] { return values(from).size() >= 2; }));
    CHECK(values(from) == std::vector<std::string>{ "sp=42", "go=1" });
    // written again before the driver is told: the newest value, at the place of the newest write
    from = broker.got().size();
    go->set_number(2, nullptr);
    sp->set_number(43, nullptr);
    go->set_number(3, nullptr);
    REQUIRE(wait_for(rt, [&] { return values(from).size() >= 2; }));
    sleep_ms(100); rt.pump(); sleep_ms(50);
    CHECK(values(from) == std::vector<std::string>{ "sp=43", "go=3" });
}

TEST_CASE("mqtt: JSON payload and publishing at an interval")
{
    FakeBroker broker(false);
    Runtime rt;
    rt.tag("level", TagType::Float, 3.5);
    rt.tag("on", TagType::Bool, 1);
    json cfg = plain_cfg(broker.port);
    cfg["payload"] = "json";
    cfg["publish"] = json::array({ json{ { "tag", "level" }, { "mode", "interval" }, { "interval_ms", 100 } }, "on" });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.got("plant/p1/level").size() >= 4 && !broker.got("plant/p1/on").empty(); }));
    json j = json::parse(broker.got("plant/p1/level")[0].payload);
    CHECK(j["v"] == 3.5);
    CHECK(j["ts"].is_number_integer());
    CHECK(json::parse(broker.got("plant/p1/on")[0].payload)["v"] == true);
}

// ================================================================ security

TEST_CASE("mqtt: commands are checked before they are written")
{
    LogCapture log;
    FakeBroker broker(false);
    Runtime rt;
    Tag* sp = rt.tag("speed_sp", TagType::Int, 10, 0, 100);
    Tag* other = rt.tag("other", TagType::Int, 1);
    Tag* name = rt.tag("name", "a");
    json cfg = plain_cfg(broker.port);
    cfg["subscribe"] = json::array({ "speed_sp", "name", json{ { "tag", "other" }, { "topic", "cmd/#" } } });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.subscriptions().size() == 2; }));       // the wildcard one was not taken
    CHECK(log.has("wildcards are not allowed"));

    for(const char* bad : { "101", "-1", "abc", "1e999", "nan", "", "12abc" })
        broker.send(mqtt::publish("plant/p1/speed_sp", bad, 0, false, 0));
    broker.send(mqtt::publish("plant/p1/name", std::string(300, 'x'), 0, false, 0));
    broker.send(mqtt::publish("plant/p1/name", std::string("\xFF\xFE", 2), 0, false, 0));
    broker.send(mqtt::publish("plant/p1/other", "5", 0, false, 0));                   // a topic nobody listed
    broker.send(mqtt::publish("plant/p1/speed_sp", "40", 0, false, 0));               // and finally a good one
    REQUIRE(wait_for(rt, [&] { return sp->get_number() == 40; }));
    CHECK(name->get().str == "a");
    CHECK(other->get_number() == 1);
    CHECK(log.has("101 is outside 0 .. 100"));
    CHECK(log.has("refused: not a number"));
    CHECK(log.has("longer than 256 bytes"));
    CHECK(log.has("not UTF-8"));
    CHECK(broker.online());                                       // bad values do not cost the connection
}

TEST_SUITE("security") {
// (review 4, SEC3: one message of 64 KB, nested 32700 deep, ended the runtime with a stack overflow)
TEST_CASE("mqtt: a message nested thousands deep is refused, not walked")
{
    LogCapture log;
    FakeBroker broker(false);
    Runtime rt;
    Tag* sp = rt.tag("sp", TagType::Int, 1, 0, 100);
    Tag* name = rt.tag("name", "a");
    Tag* f1 = rt.tag("f1", TagType::Int, 1, 0, 100);
    json cfg = plain_cfg(broker.port);
    cfg["subscribe"] = json::array({ "sp", "name", json{ { "topic", "msg" }, { "fields", { { "/a/b", "f1" } } } } });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.subscriptions().size() == 3; }));
    const std::string deep = std::string(32700, '[') + std::string(32700, ']');
    const std::string deep_obj = "{\"v\":" + deep + "}";
    std::string deep_o;
    for(int i = 0; i < 9000; i++) deep_o += "{\"a\":";
    deep_o += "1" + std::string(9000, '}');
    auto refused = [] {
        std::lock_guard<std::mutex> l(g_log_mu);
        int n = 0;
        for(const auto& m : g_log) if(m.find("refused") != std::string::npos) n++;
        return n;
    };
    int n = 0;
    for(const char* topic : { "plant/p1/sp", "plant/p1/name", "plant/p1/msg" })
        for(const std::string& bad : { deep, deep_obj, deep_o }) {
            broker.send(mqtt::publish(topic, bad, 0, false, 0));
            n++;
            REQUIRE(wait_for(rt, [&] { return refused() >= n; }));        // (one at a time: each fills the buffer for incoming data)
        }
    broker.send(mqtt::publish("plant/p1/sp", "{\"v\":[[7]]}", 0, false, 0));      // "v" has to be a value
    broker.send(mqtt::publish("plant/p1/msg", "{\"a\":{\"b\":40}}", 0, false, 0));
    REQUIRE(wait_for(rt, [&] { return f1->get_number() == 40; }));                 // still there, still working
    CHECK(sp->get_number() == 1);
    CHECK(name->get().str == "a");
    CHECK(log.has("refused: not a JSON object"));
    CHECK(log.has("\"v\" is not a value"));
    CHECK(broker.online());
}
} // TEST_SUITE

TEST_SUITE("safety") {
// (review 4, SAF4: the broker hands its retained copy out at every subscribe: an old "start" was written to the PLC
// after each reconnect and each restart)
TEST_CASE("mqtt: a retained message on a subscribed topic is not a command, unless the project says so")
{
    LogCapture log;
    FakeBroker broker(false);
    Runtime rt;
    Tag* run = rt.tag("run", TagType::Bool, 0);
    Tag* sp = rt.tag("sp", TagType::Int, 1, 0, 100);
    Tag* f1 = rt.tag("f1", TagType::Int, 1, 0, 100);
    Tag* keep = rt.tag("keep", TagType::Int, 1, 0, 100);
    json cfg = plain_cfg(broker.port);
    cfg["subscribe"] = json::array({ "run", "sp", json{ { "topic", "msg" }, { "fields", { { "/x", "f1" } } } },
                                     json{ { "tag", "keep" }, { "accept_retained", true } } });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.subscriptions().size() == 4; }));
    broker.send(mqtt::publish("plant/p1/run", "true", 0, true, 0));               // RETAIN set: the broker's stored copy
    broker.send(mqtt::publish("plant/p1/run", "true", 1, true, 9));
    broker.send(mqtt::publish("plant/p1/msg", "{\"x\":50}", 0, true, 0));
    broker.send(mqtt::publish("plant/p1/keep", "60", 0, true, 0));                // this entry asked for them
    broker.send(mqtt::publish("plant/p1/sp", "70", 0, false, 0));                 // a command of now
    REQUIRE(wait_for(rt, [&] { return sp->get_number() == 70 && keep->get_number() == 60; }));
    CHECK(run->get_number() == 0);
    CHECK(f1->get_number() == 1);
    CHECK(broker.pubacks == 1);                                                   // (QoS 1 is acknowledged all the same)
    CHECK(log.has("'plant/p1/run': a retained message is ignored"));
    CHECK(log.has("'plant/p1/msg': a retained message is ignored"));
    {
        std::lock_guard<std::mutex> l(g_log_mu);
        int said = 0;
        for(const auto& m : g_log) if(m.find("'plant/p1/run': a retained message is ignored") != std::string::npos) said++;
        CHECK(said == 1);                                                         // once per topic
    }
    // the same message without the flag (published while we are subscribed) is a command
    broker.send(mqtt::publish("plant/p1/run", "true", 0, false, 0));
    CHECK(wait_for(rt, [&] { return run->get_number() == 1; }));
}

TEST_CASE("mqtt: \"accept_retained\" for the whole driver")
{
    FakeBroker broker(false);
    Runtime rt;
    Tag* sp = rt.tag("sp", TagType::Int, 1, 0, 100);
    Tag* no = rt.tag("no", TagType::Int, 1, 0, 100);
    json cfg = plain_cfg(broker.port);
    cfg["accept_retained"] = true;
    cfg["subscribe"] = json::array({ "sp", json{ { "tag", "no" }, { "accept_retained", false } } });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.subscriptions().size() == 2; }));
    broker.send(mqtt::publish("plant/p1/no", "30", 0, true, 0));
    broker.send(mqtt::publish("plant/p1/sp", "20", 0, true, 0));
    REQUIRE(wait_for(rt, [&] { return sp->get_number() == 20; }));
    CHECK(no->get_number() == 1);
}
} // TEST_SUITE

// issue #417: the buffer for incoming data had room for one packet of the largest size and 8 bytes more
TEST_CASE("mqtt: a packet of the largest size followed at once by the next one - both are taken, the connection stays")
{
    LogCapture log;
    FakeBroker broker(false);
    Runtime rt;
    Tag* sp = rt.tag("sp", TagType::Int, 1, 0, 100);
    rt.tag("name", "a");
    json cfg = plain_cfg(broker.port);
    cfg["subscribe"] = json::array({ "sp", "name" });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.subscriptions().size() == 2; }));
    const std::string topic = "plant/p1/name";
    Bytes both = mqtt::publish(topic, std::string(mqtt::kMaxIncoming - 2 - topic.size(), 'x'), 0, false, 0);     // remaining length: 64 KiB exactly
    REQUIRE(both.size() == 1 + 3 + mqtt::kMaxIncoming);
    const Bytes next = mqtt::publish("plant/p1/sp", "7", 0, false, 0);
    for(int i = 0; i < 40; i++) both.insert(both.end(), next.begin(), next.end());      // (more than fits what is left of a read)
    broker.send(both);
    REQUIRE(wait_for(rt, [&] { return sp->get_number() == 7; }));
    CHECK_FALSE(log.has("too much data"));
    CHECK(broker.connects == 1);
    CHECK(broker.online());
}

TEST_CASE("mqtt: a broken packet from the broker ends the connection; nothing is written")
{
    LogCapture log;
    FakeBroker broker(false);
    Runtime rt;
    Tag* sp = rt.tag("sp", TagType::Int, 1);
    // (each packet is sent once the connection is up - the status tag is 1: a connection that breaks before that is
    // one more failed try of the same episode, said once, and "too large" was not said - #585)
    Tag* online = rt.tag("online", TagType::Bool, 0);
    json cfg = plain_cfg(broker.port);
    cfg["subscribe"] = json::array({ "sp" });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.subscriptions().size() == 1 && online->get_number() == 1; }));
    broker.send(bytes({ 0x34, 7, 0, 4, 'p', 'l', 'a', 'n', '9' }));               // QoS 2 (and a short topic)
    CHECK(wait_for(rt, [&] { return broker.connects >= 2 && online->get_number() == 1; }));     // dropped, connected again
    CHECK(log.has("broken packet"));
    broker.send(bytes({ 0x30, 0xFF, 0xFF, 0xFF, 0x7F }));                         // 256 MiB announced
    CHECK(wait_for(rt, [&] { return broker.connects >= 3; }));
    CHECK(log.has("too large"));
    CHECK(sp->get_number() == 1);
}

TEST_CASE("mqtt: TLS, the broker's certificate is checked")
{
    LogCapture log;
    SUBCASE("signed by the CA in ca_file: connects") {
        FakeBroker broker(true);
        Runtime rt;
        rt.tag("online", TagType::Bool, 0);
        rt.tag("v", TagType::Int, 7);
        json cfg = tls_cfg(broker.port);
        cfg["publish"] = json::array({ "v" });
        cfg["username"] = "op";
        cfg["password"] = "s3cret-pw";
        REQUIRE(start(rt, cfg) == 1);
        REQUIRE(wait_for(rt, [&] { return !broker.got("plant/p1/v").empty(); }, 10000));
        CHECK(broker.got("plant/p1/v")[0].payload == "7");
        CHECK(broker.handshake_failures == 0);
        const ConnectInfo ci = broker.last_connect();
        CHECK(ci.username == "op");
        CHECK(ci.password == "s3cret-pw");
        CHECK(wait_for(rt, [&] { return log.has("(TLS) connected"); }));     // (said at read done, the first pump: just after the value went out)
        CHECK_FALSE(log.has("s3cret-pw"));                       // never in the log
    }
    SUBCASE("another CA: refused before anything is sent") {
        FakeBroker broker(true);
        Runtime rt;
        rt.tag("online", TagType::Bool, 0);
        REQUIRE(start(rt, tls_cfg(broker.port, "other_ca.pem")) == 1);
        REQUIRE(wait_for(rt, [&] { return broker.tcp_accepts >= 2; }, 10000));
        CHECK(broker.connects == 0);
        CHECK(log.has("TLS handshake"));
        CHECK(tags().find("online")->get_number() == 0);
    }
    SUBCASE("a certificate for another host name: refused") {
        FakeBroker broker(true, "wrong_name");
        Runtime rt;
        rt.tag("online", TagType::Bool, 0);
        REQUIRE(start(rt, tls_cfg(broker.port)) == 1);
        REQUIRE(wait_for(rt, [&] { return broker.tcp_accepts >= 2; }, 10000));
        CHECK(broker.connects == 0);
        CHECK(log.has("expected CN"));
    }
    SUBCASE("verify false: connects, with a warning") {
        FakeBroker broker(true, "wrong_name");
        Runtime rt;
        rt.tag("online", TagType::Bool, 0);
        json cfg = tls_cfg(broker.port, "other_ca.pem");
        cfg["verify"] = false;
        REQUIRE(start(rt, cfg) == 1);
        CHECK(wait_for(rt, [&] { return broker.connects >= 1; }, 10000));
        CHECK(log.has("certificate is not checked"));
    }
    SUBCASE("plaintext against a TLS broker: no connection") {
        FakeBroker broker(true);
        Runtime rt;
        rt.tag("online", TagType::Bool, 0);
        json cfg = tls_cfg(broker.port);
        cfg["tls"] = false;
        REQUIRE(start(rt, cfg) == 1);
        REQUIRE(wait_for(rt, [&] { return broker.handshake_failures >= 1; }, 10000));
        CHECK(broker.connects == 0);
        CHECK(log.has("plaintext"));
    }
}

// ================================================================ reliability

TEST_CASE("mqtt: refused by the broker: logged, tried again")
{
    LogCapture log;
    FakeBroker broker(false);
    broker.connack_code = 5;
    Runtime rt;
    rt.tag("online", TagType::Bool, 0);
    REQUIRE(start(rt, plain_cfg(broker.port)) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.connects >= 2; }));
    CHECK(log.has("not authorized"));
    CHECK(tags().find("online")->get_number() == 0);
    broker.connack_code = 0;
    CHECK(wait_for(rt, [&] { return tags().find("online")->get_number() == 1; }));
}

TEST_CASE("mqtt: while the broker is away only the newest value is kept; QoS 1 is sent again")
{
    FakeBroker broker(false);
    Runtime rt;
    Tag* online = rt.tag("online", TagType::Bool, 0);
    Tag* v = rt.tag("v", TagType::Int, 0);
    Tag* q = rt.tag("q", TagType::Int, 0);
    json cfg = plain_cfg(broker.port);
    cfg["publish"] = json::array({ "v", json{ { "tag", "q" }, { "qos", 1 } } });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return !broker.got("plant/p1/v").empty() && !broker.got("plant/p1/q").empty(); }));
    // (the status tag says 1 after the first round, a little after these publishes: until then its 0 is the value at
    // start, not "away" - waiting for 0 below returned at once, and v = 1 still went out on this connection)
    REQUIRE(wait_for(rt, [&] { return online->get_number() == 1; }));

    // away
    broker.accepting = false;
    broker.drop();
    REQUIRE(wait_for(rt, [&] { return online->get_number() == 0; }));
    const size_t before = broker.got("plant/p1/v").size();
    for(int i = 1; i <= 5; i++) { v->set_number(i, nullptr); rt.pump(); sleep_ms(20); }
    broker.accepting = true;
    REQUIRE(wait_for(rt, [&] { return broker.got("plant/p1/v").size() > before; }, 8000));
    sleep_ms(200);
    auto g = broker.got("plant/p1/v");
    CHECK(g.size() == before + 1);                                // 1..4 dropped
    CHECK(g.back().payload == "5");

    // a QoS 1 message the broker did not acknowledge comes again after a reconnect, as a duplicate
    broker.ack_qos1 = false;
    q->set_number(42, nullptr);
    REQUIRE(wait_for(rt, [&] { auto x = broker.got("plant/p1/q"); return !x.empty() && x.back().payload == "42"; }));
    const uint16_t id = broker.got("plant/p1/q").back().id;
    CHECK_FALSE(broker.got("plant/p1/q").back().dup);
    broker.ack_qos1 = true;
    broker.drop();
    REQUIRE(wait_for(rt, [&] { auto x = broker.got("plant/p1/q"); return x.back().dup; }, 8000));
    CHECK(broker.got("plant/p1/q").back().id == id);
    CHECK(broker.got("plant/p1/q").back().payload == "42");
}

TEST_CASE("mqtt: no broker: the driver stops quickly; a bad configuration is refused")
{
    Runtime rt;
    rt.tag("online", TagType::Bool, 0);
    json cfg = plain_cfg(1);                                       // nothing listens on port 1
    cfg["host"] = "127.0.0.1";
    REQUIRE(start(rt, cfg) == 1);
    sleep_ms(300);
    const uint32_t t0 = millis();
    rt.drivers.stop_all();
    CHECK(millis() - t0 < 500);

    CHECK(start(rt, json{ { "type", "mqtt" } }) == 0);            // no host
    CHECK(start(rt, json{ { "type", "mqtt" }, { "host", "h" }, { "cert_file", "c.pem" } }) == 0);   // no key_file
}

// ---------------------------------------------------------------- on the common connection flow (#483)

namespace {
FlowDriver* flow_of(Runtime& rt)
{
    for(Driver* d : rt.drivers.all())
        if(auto* f = dynamic_cast<FlowDriver*>(d)) return f;
    return nullptr;
}
} // namespace

// A subscription the broker refuses is a refused read: its tags have no value (greyed, alarms on them not checked) while
// the others go on - before, it was only said in the log and the tags looked fine.
TEST_CASE("mqtt: a subscription the broker refuses (SUBACK 0x80) greys its tags, the others go on")
{
    LogCapture log;
    FakeBroker broker(false);
    broker.refuse("plant/p1/bad");
    broker.refuse("plant/p1/m");
    broker.refuse("plant/p1/p");
    Runtime rt;
    Tag* online = rt.tag("online", TagType::Bool, 0);
    Tag* good = rt.tag("good", TagType::Int, 1, 0, 100);
    Tag* bad = rt.tag("bad", TagType::Int, 1, 0, 100);
    Tag* f1 = rt.tag("f1", TagType::Int, 1, 0, 100);
    Tag* plc = rt.tag("plc_v", TagType::Int, 1, 0, 100);
    for(Tag* t : { good, bad, f1 }) t->set_device({ "mqtt", false, true });     // (project.cpp: the broker is their device)
    plc->set_device_driver("plc");                                                // (a PLC tag commanded from here: its PLC's)
    json cfg = plain_cfg(broker.port);
    cfg["subscribe"] = json::array({ "good", "bad", json{ { "topic", "m" }, { "fields", { { "/x", "f1" } } } },
                                     json{ { "tag", "plc_v" }, { "topic", "p" } } });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return online->get_number() == 1; }));
    CHECK(bad->device_refused());
    CHECK(f1->device_refused());
    CHECK_FALSE(good->device_refused());
    CHECK_FALSE(plc->device_refused());
    CHECK(log.has("the broker refused the subscription to 'plant/p1/bad'"));
    broker.send(mqtt::publish("plant/p1/good", "5", 0, false, 0));
    CHECK(wait_for(rt, [&] { return good->get_number() == 5; }));
    CHECK(broker.connects == 1);                                                  // (no re-init for it)
    // taken at the next connection: the tags are back
    broker.allow_all();
    broker.drop();
    CHECK(wait_for(rt, [&] { return broker.connects >= 2 && online->get_number() == 1 && !bad->device_refused() && !f1->device_refused(); }));
}

TEST_CASE("mqtt: no PINGRESP within keepalive_s - the connection is made again")
{
    LogCapture log;
    FakeBroker broker(false);
    broker.answer_ping = false;
    Runtime rt;
    Tag* online = rt.tag("online", TagType::Bool, 0);
    json cfg = plain_cfg(broker.port);
    cfg["keepalive_s"] = 5;                                        // (the least: a PINGREQ after 2.5 s quiet, the answer due 5 s later)
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return online->get_number() == 1; }));
    const uint32_t t0 = millis();
    REQUIRE(wait_for(rt, [&] { return broker.connects >= 2; }, 12000));
    const uint32_t took = millis() - t0;
    MESSAGE("lost after " << took << " ms");
    CHECK(took >= 6500);
    CHECK(took < 10000);
    CHECK(broker.pings >= 1);
    CHECK(wait_for(rt, [&] { return log.has("communication error (keep-alive: no keep-alive)"); }));
    // answered: the connection stays
    broker.answer_ping = true;
    REQUIRE(wait_for(rt, [&] { return online->get_number() == 1; }));
    const int pings = broker.pings, connects = broker.connects;
    REQUIRE(wait_for(rt, [&] { return broker.pings > pings; }, 5000));
    sleep_ms(300);
    rt.pump();
    CHECK(broker.connects == connects);
    CHECK(online->get_number() == 1);
}

// A broker that hangs while the runtime publishes often: the publishes refreshed "something was sent", so no PINGREQ went
// out and nothing from the broker was ever asked for - the values and the status tag stayed good for ever (Q5A-3). Now
// a PINGREQ goes when nothing came from the broker for keepalive_s / 2, whatever is published.
TEST_CASE("mqtt: a broker that stops answering while values are published every 100 ms - lost within 1.5 x keepalive_s")
{
    LogCapture log;
    FakeBroker broker(false);
    Runtime rt;
    Tag* online = rt.tag("online", TagType::Bool, 0);
    Tag* v = rt.tag("v", TagType::Int, 0, 0, 1000000);
    json cfg = plain_cfg(broker.port);
    cfg["keepalive_s"] = 5;
    cfg["publish"] = json::array({ "v" });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return online->get_number() == 1; }));
    int n = 0;
    auto publishing = [&](const std::function<bool()>& cond, uint32_t ms) {
        const uint32_t t0 = millis();
        while(millis() - t0 < ms) {
            v->set_number(++n, nullptr);
            if(wait_for(rt, cond, 100)) return true;
        }
        return cond();
    };
    // answered: the PINGREQs go out while publishing, and the connection stays
    CHECK(publishing([&] { return broker.pings >= 2; }, 8000));
    CHECK(broker.connects == 1);
    // the broker hangs (takes the packets, answers nothing): the publishes do not keep the connection "good"
    broker.answer_ping = false;
    const uint32_t t0 = millis();
    REQUIRE(publishing([&] { return broker.connects >= 2; }, 12000));
    const uint32_t took = millis() - t0;
    MESSAGE("lost after " << took << " ms");
    CHECK(took < 9000);                                            // (the last answer, keepalive_s / 2 to the PINGREQ, keepalive_s for its answer)
    CHECK(broker.got("plant/p1/v").size() > 20);                  // (published all the while)
    CHECK(wait_for(rt, [&] { return log.has("communication error (keep-alive: no keep-alive)"); }));
}

namespace {
// 20 text tags, and 20 JSON messages that each hold all of them: a change of the 20 is 20 messages of about 4 KiB - the
// send buffers of the system fill in a second (with one small message per tag Linux took 11 s)
json big_messages(Runtime& rt, std::vector<Tag*>& ss)
{
    json fields = json::object();
    for(int i = 0; i < 20; i++) {
        ss.push_back(rt.tag("s" + std::to_string(i), ""));
        fields["/s" + std::to_string(i)] = "s" + std::to_string(i);
    }
    json pubs = json::array();
    for(int i = 0; i < 20; i++) pubs.push_back(json{ { "topic", "m" + std::to_string(i) }, { "fields", fields } });
    return pubs;
}
} // namespace

// A broker that stops reading (hung, a full TCP window): the send blocked for ever - no warning, the status tag 1, and
// a stop (exit, Driver Apply) waited for the thread for ever (Q5A-2). Now a packet that cannot be sent within timeout_ms
// is a lost connection, and a stop ends a send that waits at once.
TEST_CASE("mqtt: a broker that stops reading - the send gives up after timeout_ms, the connection is made again")
{
    LogCapture log;
    FakeBroker broker(false);
    broker.rcvbuf = 4096;
    Runtime rt;
    Tag* online = rt.tag("online", TagType::Bool, 0);
    std::vector<Tag*> ss;
    const json pubs = big_messages(rt, ss);
    json cfg = plain_cfg(broker.port);
    cfg["keepalive_s"] = 3600;                                     // (only the send can find it)
    cfg["timeout_ms"] = 1000;
    cfg["publish"] = pubs;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return online->get_number() == 1; }));
    broker.reading = false;
    int n = 0;
    const uint32_t t0 = millis();
    bool lost = false;
    while(!lost && millis() - t0 < 20000) {
        n++;
        for(Tag* t : ss) t->set_string(std::string(200, 'x') + std::to_string(n), nullptr);
        lost = wait_for(rt, [&] { return online->get_number() == 0; }, 10);
    }
    MESSAGE("lost after " << millis() - t0 << " ms");
    REQUIRE(lost);
    CHECK(wait_for(rt, [&] { return log.has("nothing could be sent for 1000 ms"); }));
    // the broker is itself again: connected again (the hung connection is dropped, not read to its end - through a
    // 4 KiB window, megabytes take Linux longer than the test waits)
    broker.drop();
    broker.reading = true;
    CHECK(wait_for(rt, [&] { return broker.connects >= 2 && online->get_number() == 1; }, 15000));
}

TEST_CASE("mqtt: a stop while a send waits for a broker that does not read returns at once")
{
    LogCapture log;
    FakeBroker broker(false);
    broker.rcvbuf = 4096;
    Runtime rt;
    Tag* online = rt.tag("online", TagType::Bool, 0);
    std::vector<Tag*> ss;
    const json pubs = big_messages(rt, ss);
    json cfg = plain_cfg(broker.port);
    cfg["keepalive_s"] = 3600;
    cfg["timeout_ms"] = 60000;                                     // (the send would wait a minute)
    cfg["publish"] = pubs;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return online->get_number() == 1; }));
    broker.reading = false;
    for(int n = 1; n <= 300; n++) {                                // (3 s of 80 KiB every 10 ms: far more than the buffers take)
        for(Tag* t : ss) t->set_string(std::string(200, 'x') + std::to_string(n), nullptr);
        rt.pump();
        sleep_ms(10);
    }
    CHECK(online->get_number() == 1);                              // (not found yet: the send waits)
    const uint32_t t0 = millis();
    rt.drivers.stop_all();
    const uint32_t took = millis() - t0;
    MESSAGE("stopped in " << took << " ms");
    CHECK(took < 1000);
    broker.reading = true;
}

// Read done (FlowDriver T4) is the SUBACK, not the CONNACK: the status tag says 1 and the back-off starts again from
// reconnect_ms only then (before: at the CONNACK, the back-off once a connection had lasted 30 s).
TEST_CASE("mqtt: read done at the SUBACK - the status tag and the back-off reset wait for it")
{
    FakeBroker broker(false);
    broker.accepting = false;                                      // (every connection closed at once: the back-off grows)
    Runtime rt;
    Tag* online = rt.tag("online", TagType::Bool, 0);
    rt.tag("sp", TagType::Int, 1, 0, 100);
    json cfg = plain_cfg(broker.port);
    cfg["subscribe"] = json::array({ "sp" });
    REQUIRE(start(rt, cfg) == 1);
    FlowDriver* fd = flow_of(rt);
    REQUIRE(fd != nullptr);
    REQUIRE(wait_for(rt, [&] { return fd->backoff_ms() >= 800; }));          // 100, 200, 400, 800 ...
    broker.hold_suback = true;
    broker.accepting = true;
    REQUIRE(wait_for(rt, [&] { return broker.subscriptions().size() == 1; }, 8000));
    sleep_ms(300);
    rt.pump();
    CHECK(online->get_number() == 0);                              // CONNACK taken, SUBACK not yet: not read
    CHECK_FALSE(fd->link_read());
    CHECK(fd->backoff_ms() >= 800);                                // (not at the connect)
    broker.release_suback();
    REQUIRE(wait_for(rt, [&] { return online->get_number() == 1; }));
    CHECK(fd->link_read());
    CHECK(fd->backoff_ms() == 100);
    CHECK(fd->state() == FlowDriver::State::Running);
}

TEST_CASE("mqtt: no SUBACK within timeout_ms - not read, the connection is made again")
{
    LogCapture log;
    FakeBroker broker(false);
    broker.hold_suback = true;
    Runtime rt;
    Tag* online = rt.tag("online", TagType::Bool, 0);
    rt.tag("sp", TagType::Int, 1, 0, 100);
    json cfg = plain_cfg(broker.port);
    cfg["timeout_ms"] = 500;
    cfg["subscribe"] = json::array({ "sp" });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.connects >= 2; }));
    CHECK(online->get_number() == 0);
    CHECK(wait_for(rt, [&] { return log.has("no SUBACK within 500 ms"); }));
    broker.hold_suback = false;
    broker.release_suback();
    CHECK(wait_for(rt, [&] { return online->get_number() == 1; }));
}

TEST_CASE("mqtt: JSON messages: several tags in one message out, fields of a message in")
{
    LogCapture log;
    FakeBroker broker(false);
    Runtime rt;
    Tag* temp = rt.tag("temp", TagType::Float, 211.5);
    rt.tag("count", TagType::Int, 3420);
    rt.tag("run", TagType::Bool, 1);
    rt.tag("product", "White bread");
    Tag* sp = rt.tag("oven_sp", TagType::Int, 200, 150, 260);
    Tag* rpm = rt.tag("rpm_sp", TagType::Float, 100);
    Tag* mode = rt.tag("mode", "auto");
    json cfg = plain_cfg(broker.port);
    cfg["publish"] = json::parse(R"([
        { "topic": "line1/status", "fields": { "/oven/temp": "temp", "/count": "count", "/run": "run", "/product": "product" },
          "const": { "/device": "line1" }, "ts": "/ts" },
        { "topic": "line1/beat", "fields": { "/count": "count" }, "mode": "interval", "interval_ms": 100 } ])");
    cfg["subscribe"] = json::parse(R"([ { "topic": "line1/cmd", "fields": { "/oven/setpoint": "oven_sp", "/mixer/rpm": "rpm_sp", "/mode": "mode" } } ])");
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.online() && broker.subscriptions().size() == 1; }));
    CHECK(broker.subscriptions()[0] == "plant/p1/line1/cmd");

    // out: one message of all the fields, with the constants and the time; again when one changes
    REQUIRE(wait_for(rt, [&] { return !broker.got("plant/p1/line1/status").empty(); }));
    json m = json::parse(broker.got("plant/p1/line1/status")[0].payload);
    CHECK(m["oven"]["temp"] == 211.5);
    CHECK(m["count"] == 3420);
    CHECK(m["count"].is_number_integer());
    CHECK(m["run"] == true);
    CHECK(m["product"] == "White bread");
    CHECK(m["device"] == "line1");
    CHECK(m["ts"].is_number_integer());
    temp->set_number(212.0, nullptr);
    CHECK(wait_for(rt, [&] { auto g = broker.got("plant/p1/line1/status"); return g.size() >= 2 && json::parse(g.back().payload)["oven"]["temp"] == 212.0; }));
    CHECK(wait_for(rt, [&] { return broker.got("plant/p1/line1/beat").size() >= 3; }));

    // in: the fields that are there, checked like a command; the others stay
    broker.send(mqtt::publish("plant/p1/line1/cmd", R"({"oven":{"setpoint":220},"mixer":{"rpm":"135.5"},"other":1})", 0, false, 0));
    REQUIRE(wait_for(rt, [&] { return sp->get_number() == 220 && rpm->get_number() == 135.5; }));
    CHECK(mode->get().str == "auto");
    broker.send(mqtt::publish("plant/p1/line1/cmd", R"({"oven":{"setpoint":999},"mode":"manual","mixer":{"rpm":null}})", 0, false, 0));
    REQUIRE(wait_for(rt, [&] { return mode->get().str == "manual"; }));
    CHECK(sp->get_number() == 220);                                     // 999 is outside 150 .. 260: refused
    CHECK(rpm->get_number() == 135.5);                                  // null: unchanged
    CHECK(wait_for(rt, [&] { return log.has("999 is outside 150 .. 260"); }));   // (the line is written by the driver's thread: it may come a moment after the tag)
    broker.send(mqtt::publish("plant/p1/line1/cmd", "not json", 0, false, 0));
    broker.send(mqtt::publish("plant/p1/line1/cmd", R"({"oven":{"setpoint":{"v":1}}})", 0, false, 0));
    CHECK(wait_for(rt, [&] { return log.has("not a JSON object") && log.has("refused: not a value"); }));
    CHECK(sp->get_number() == 220);
    CHECK(broker.online());
}

TEST_CASE("mqtt: JSON messages: wrong settings are left out")
{
    LogCapture log;
    FakeBroker broker(false);
    Runtime rt;
    rt.tag("a", TagType::Int, 1);
    json cfg = plain_cfg(broker.port);
    cfg["publish"] = json::parse(R"([ { "fields": { "/a": "a" } }, { "topic": "t", "fields": { "a": "a", "/b": "nope", "": "a" } },
                                      { "topic": "ok", "fields": { "/a": "a", "/x": "nope" } } ])");
    cfg["subscribe"] = json::parse(R"([ { "topic": "c/#", "fields": { "/a": "a" } } ])");
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return !broker.got("plant/p1/ok").empty(); }));
    CHECK(json::parse(broker.got("plant/p1/ok")[0].payload) == json::parse(R"({"a":1})"));
    CHECK(log.has("a message needs a \"topic\""));
    CHECK(log.has("'a' is not a JSON pointer"));
    CHECK(log.has("unknown tag 'nope'"));
    CHECK(log.has("wildcards are not allowed"));
    CHECK(broker.subscriptions().empty());
}

namespace {
// A PLC driver without a PLC (as in test_write_pipeline.cpp): the rows it writes, its connection, what it would send.
class MqPlc final : public Driver {
public:
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    bool link_polls_cyclically() const override { return true; }
    std::optional<WriteProblem> write_route(const Tag& t, const Value&, std::string*) const override { auto it = route.find(&t); return it == route.end() ? std::nullopt : it->second; }
    void map(Tag* t)
    {
        t->set_device_driver(name());
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this && accept_write(tag, v)) queue.push_back(v); }, true);
    }
    void up(Runtime& rt) { link_set(true); link_polled(); for(int i = 0; i < 3; i++) rt.pump(); }
    void down() { link_set(false); }
    std::map<const Tag*, std::optional<WriteProblem>> route;
    std::vector<Value> queue;
};
size_t log_count(const std::string& part)
{
    std::lock_guard<std::mutex> l(g_log_mu);
    size_t n = 0;
    for(const auto& m : g_log) n += m.find(part) != std::string::npos;
    return n;
}
} // namespace

// A command goes through the one write pipeline (write_tag.hpp): a row its PLC does not write, a PLC that is away, a
// tag the runtime reports are refused - the tag keeps its value (it showed the command, and the log said "ro = 7"
// although nothing reached the PLC: #452 BUG-5). Nobody to answer: the log says it once per topic and reason, again
// after a command of that topic went through; no "Not sent" sign, no operation-log line (nobody at the panel did it).
TEST_CASE("mqtt: a command for a tag its PLC does not write now is refused - said once per topic and reason, no sign" * doctest::test_suite("safety"))
{
    LogCapture log;
    FakeBroker broker(false);
    Runtime rt;
    struct Done {
        ~Done() { write_notices_clear(); drivers().stop_all(); }
    } done;
    Tag* ok = rt.tag("ok", TagType::Int, 1, 0, 100);
    Tag* ro = rt.tag("ro", TagType::Int, 1, 0, 100);
    Tag* away = rt.tag("far", TagType::Int, 1, 0, 100);
    Tag* sys = rt.tag("sys.alarm.pipe", TagType::Int, 0);
    auto p1 = std::make_unique<MqPlc>();
    auto p2 = std::make_unique<MqPlc>();
    MqPlc* plc = p1.get();
    MqPlc* plc2 = p2.get();
    plc->set_name("plc");
    plc2->set_name("plc2");
    plc2->down();
    drivers().add(std::move(p1));
    drivers().add(std::move(p2));
    plc->map(ok);
    plc->map(ro);
    plc2->map(away);
    plc->route[ro] = WriteProblem::NotWritable;
    plc->up(rt);                                                         // (plc2: away)
    json cfg = plain_cfg(broker.port);
    cfg["subscribe"] = json::array({ "ok", "ro", "far", "sys.alarm.pipe" });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for(rt, [&] { return broker.subscriptions().size() == 4; }));

    for(int i = 0; i < 3; i++) {
        broker.send(mqtt::publish("plant/p1/ro", "7", 0, false, 0));
        broker.send(mqtt::publish("plant/p1/far", "7", 0, false, 0));
        broker.send(mqtt::publish("plant/p1/sys.alarm.pipe", "7", 0, false, 0));
    }
    broker.send(mqtt::publish("plant/p1/ok", "7", 0, false, 0));       // and one that goes through, last
    REQUIRE(wait_for(rt, [&] { return plc->queue.size() == 1; }));     // (it goes to the PLC: ok shows what is read - #483)
    CHECK(ok->get_number() == 1);
    CHECK(ro->get_number() == 1);
    CHECK(away->get_number() == 1);
    CHECK(sys->get_number() == 0);
    CHECK(plc2->queue.empty());
    CHECK(log_count("'plant/p1/ro' -> ro refused: 'plc' does not write it (not writable)") == 1);
    CHECK(log_count("'plant/p1/far' -> far refused: no connection to 'plc2'") == 1);
    CHECK(log_count("'plant/p1/sys.alarm.pipe' -> sys.alarm.pipe refused: it is reported by the runtime") == 1);
    CHECK_FALSE(log.has("ro = 7"));                                      // (it said the command was taken)
    CHECK_FALSE(log.has("far = 7"));
    CHECK(write_notices(millis(), 60000).empty());

    // the PLC back: written; away again: said again
    plc2->up(rt);
    broker.send(mqtt::publish("plant/p1/far", "8", 0, false, 0));
    REQUIRE(wait_for(rt, [&] { return plc2->queue.size() == 1; }));    // (to the PLC: far shows what is read - #483)
    CHECK(plc2->queue[0].num == 8);
    CHECK(away->get_number() == 1);
    plc2->down();
    broker.send(mqtt::publish("plant/p1/far", "9", 0, false, 0));
    CHECK(wait_for(rt, [&] { return log_count("'plant/p1/far' -> far refused: no connection to 'plc2'") == 2; }));
    CHECK(away->get_number() == 1);
    CHECK(broker.online());
}
