// SLMP (MC protocol) client: frames and addresses byte by byte (slmp.hpp), and the driver end to
// end against an in-process fake SLMP server (3E / 4E). Grouped by ISO/IEC 25010 characteristic.
#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
using sock_t = SOCKET;
static const sock_t kBadSock = INVALID_SOCKET;
static void close_sock(sock_t s) { closesocket(s); }
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
using sock_t = int;
static const sock_t kBadSock = -1;
static void close_sock(sock_t s) { close(s); }
#endif

#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "write_tag.hpp"
#include "reconnect_read_first.hpp"
#include "refused_release.hpp"
#include "slmp.hpp"
#include "util.hpp"

#include <atomic>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <tuple>
#include <string>
#include <thread>
#include <vector>

using namespace hml;
using hmltest::Runtime;

namespace {

using Bytes = std::vector<uint8_t>;

// ---------------------------------------------------------------- fake SLMP server

class FakeSlmpServer {
public:
    // udp: the PLC's SLMP port set to UDP - a datagram per request and per answer (#627)
    explicit FakeSlmpServer(bool udp = false) : udp_(udp)
    {
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
        listen_ = socket(AF_INET, udp ? SOCK_DGRAM : SOCK_STREAM, 0);
        REQUIRE(listen_ != kBadSock);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        REQUIRE(bind(listen_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
        if(!udp) REQUIRE(listen(listen_, 1) == 0);
        socklen_t len = sizeof(addr);
        REQUIRE(getsockname(listen_, reinterpret_cast<sockaddr*>(&addr), &len) == 0);
        port_ = ntohs(addr.sin_port);
        running_ = true;
        thread_ = std::thread([this] { run(); });
    }
    ~FakeSlmpServer()
    {
        running_ = false;
        if(thread_.joinable()) thread_.join();
        close_sock(listen_);
    }
    uint16_t port() const { return port_; }

    // device memory: (device code, word number) -> word. Bit devices: word n holds points 16n..16n+15.
    std::map<std::pair<uint8_t, uint32_t>, uint16_t> mem;
    std::mutex mutex;
    uint16_t& word(uint8_t code, uint32_t n) { return mem[{ code, n }]; }
    bool bit(uint8_t code, uint32_t point) { return (word(code, point / 16) >> (point % 16)) & 1; }

    std::atomic<int> reads{ 0 }, writes{ 0 }, connections{ 0 };
    std::vector<std::pair<uint32_t, uint16_t>> wrote;     // word writes in the order they came: (address, first word) (guarded by mutex)
    std::atomic<uint16_t> end_code{ 0 };            // answer every request with this end code
    // replace the whole answer (to send something broken); return empty = normal answer
    std::function<Bytes(const Bytes& request)> override_answer;
    std::vector<Bytes> requests;                    // every request seen (guarded by mutex)

private:
    static bool recv_all(sock_t s, uint8_t* b, int n)
    {
        while(n > 0) { int r = static_cast<int>(recv(s, reinterpret_cast<char*>(b), n, 0)); if(r <= 0) return false; b += r; n -= r; }
        return true;
    }
    static bool wait_readable(sock_t s, int ms)
    {
        fd_set set; FD_ZERO(&set); FD_SET(s, &set);
        timeval tv{ 0, ms * 1000 };
        return select(static_cast<int>(s + 1), &set, nullptr, nullptr, &tv) > 0;
    }
    void run()
    {
        if(udp_) { run_udp(); return; }
        while(running_) {
            if(!wait_readable(listen_, 20)) continue;
            sock_t c = accept(listen_, nullptr, nullptr);
            if(c == kBadSock) continue;
            connections++;
            serve(c);
            close_sock(c);
        }
    }
    // every datagram one request; "connections": the different ports of the client (a new socket = a new "connection")
    void run_udp()
    {
        std::set<uint16_t> peers;
        uint8_t b[8192];
        while(running_) {
            if(!wait_readable(listen_, 20)) continue;
            sockaddr_in from{};
            socklen_t len = sizeof(from);
            const int n = static_cast<int>(recvfrom(listen_, reinterpret_cast<char*>(b), sizeof(b), 0, reinterpret_cast<sockaddr*>(&from), &len));
            if(n < 11) continue;
            if(peers.insert(ntohs(from.sin_port)).second) connections++;
            Bytes req(b, b + n);
            const bool e4 = req[0] == 0x54;
            Bytes ans;
            {
                std::lock_guard<std::mutex> g(mutex);
                requests.push_back(req);
                if(override_answer) ans = override_answer(req);
                if(ans.empty()) ans = answer(req, e4);
            }
            if(ans.size() == 1 && (ans[0] == 0xAA || ans[0] == 0xEE)) continue;     // (UDP: no connection to close)
            sendto(listen_, reinterpret_cast<const char*>(ans.data()), static_cast<int>(ans.size()), 0, reinterpret_cast<sockaddr*>(&from), len);
        }
    }
    void serve(sock_t c)
    {
        while(running_) {
            if(!wait_readable(c, 20)) continue;
            uint8_t h[2];
            if(!recv_all(c, h, 2)) return;
            const bool e4 = h[0] == 0x54;
            Bytes req(h, h + 2);
            uint8_t rest[11];
            const int more = e4 ? 11 : 7;
            if(!recv_all(c, rest, more)) return;
            req.insert(req.end(), rest, rest + more);
            const int len = req[req.size() - 2] | (req[req.size() - 1] << 8);
            if(len < 6 || len > 4000) return;
            Bytes body(static_cast<size_t>(len));
            if(!recv_all(c, body.data(), len)) return;
            req.insert(req.end(), body.begin(), body.end());
            Bytes ans;
            {
                std::lock_guard<std::mutex> g(mutex);
                requests.push_back(req);
                if(override_answer) ans = override_answer(req);
                if(ans.empty()) ans = answer(req, e4);
            }
            if(ans.size() == 1 && ans[0] == 0xEE) return;      // "close the connection"
            if(ans.size() == 1 && ans[0] == 0xAA) continue;     // "say nothing"
            if(send(c, reinterpret_cast<const char*>(ans.data()), static_cast<int>(ans.size()), 0) != static_cast<int>(ans.size())) return;
        }
    }
    Bytes answer(const Bytes& req, bool e4)
    {
        const size_t at = e4 ? 13 : 9;                 // the timer
        const uint16_t cmd = static_cast<uint16_t>(req[at + 2] | (req[at + 3] << 8));
        const uint16_t sub = static_cast<uint16_t>(req[at + 4] | (req[at + 5] << 8));
        const uint8_t* d = req.data() + at + 6;
        const uint32_t num = d[0] | (d[1] << 8) | (d[2] << 16);
        const uint8_t code = d[3];
        const uint16_t pts = static_cast<uint16_t>(d[4] | (d[5] << 8));
        Bytes data;
        uint16_t end = end_code;
        const bool bitdev = code == 0x90 || code == 0x9C || code == 0x9D || code == 0xA0 || code == 0x91;
        if(end == 0 && cmd == 0x0401 && sub == 0x0000) {
            reads++;
            for(uint32_t i = 0; i < pts; i++) {
                uint16_t w = bitdev ? word(code, num / 16 + i) : word(code, num + i);
                data.push_back(static_cast<uint8_t>(w)); data.push_back(static_cast<uint8_t>(w >> 8));
            }
        }
        else if(end == 0 && cmd == 0x1401 && sub == 0x0000) {
            writes++;
            if(pts > 0) wrote.push_back({ num, static_cast<uint16_t>(d[6] | (d[7] << 8)) });
            for(uint32_t i = 0; i < pts; i++) word(code, num + i) = static_cast<uint16_t>(d[6 + i * 2] | (d[7 + i * 2] << 8));
        }
        else if(end == 0 && cmd == 0x1401 && sub == 0x0001) {
            writes++;
            for(uint32_t i = 0; i < pts; i++) {
                const bool on = ((i % 2 == 0) ? (d[6 + i / 2] >> 4) : d[6 + i / 2]) & 1;
                uint16_t& w = word(code, (num + i) / 16);
                const uint16_t m = static_cast<uint16_t>(1u << ((num + i) % 16));
                w = on ? static_cast<uint16_t>(w | m) : static_cast<uint16_t>(w & ~m);
            }
        }
        else if(end == 0 && cmd == 0x0401 && sub == 0x0001) {     // bit units: two points per byte, the first in the upper half
            reads++;
            for(uint32_t i = 0; i < pts; i += 2) {
                auto bit = [&](uint32_t n) { return static_cast<uint8_t>((word(code, n / 16) >> (n % 16)) & 1); };
                data.push_back(static_cast<uint8_t>((bit(num + i) << 4) | (i + 1 < pts ? bit(num + i + 1) : 0)));
            }
        }
        else if(end == 0) end = 0xC059;
        Bytes r = e4 ? Bytes{ 0xD4, 0x00, req[2], req[3], 0x00, 0x00 } : Bytes{ 0xD0, 0x00 };
        const size_t route = e4 ? 6 : 2;
        r.insert(r.end(), req.begin() + static_cast<long>(route), req.begin() + static_cast<long>(route) + 5);
        const size_t len = 2 + data.size();
        r.push_back(static_cast<uint8_t>(len)); r.push_back(static_cast<uint8_t>(len >> 8));
        r.push_back(static_cast<uint8_t>(end)); r.push_back(static_cast<uint8_t>(end >> 8));
        r.insert(r.end(), data.begin(), data.end());
        return r;
    }

    bool udp_ = false;
    sock_t listen_ = kBadSock;
    uint16_t port_ = 0;
    std::atomic<bool> running_{ false };
    std::thread thread_;
};

template <class Pred>
bool wait_for(Pred pred, uint32_t timeout_ms = 3000)
{
    uint32_t t0 = millis();
    for(;;) {
        tags().dispatch(false);
        if(pred()) return true;
        if(millis() - t0 > timeout_ms) return false;
        sleep_ms(5);
    }
}
double tagv(const char* n) { return tags().find(n)->get_number(); }

// the distinct batch reads (device code, number, points) the server saw since `from`
std::set<std::tuple<uint8_t, uint32_t, uint16_t>> read_targets(FakeSlmpServer& srv, size_t from = 0)
{
    std::lock_guard<std::mutex> g(srv.mutex);
    std::set<std::tuple<uint8_t, uint32_t, uint16_t>> out;
    for(size_t i = from; i < srv.requests.size(); i++) {
        const Bytes& r = srv.requests[i];
        const size_t at = r[0] == 0x54 ? 13 : 9;
        if((r[at + 2] | (r[at + 3] << 8)) != 0x0401) continue;
        const uint8_t* d = r.data() + at + 6;
        out.insert({ d[3], static_cast<uint32_t>(d[0] | (d[1] << 8) | (d[2] << 16)), static_cast<uint16_t>(d[4] | (d[5] << 8)) });
    }
    return out;
}
std::string tags_str(const char* n) { return tags().find(n)->get().format(); }

json slmp_cfg(const FakeSlmpServer& srv, const json& map, const char* frame = "3e")
{
    return json{ { "type", "slmp" }, { "host", "127.0.0.1" }, { "port", srv.port() }, { "frame", frame }, { "poll_ms", 20 },
                 { "timeout_ms", 400 }, { "status_tag", "online" }, { "map", map } };
}
int start(Runtime& rt, const json& cfg) { json arr = json::array({ cfg }); return rt.drivers.load(&arr); }

constexpr uint8_t kD = 0xA8, kM = 0x90, kX = 0x9C, kSD = 0xA9, kW = 0xB4;

// System > Addresses: ask the driver for an address no tag is mapped to, wait for the answer
DeviceResult ask(Driver* d, const char* address, const char* type = "", int count = 1)
{
    DeviceRequest q;
    q.address = address; q.type = type; q.count = count;
    const uint64_t id = d->device_post(q);
    REQUIRE(id != 0);
    DeviceResult r;
    REQUIRE(wait_for([&] { return d->device_take(id, r); }));
    return r;
}
DeviceResult put(Driver* d, const char* address, const char* value, const char* type = "")
{
    DeviceRequest q;
    q.address = address; q.type = type; q.write = true; q.value = value;
    const uint64_t id = d->device_post(q);
    REQUIRE(id != 0);
    DeviceResult r;
    REQUIRE(wait_for([&] { return d->device_take(id, r); }));
    return r;
}
using Strings = std::vector<std::string>;

} // namespace

// ================================================================ functional suitability: frames

TEST_CASE("slmp: addresses as GX Works writes them")
{
    auto a = slmp_parse_address("D100");
    REQUIRE(a);
    CHECK(std::string(a->dev->name) == "D");
    CHECK(a->dev->code == 0xA8);
    CHECK(a->number == 100);
    CHECK(slmp_parse_address("x1f")->number == 0x1F);            // X is hexadecimal, any case
    CHECK(slmp_parse_address("W 1A")->number == 0x1A);
    CHECK(std::string(slmp_parse_address("SM400")->dev->name) == "SM");
    CHECK(std::string(slmp_parse_address("SD0")->dev->name) == "SD");
    CHECK(std::string(slmp_parse_address("SB0")->dev->name) == "SB");
    CHECK(std::string(slmp_parse_address("DX10")->dev->name) == "DX");
    CHECK(std::string(slmp_parse_address("ZR0FFFF")->dev->name) == "ZR");
    CHECK(std::string(slmp_parse_address("S5")->dev->name) == "S");
    CHECK(std::string(slmp_parse_address("TN3")->dev->name) == "TN");
    auto b = slmp_parse_address("D10.F");
    REQUIRE(b);
    CHECK(b->bit == 15);
    CHECK(slmp_format_address(*b) == "D10.F");
    CHECK(slmp_format_address(*slmp_parse_address("x1f")) == "X1F");
    CHECK(slmp_format_address(*slmp_parse_address("M0010")) == "M10");

    std::string err;
    CHECK_FALSE(slmp_parse_address("", &err));
    CHECK_FALSE(slmp_parse_address("Q10", &err));
    CHECK(err.find("unknown device") != std::string::npos);
    CHECK_FALSE(slmp_parse_address("D1A", &err));                  // D is decimal
    CHECK(err.find("decimal") != std::string::npos);
    CHECK_FALSE(slmp_parse_address("D16777216", &err));            // above 3 bytes
    CHECK(slmp_parse_address("D16777215"));
    CHECK_FALSE(slmp_parse_address("M10.1", &err));                // a bit device has no bit number
    CHECK_FALSE(slmp_parse_address("D10.G", &err));
    CHECK_FALSE(slmp_parse_address("D10.10", &err));
    CHECK_FALSE(slmp_parse_address("D", &err));
    CHECK_FALSE(slmp_parse_address("D-1", &err));
    CHECK_FALSE(slmp_parse_address(std::string(100, 'D'), &err));
}

TEST_CASE("slmp: request and response frames byte by byte")
{
    // the manual's example: batch read of D100..D102 in word units, 3E frame, to the station itself
    SlmpRoute route;
    Bytes req = slmp_request(false, 0, route, 0x0010, 0x0401, 0x0000, slmp_batch_data(*slmp_parse_address("D100")->dev, 100, 3));
    CHECK(req == Bytes{ 0x50, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00, 0x0C, 0x00, 0x10, 0x00, 0x01, 0x04, 0x00, 0x00, 0x64, 0x00, 0x00, 0xA8, 0x03, 0x00 });
    Bytes req4 = slmp_request(true, 0x1234, route, 4, 0x1401, 0x0001, { 1, 2 });
    CHECK(req4 == Bytes{ 0x54, 0x00, 0x34, 0x12, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00, 0x08, 0x00, 0x04, 0x00, 0x01, 0x14, 0x01, 0x00, 0x01, 0x02 });

    Bytes resp = { 0xD0, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00, 0x08, 0x00, 0x00, 0x00, 0x34, 0x12, 0x02, 0x00, 0xEF, 0x1D };
    CHECK(slmp_response_body_len(resp.data(), false, 100) == 8);
    SlmpResponse r;
    REQUIRE(slmp_parse_response(resp.data(), static_cast<int>(resp.size()), false, r));
    CHECK(r.end_code == 0);
    CHECK(r.data == Bytes{ 0x34, 0x12, 0x02, 0x00, 0xEF, 0x1D });
    Bytes err4 = { 0xD4, 0x00, 0x34, 0x12, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00, 0x02, 0x00, 0x51, 0xC0 };
    REQUIRE(slmp_parse_response(err4.data(), static_cast<int>(err4.size()), true, r));
    CHECK(r.serial == 0x1234);
    CHECK(r.end_code == 0xC051);
    CHECK(slmp_end_code_text(0xC051) == "C051: number of points out of range");

    // bit units: the first point in the upper half of the byte
    CHECK(slmp_pack_bits({ true, false, true }) == Bytes{ 0x10, 0x10 });
    CHECK(slmp_pack_bits({ false, true }) == Bytes{ 0x01 });
    Bytes nib = { 0x10, 0x11 };
    CHECK(slmp_unpack_bits(nib.data(), 2, 4) == std::vector<bool>{ true, false, true, true });
}

// ================================================================ security / robustness: what comes back

TEST_CASE("slmp: broken, foreign and oversized responses are refused")
{
    SlmpResponse r;
    Bytes not_slmp = { 0x00, 0x01, 0x00, 0x00, 0x00, 0x06, 0x01, 0x03, 0x02 };         // a Modbus answer
    CHECK(slmp_response_body_len(not_slmp.data(), false, 2000) == -1);
    Bytes huge = { 0xD0, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00, 0xFF, 0xFF };              // 65535 bytes announced
    CHECK(slmp_response_body_len(huge.data(), false, 1922) == -1);
    Bytes tiny = { 0xD0, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00, 0x01, 0x00 };              // shorter than an end code
    CHECK(slmp_response_body_len(tiny.data(), false, 1922) == -1);
    Bytes e3as4 = { 0xD0, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00 };
    CHECK(slmp_response_body_len(e3as4.data(), true, 1922) == -1);
    Bytes truncated = { 0xD0, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00, 0x06, 0x00, 0x00, 0x00, 0x01 };
    CHECK_FALSE(slmp_parse_response(truncated.data(), static_cast<int>(truncated.size()), false, r));
    CHECK_FALSE(slmp_parse_response(truncated.data(), 3, false, r));

    // random bytes never pass as a response, never read past the buffer
    std::mt19937 rng(7);
    int accepted = 0;
    for(int i = 0; i < 20000; i++) {
        Bytes b(static_cast<size_t>(rng() % 40));
        for(auto& x : b) x = static_cast<uint8_t>(rng());
        if(rng() % 4 == 0 && b.size() > 2) { b[0] = 0xD0; b[1] = 0x00; }
        if(slmp_parse_response(b.data(), static_cast<int>(b.size()), false, r)) {
            accepted++;
            CHECK(static_cast<int>(r.data.size()) + 11 == static_cast<int>(b.size()));
        }
    }
    MESSAGE("random frames accepted as well-formed: " << accepted);
}

// ================================================================ end to end

TEST_CASE("slmp: reads every device kind and data type, in few requests")
{
    Runtime rt;
    FakeSlmpServer srv;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.word(kD, 100) = 1234;
        srv.word(kD, 101) = 0xFFFE;                                 // -2
        srv.word(kD, 102) = 0x0002; srv.word(kD, 103) = 0x0001;      // s32 low word first: 0x00010002
        srv.word(kD, 104) = 0x0000; srv.word(kD, 105) = 0x3FC0;      // float 1.5
        srv.word(kD, 106) = 250;
        srv.word(kD, 110) = 0x0008;                                  // D110.3
        srv.word(kD, 200) = 'H' | ('M' << 8); srv.word(kD, 201) = 'L';   // "HML"
        srv.word(kM, 0) = 0x0004;                                    // M2
        srv.word(kX, 1) = 0x8000;                                    // X1F
        srv.word(kW, 0x1A) = 77;
    }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "d100", "s16", "s32", "f32", "scaled", "bit3", "m2", "m3", "x1f", "w1a" }) rt.tag(n, TagType::Float);
    rt.tag("name", std::string(""));
    json map = json::parse(R"([
        { "tag": "d100",   "addr": "D100", "dtype": "u16" },
        { "tag": "s16",    "addr": "D101" },
        { "tag": "s32",    "addr": "D102", "dtype": "s32" },
        { "tag": "f32",    "addr": "D104", "dtype": "float" },
        { "tag": "scaled", "addr": "D106", "scale": 0.1, "offset": 1 },
        { "tag": "bit3",   "addr": "D110.3" },
        { "tag": "name",   "addr": "D200", "dtype": "string", "length": 8 },
        { "tag": "m2",     "addr": "M2" },
        { "tag": "m3",     "addr": "M3" },
        { "tag": "x1f",    "addr": "X1F" },
        { "tag": "w1a",    "addr": "W1A" },
        { "tag": "nope",   "addr": "D0" },
        { "tag": "d100",   "addr": "Q1" }
    ])");
    REQUIRE(start(rt, slmp_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("x1f") == 1 && tags_str("name") == "HML" && tagv("w1a") == 77; }));   // (W is a read of its own: it may come last)
    CHECK(tagv("d100") == 1234);
    CHECK(tagv("s16") == -2);
    CHECK(tagv("s32") == 65538);
    CHECK(tagv("f32") == doctest::Approx(1.5));
    CHECK(tagv("scaled") == doctest::Approx(26));
    CHECK(tagv("bit3") == 1);
    CHECK(tagv("m2") == 1);
    CHECK(tagv("m3") == 0);
    CHECK(tagv("w1a") == 77);

    // D100..D110 are one read (gaps of up to 32 words are read through), D200 another,
    // M, X and W one each: 5 different reads
    auto t = read_targets(srv);
    CHECK(t.size() == 5);
    CHECK(t.count({ kD, 100, 11 }) == 1);
    CHECK(t.count({ kD, 200, 4 }) == 1);
    CHECK(t.count({ kM, 0, 1 }) == 1);
    CHECK(t.count({ kX, 16, 1 }) == 1);                         // X1F: the word X10..X1F
    CHECK(t.count({ kW, 0x1A, 1 }) == 1);
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        const Bytes& last = srv.requests.back();
        CHECK(last[0] == 0x50);                                  // 3E
    }
    rt.drivers.stop_all();
}

TEST_CASE("slmp: writes, 4E frame, write protection")
{
    Runtime rt;
    FakeSlmpServer srv;
    rt.tag("online", TagType::Bool);
    Tag* sp = rt.tag("sp", TagType::Float, 0);
    Tag* big = rt.tag("big", TagType::Float, 0);
    Tag* fl = rt.tag("fl", TagType::Float, 0);
    Tag* run = rt.tag("run", TagType::Bool, 0);
    Tag* txt = rt.tag("txt", std::string(""));
    Tag* sys = rt.tag("sys", TagType::Float, 0);
    Tag* outside = rt.tag("outside", TagType::Float, 0);
    Tag* bitw = rt.tag("bitw", TagType::Bool, 0);
    json map = json::parse(R"([
        { "tag": "sp",      "addr": "D10", "scale": 0.1 },
        { "tag": "big",     "addr": "D20", "dtype": "s32", "swap_words": true },
        { "tag": "fl",      "addr": "D30", "dtype": "float" },
        { "tag": "run",     "addr": "M5" },
        { "tag": "txt",     "addr": "D40", "dtype": "string", "length": 5 },
        { "tag": "sys",     "addr": "SD100" },
        { "tag": "outside", "addr": "D2000" },
        { "tag": "bitw",    "addr": "D50.2", "access": "rw" }
    ])");
    json cfg = slmp_cfg(srv, map, "4e");
    cfg["write_ranges"] = json::array({ "D0-D999", "M0-M99", "nonsense" });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));

    REQUIRE(rt.wait_writable());
    sp->set_number(12.3, nullptr);
    big->set_number(-100000, nullptr);
    fl->set_number(2.5, nullptr);
    run->set_number(1, nullptr);
    txt->set_string("ABCDE", nullptr);                           // all 5 characters of the address
    sys->set_number(9, nullptr);
    outside->set_number(9, nullptr);
    bitw->set_number(1, nullptr);
    REQUIRE(wait_for([&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.word(kM, 0) == 0x20 && srv.word(kD, 42) != 0; }));
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        CHECK(srv.word(kD, 10) == 123);
        const uint32_t v = static_cast<uint32_t>(-100000);
        CHECK(srv.word(kD, 20) == static_cast<uint16_t>(v >> 16));      // swapped: high word first
        CHECK(srv.word(kD, 21) == static_cast<uint16_t>(v & 0xFFFF));
        CHECK(srv.word(kD, 31) == 0x4020);                             // 2.5f = 0x40200000, low word first
        CHECK(srv.word(kD, 40) == ('A' | ('B' << 8)));
        CHECK(srv.word(kD, 41) == ('C' | ('D' << 8)));
        CHECK(srv.word(kD, 42) == 'E');
        CHECK(srv.word(kSD, 100) == 0);                                 // SM / SD: not written
        CHECK(srv.word(kD, 2000) == 0);                                 // outside write_ranges
        CHECK(srv.word(kD, 50) == 0);                                   // a bit of a word: read only
        for(const Bytes& r : srv.requests) CHECK(r[0] == 0x54);         // 4E all the way
        // the serial numbers of 4E requests change from one request to the next
        CHECK(srv.requests.size() > 2);
        CHECK((srv.requests[0][2] | (srv.requests[0][3] << 8)) != (srv.requests[1][2] | (srv.requests[1][3] << 8)));
    }
    // the value read back is what was written
    REQUIRE(wait_for([] { return tagv("big") == -100000 && tagv("sp") == doctest::Approx(12.3); }));
    // a text longer than the address holds is not written (it was cut to 5 characters without a word): said
    {
        write_notices_clear();
        auto not_sent = [](const char* tag) { for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == tag && n.why == WriteProblem::DoesNotFit) return true; return false; };
        txt->set_string("ABCDEFG", nullptr);
        sp->set_number(45.6, nullptr);
        REQUIRE(wait_for([&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.word(kD, 10) == 456; }));
        std::lock_guard<std::mutex> g(srv.mutex);
        CHECK(srv.word(kD, 40) == ('A' | ('B' << 8)));
        CHECK(srv.word(kD, 42) == 'E');
        CHECK(not_sent("txt"));
    }
    rt.drivers.stop_all();
}

// ================================================================ reliability

TEST_CASE("slmp: end codes, silence, garbage and a dropped connection")
{
    Runtime rt;
    FakeSlmpServer srv;
    rt.tag("online", TagType::Bool);
    Tag* d = rt.tag("d", TagType::Float, 0);
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.word(kD, 0) = 5;
    }
    // (the back-off is reset only once a round was read - #483 - and garbage answers every read: from 100 ms it doubles
    // 100, 200, 400 ... while the three kinds below follow each other; from the default 500 ms it reached 5 s)
    json cfg = slmp_cfg(srv, json::parse(R"([ { "tag": "d", "addr": "D0" } ])"));
    cfg["reconnect_ms"] = 100;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([&] { return d->get_number() == 5; }));

    // an end code: the connection stays, the value is kept, it reads again when it is fine
    srv.end_code = 0xC056;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.word(kD, 0) = 6; }
    sleep_ms(150);
    CHECK(d->get_number() == 5);
    CHECK(tagv("online") == 1);
    // ... and the tag says that it is not the machine's: greyed, its alarm "not checked" (it was shown as good - review 4, SAF11)
    CHECK(d->device_refused());
    const int conns = srv.connections;
    srv.end_code = 0;
    REQUIRE(wait_for([&] { return d->get_number() == 6; }));
    CHECK_FALSE(d->device_refused());
    CHECK(srv.connections == conns);

    // nothing comes back: timeout, offline, a new connection
    { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = [](const Bytes&) { return Bytes{ 0xAA }; }; }
    REQUIRE(wait_for([] { return tagv("online") == 0; }, 4000));
    { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = nullptr; srv.word(kD, 0) = 7; }
    REQUIRE(wait_for([&] { return d->get_number() == 7 && tagv("online") == 1; }, 6000));

    // garbage, a huge announced length, a data part too short: refused, reconnected
    const std::vector<Bytes> bad = {
        { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09 },
        { 0xD0, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00, 0xFF, 0xFF },
        { 0xD0, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00, 0x03, 0x00, 0x00, 0x00, 0x01 },         // 1 data byte for 1 word
    };
    for(const Bytes& b : bad) {
        const int c0 = srv.connections;
        { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = [b](const Bytes&) { return b; }; }
        REQUIRE(wait_for([&] { return srv.connections > c0 + 1; }, 10000));
        { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = nullptr; }
    }
    { std::lock_guard<std::mutex> g(srv.mutex); srv.word(kD, 0) = 8; }
    REQUIRE(wait_for([&] { return d->get_number() == 8 && tagv("online") == 1; }, 10000));

    // the server drops the connection
    { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = [](const Bytes&) { return Bytes{ 0xEE }; }; }
    REQUIRE(wait_for([] { return tagv("online") == 0; }, 4000));
    { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = nullptr; srv.word(kD, 0) = 9; }
    REQUIRE(wait_for([&] { return d->get_number() == 9; }, 10000));
    rt.drivers.stop_all();
}

// What each answer is for the common flow (driver_flow.hpp, #483), through the real codec: an end code is a refusal (the
// connection stays, the block's tags greyed); an answer that is not SLMP, is the answer to another 4E request or has
// another length is broken, and nothing within timeout_ms is no answer - both give the connection up (the log line
// names which).
TEST_CASE("slmp: the flow's classification - end code refused, wrong serial / short answer / not SLMP broken, silence no answer")
{
    static std::mutex said_mu;
    static std::vector<std::string> said;
    { std::lock_guard<std::mutex> l(said_mu); said.clear(); }
    set_log_sink([](LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(said_mu); said.push_back(m); });
    struct NoSink { ~NoSink() { set_log_sink(nullptr); } } no_sink;
    auto lines_with = [](const std::string& part) {
        std::lock_guard<std::mutex> l(said_mu);
        int n = 0;
        for(const std::string& m : said) n += m.find(part) != std::string::npos;
        return n;
    };

    Runtime rt;
    FakeSlmpServer srv;
    rt.tag("online", TagType::Bool);
    Tag* d = rt.tag("d", TagType::Float, 0);
    { std::lock_guard<std::mutex> g(srv.mutex); srv.word(kD, 0) = 5; }
    json cfg = slmp_cfg(srv, json::parse(R"([ { "tag": "d", "addr": "D0" } ])"), "4e");
    cfg["reconnect_ms"] = 100;
    cfg["timeout_ms"] = 300;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([&] { return d->get_number() == 5 && tagv("online") == 1; }));
    auto answer_with = [&](std::function<Bytes(const Bytes&)> f) { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = std::move(f); };
    // a 4E answer to the request `req`: its serial (+ `serial_off`), end code `end`, `data`
    auto answer4e = [](const Bytes& req, uint16_t end, const Bytes& data, int serial_off = 0) {
        Bytes r = { 0xD4, 0x00, static_cast<uint8_t>(req[2] + serial_off), req[3], 0x00, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00 };
        const size_t len = 2 + data.size();
        r.push_back(static_cast<uint8_t>(len)); r.push_back(static_cast<uint8_t>(len >> 8));
        r.push_back(static_cast<uint8_t>(end)); r.push_back(static_cast<uint8_t>(end >> 8));
        r.insert(r.end(), data.begin(), data.end());
        return r;
    };
    // the connection is given up for `why` (one log line naming it), and a new one reads again
    auto lost_for = [&](const char* why, std::function<Bytes(const Bytes&)> f) {
        CAPTURE(why);
        const int c0 = srv.connections;
        const int l0 = lines_with(std::string("communication error (reading: ") + why + ")");
        answer_with(std::move(f));
        REQUIRE(wait_for([&] { return lines_with(std::string("communication error (reading: ") + why + ")") > l0; }, 5000));
        answer_with(nullptr);
        REQUIRE(wait_for([&] { return srv.connections > c0 && tagv("online") == 1 && !d->device_refused(); }, 5000));
    };

    SUBCASE("an end code: Refused - greyed, the connection stays, no communication error") {
        const int c0 = srv.connections;
        answer_with([&](const Bytes& req) { return answer4e(req, 0xC056, {}); });
        REQUIRE(wait_for([&] { return d->device_refused(); }));
        CHECK(lines_with("C056") == 1);                     // said once, not at every read
        wait_for([] { return false; }, 200);
        CHECK(lines_with("C056") == 1);
        CHECK(lines_with("communication error") == 0);
        CHECK(srv.connections == c0);
        CHECK(tagv("online") == 1);
        answer_with(nullptr);
        { std::lock_guard<std::mutex> g(srv.mutex); srv.word(kD, 0) = 6; }
        REQUIRE(wait_for([&] { return d->get_number() == 6 && !d->device_refused(); }));
        CHECK(srv.connections == c0);
    }
    SUBCASE("the answer to another 4E request: Broken") {
        const uint32_t t0 = millis();
        lost_for("answer to another request", [&](const Bytes& req) { return answer4e(req, 0, { 0x05, 0x00 }, 1); });
        CHECK(millis() - t0 < 2000);
        CHECK(d->get_number() == 5);                        // (the data of that answer was not taken)
    }
    SUBCASE("an answer one word short: Broken") {
        lost_for("reading D0: 0 bytes instead of 2", [&](const Bytes& req) { return answer4e(req, 0, {}); });
    }
    SUBCASE("not an SLMP answer: Broken") {
        lost_for("not an SLMP response", [](const Bytes&) { return Bytes{ 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D }; });
    }
    SUBCASE("no answer within timeout_ms: NoAnswer") {
        const uint32_t t0 = millis();
        lost_for("timeout", [](const Bytes&) { return Bytes{ 0xAA }; });
        CHECK(millis() - t0 >= 250);                        // (waited for timeout_ms: 300)
    }
    SUBCASE("the connection closed by the PLC: Broken") {
        lost_for("connection closed", [](const Bytes&) { return Bytes{ 0xEE }; });
    }
    rt.drivers.stop_all();
}

TEST_CASE("slmp: a 4E answer to another request is not taken")
{
    Runtime rt;
    FakeSlmpServer srv;
    rt.tag("online", TagType::Bool);
    Tag* d = rt.tag("d", TagType::Float, 0);
    { std::lock_guard<std::mutex> g(srv.mutex); srv.word(kD, 0) = 3; }
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.override_answer = [&srv](const Bytes& req) {
            // answer with the right data but the serial number of some other request
            Bytes r = { 0xD4, 0x00, static_cast<uint8_t>(req[2] + 1), req[3], 0x00, 0x00, 0x00, 0xFF, 0xFF, 0x03, 0x00, 0x04, 0x00, 0x00, 0x00, 0x03, 0x00 };
            (void)srv;
            return r;
        };
    }
    REQUIRE(start(rt, slmp_cfg(srv, json::parse(R"([ { "tag": "d", "addr": "D0" } ])"), "4e")) == 1);
    sleep_ms(400);
    CHECK(d->get_number() == 0);
    CHECK(srv.connections >= 1);
    rt.drivers.stop_all();
}

// ================================================================ performance efficiency

TEST_CASE("slmp: 1000 points are read in a few requests")
{
    Runtime rt;
    FakeSlmpServer srv;
    rt.tag("online", TagType::Bool);
    json map = json::array();
    for(int i = 0; i < 800; i++) { std::string n = "d" + std::to_string(i); rt.tag(n, TagType::Float); map.push_back({ { "tag", n }, { "addr", "D" + std::to_string(i * 2) } }); }
    for(int i = 0; i < 200; i++) { std::string n = "m" + std::to_string(i); rt.tag(n, TagType::Bool); map.push_back({ { "tag", n }, { "addr", "M" + std::to_string(i) } }); }
    { std::lock_guard<std::mutex> g(srv.mutex); srv.word(kD, 1598) = 42; srv.word(kM, 12) = 0x80; }
    REQUIRE(start(rt, slmp_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("d799") == 42 && tagv("m199") == 1; }));
    // D0, D2 ... D1598 -> 2 reads of at most 960 words (D0..D958, D960..D1598), M0..M199 = 13 words -> 1 read
    auto t = read_targets(srv);
    CHECK(t.size() == 3);
    CHECK(t.count({ kD, 0, 959 }) == 1);
    CHECK(t.count({ kD, 960, 639 }) == 1);
    CHECK(t.count({ kM, 0, 13 }) == 1);
    const int r0 = srv.reads;
    const uint32_t t0 = millis();
    sleep_ms(500);
    MESSAGE("1000 points: " << (srv.reads - r0) << " requests (3 per cycle) in " << (millis() - t0) << " ms");
    rt.drivers.stop_all();
}

// ================================================================ addresses without a tag (System > Addresses)

TEST_CASE("slmp: an address without a tag is read and written, the PLC's refusal is told")
{
    Runtime rt;
    FakeSlmpServer srv;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.word(kD, 100) = 0xFFFE; srv.word(kD, 101) = 0x0001; srv.word(kD, 102) = 300;
        srv.word(kM, 1) = 0x0005;                                          // M16 and M18
        srv.word(kW, 0x1F) = 77;
    }
    rt.tag("online", TagType::Bool);
    rt.tag("d0", TagType::Int);
    json cfg = slmp_cfg(srv, json::parse(R"([ { "tag": "d0", "addr": "D0" } ])"));
    cfg["write_ranges"] = json::array({ "D0-D199", "M0-M99" });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    Driver* d = rt.drivers.all().at(0);
    REQUIRE(d->device_access());

    CHECK(ask(d, "D100").values == Strings{ "-2" });
    CHECK(ask(d, "D100", "uint32").values == Strings{ "131070" });
    CHECK(ask(d, "d100", "int16", 3).values == Strings{ "-2", "1", "300" });
    CHECK(ask(d, "W1F", "uint16").values == Strings{ "77" });             // (hexadecimal number)
    CHECK(ask(d, "M16", "", 3).values == Strings{ "1", "0", "1" });        // bit units
    CHECK(ask(d, "D102.2").values == Strings{ "1" });                      // 300 = 0x012C

    CHECK(put(d, "D110", "-5").ok);
    CHECK(put(d, "D111", "70000", "int32").ok);
    CHECK(put(d, "M17", "1").ok);
    CHECK(put(d, "M16", "0").ok);
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        CHECK(srv.word(kD, 110) == 0xFFFB);
        CHECK(srv.word(kD, 111) == 0x1170);
        CHECK(srv.word(kD, 112) == 0x0001);
        CHECK(srv.word(kM, 1) == 0x0006);
    }

    const int before = srv.writes;
    CHECK(put(d, "D500", "1").error.find("write_ranges") != std::string::npos);
    CHECK(put(d, "SD0", "1").error.find("not written") != std::string::npos);
    CHECK(put(d, "D102.2", "0").error.find("write the word") != std::string::npos);
    CHECK(put(d, "D110", "x").error.find("not a whole number") != std::string::npos);
    CHECK(ask(d, "Q5").error != "");
    CHECK(srv.writes == before);

    srv.end_code = 0xC051;
    DeviceResult r = ask(d, "D100");
    CHECK_FALSE(r.ok);
    CHECK(r.error.find("C051") != std::string::npos);
    srv.end_code = 0;
    CHECK(ask(d, "D102").values == Strings{ "300" });
    CHECK(tagv("online") == 1);
}

TEST_CASE("slmp: nonsense in the address and the value of System > Addresses sends nothing")
{
    Runtime rt;
    FakeSlmpServer srv;
    rt.tag("online", TagType::Bool);
    REQUIRE(start(rt, slmp_cfg(srv, json::array())) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    Driver* d = rt.drivers.all().at(0);
    const int reads = srv.reads, writes = srv.writes;
    const std::vector<std::string> nonsense = {
        "", " ", std::string(5000, 'D'), "\xff\xfe\xfd", "D-1", "D99999999999999999999999",
        "%s%s%n", "../../etc/passwd", "D100; reboot", "D100.99", "@", ":", "holding:", "holding:-1", "holding:1@", "coil:1@999", "\t\r" };
    for(const std::string& a : nonsense) {
        CAPTURE(a);
        DeviceResult r = ask(d, a.c_str());
        CHECK_FALSE(r.ok);
        CHECK(r.error != "");
        CHECK(r.error.size() < 300);
        r = put(d, a.c_str(), "1");
        CHECK_FALSE(r.ok);
    }
    for(const char* v : { "", " ", "1e400", "0x", "--5", "1 2", "\xff", "9999999999999999999999" }) {
        const DeviceResult r = put(d, "D100", v);
        CHECK_FALSE(r.ok);
        CHECK(r.error != "");
    }
    CHECK(put(d, "D100", std::string(5000, '7').c_str()).ok == false);
    CHECK(ask(d, "D100", "int16", -5).values.size() == 1);            // the number of values is kept in bounds
    CHECK(ask(d, "D100", "int16", 100000).values.size() == 16);
    CHECK(srv.writes == writes);
    CHECK(srv.reads == reads + 2);                                        // (the two good questions above)
    CHECK(tagv("online") == 1);
}

TEST_CASE("slmp: writes go out in the order they were made, not in the order of the tags (#452 P8)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeSlmpServer srv;
    rt.tag("online", TagType::Bool);
    // listed go first: the setpoint written before the start went out after it, and the PLC started on the old one
    Tag* go = rt.tag("go", TagType::Int);
    Tag* sp = rt.tag("sp", TagType::Int);
    json map = json::parse(R"([ { "tag": "go", "addr": "D20" }, { "tag": "sp", "addr": "D10" } ])");
    REQUIRE(start(rt, slmp_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    REQUIRE(rt.wait_writable());
    auto wrote = [&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.wrote; };
    using W = decltype(srv.wrote);

    sp->set_number(42, nullptr);
    go->set_number(1, nullptr);
    REQUIRE(wait_for([&] { return wrote().size() >= 2; }));
    CHECK(wrote() == W{ { 10, 42 }, { 20, 1 } });
    // written again before the drivers are told: once, with the newest value, at the place of the newest write
    { std::lock_guard<std::mutex> g(srv.mutex); srv.wrote.clear(); }
    go->set_number(2, nullptr);
    sp->set_number(43, nullptr);
    go->set_number(3, nullptr);
    REQUIRE(wait_for([&] { return wrote().size() >= 2; }));
    wait_for([] { return false; }, 100);
    CHECK(wrote() == W{ { 10, 43 }, { 20, 3 } });
    rt.drivers.stop_all();
}

TEST_CASE("slmp: write_ranges that names no valid range allows nothing (it does not turn into everything)")
{
    for(const json& ranges : { json::array({ "nonsense" }), json::array(), json("D0-D999") }) {
        Runtime rt;
        FakeSlmpServer srv;
        rt.tag("online", TagType::Bool);
        rt.tag("d0", TagType::Int);
        json cfg = slmp_cfg(srv, json::parse(R"([ { "tag": "d0", "addr": "D0" } ])"));
        cfg["write_ranges"] = ranges;
        REQUIRE(start(rt, cfg) == 1);
        REQUIRE(wait_for([] { return tagv("online") == 1; }));
        Driver* d = rt.drivers.all().at(0);
        const int before = srv.writes.load();
        CHECK_MESSAGE(put(d, "D110", "1").error.find("write_ranges") != std::string::npos, ranges.dump());
        REQUIRE(rt.wait_writable());
        tags().find("d0")->set_number(7, nullptr);                  // a tag of the map is not written either
        wait_for([] { return false; }, 400);                       // (time for a write to go out, if one would)
        CHECK_MESSAGE(srv.writes == before, ranges.dump());
        rt.drivers.stop_all();
    }
}

// ================================================================ a release the device refuses (issue #452, rule A)

TEST_CASE("slmp: rule A: the OFF of a held button that the PLC refuses with an end code is shown and not asked again" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeSlmpServer srv;
    rt.tag("online", TagType::Bool);
    Tag* jog = rt.tag("jog", TagType::Bool);
    REQUIRE(start(rt, slmp_cfg(srv, json::parse(R"([ { "tag": "jog", "addr": "M5" } ])"))) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    hmltest::check_refused_release_is_shown_and_not_asked_again(rt, jog, [&]() -> bool { std::lock_guard<std::mutex> g(srv.mutex); return srv.bit(kM, 5); },
                                                  [&](bool on) { srv.end_code = on ? 0x4010 : 0; });
}

TEST_CASE("slmp: a reconnect is a start: nothing is written and the value is greyed until the PLC was read on the new connection (review 5 re-check, P3)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeSlmpServer srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.word(kD, 100) = 5; }
    hmltest::LinkProxy proxy(srv.port());
    rt.tag("online", TagType::Bool);
    Tag* d100 = rt.tag("d100", TagType::Int);
    rt.tag("m0", TagType::Bool);
    json cfg = slmp_cfg(srv, json::parse(R"([ { "tag": "d100", "addr": "D100" }, { "tag": "m0", "addr": "M0" } ])"));
    cfg["port"] = proxy.port();
    cfg["timeout_ms"] = 3000;
    hmltest::check_reconnect_reads_first(rt, proxy, cfg, d100, [&] { std::lock_guard<std::mutex> g(srv.mutex); return static_cast<double>(srv.word(kD, 100)); },
                                         [&](double v) { std::lock_guard<std::mutex> g(srv.mutex); srv.word(kD, 100) = static_cast<uint16_t>(v); }, 5, true);
}

TEST_CASE("slmp: \"default_swap_words\" of the driver is the word order of every 32-bit row; a row may say its own (review 5, FR10)")
{
    Runtime rt;
    FakeSlmpServer srv;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.word(kD, 102) = 0x0002; srv.word(kD, 103) = 0x0001;      // low word first: 0x00010002 = 65538; high first: 131073
    }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "a", "own_off", "own_on" }) rt.tag(n, TagType::Float);
    json cfg = slmp_cfg(srv, json::parse(R"([
        { "tag": "a",       "addr": "D102", "dtype": "int32" },
        { "tag": "own_off", "addr": "D102", "dtype": "int32", "swap_words": false },
        { "tag": "own_on",  "addr": "D102", "dtype": "int32", "swap_words": true }
    ])"));
    cfg["default_swap_words"] = true;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    REQUIRE(wait_for([] { return tagv("a") != 0 && tagv("own_off") != 0; }));
    CHECK(tagv("a") == 131073);
    CHECK(tagv("own_off") == 65538);
    CHECK(tagv("own_on") == 131073);
}

TEST_CASE("slmp: the driver's own \"swap_words\" is not the default of the rows - no runtime ever used it - and is named (review 5, Q2)")
{
    Runtime rt;
    FakeSlmpServer srv;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.word(kD, 102) = 0x0002; srv.word(kD, 103) = 0x0001;      // low word first: 65538
    }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "a", "own_on" }) rt.tag(n, TagType::Float);
    json cfg = slmp_cfg(srv, json::parse(R"([
        { "tag": "a",      "addr": "D102", "dtype": "uint32" },
        { "tag": "own_on", "addr": "D102", "dtype": "uint32", "swap_words": true }
    ])"));
    cfg["swap_words"] = true;
    static std::mutex said_mu;
    static int named;
    { std::lock_guard<std::mutex> l(said_mu); named = 0; }
    set_log_sink([](LogLevel, const std::string& m) {
        std::lock_guard<std::mutex> l(said_mu);
        if(m.find("slmp: \"swap_words\" among the settings of the driver is not used, and never was") != std::string::npos) named++;
    });
    struct NoSink { ~NoSink() { set_log_sink(nullptr); } } no_sink;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    REQUIRE(wait_for([] { return tagv("a") != 0 && tagv("own_on") != 0; }));
    CHECK(tagv("a") == 65538);                                 // as without the key (131073 with it read as the default)
    CHECK(tagv("own_on") == 131073);
    std::lock_guard<std::mutex> l(said_mu);
    CHECK(named == 1);
}

// inc / dec / toggle are read-modify-write (#531)
TEST_CASE("slmp: inc / dec / toggle read the PLC first - three quick presses count three, a bit toggled twice is back (#531)")
{
    Runtime rt;
    FakeSlmpServer srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.word(kD, 100) = 10; srv.word(kD, 102) = 250; srv.word(kD, 104) = 0x0004; }
    rt.tag("online", TagType::Bool);
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 1000);
    Tag* s = rt.tag("s", TagType::Float, 0);
    Tag* m = rt.tag("m", TagType::Bool, 0);
    Tag* big = rt.tag("big", TagType::Int, 0);
    json cfg = slmp_cfg(srv, json::parse(R"([ { "tag": "n", "addr": "D100" }, { "tag": "s", "addr": "D102", "scale": 0.1 }, { "tag": "m", "addr": "M21" },
                                              { "tag": "big", "addr": "D104", "dtype": "s32" } ])"));
    cfg["poll_ms"] = 3000;                                   // (slow rounds: only the presses read between them)
    json arr = json::array({ cfg });
    drivers().register_builtins();
    REQUIRE(drivers().load(&arr) == 1);
    for(Tag* t : { n, s, m, big }) t->set_device_driver("slmp");
    REQUIRE(rt.wait_writable());
    const int writes = srv.writes.load();
    auto press = [&](Tag* t, const WriteInput& in) { CHECK(write_tag(*t, in, { WriteFrom::Action }).ok()); rt.pump(); };
    for(int i = 0; i < 3; i++) press(n, WriteInput::add(1));
    press(s, WriteInput::add(-0.5));
    press(m, WriteInput::toggle());
    press(m, WriteInput::toggle());
    press(big, WriteInput::add(-10));
    REQUIRE(wait_for([&] { return srv.writes.load() - writes == 7; }));
    std::lock_guard<std::mutex> g(srv.mutex);
    CHECK(srv.word(kD, 100) == 13);
    CHECK(srv.word(kD, 102) == 245);
    CHECK_FALSE(srv.bit(kM, 21));
    CHECK(srv.word(kD, 104) == 0xFFFA);                      // 4 - 10 = -6
    CHECK(srv.word(kD, 105) == 0xFFFF);
}

TEST_CASE("slmp: over UDP - reads, writes, silence and a port nobody listens on (#627)")
{
    Runtime rt;
    FakeSlmpServer srv(true);
    rt.tag("online", TagType::Bool);
    Tag* d = rt.tag("d", TagType::Float, 0);
    Tag* m = rt.tag("m", TagType::Bool, 0);
    { std::lock_guard<std::mutex> g(srv.mutex); srv.word(kD, 10) = 42; }
    json cfg = slmp_cfg(srv, json::parse(R"([ { "tag": "d", "addr": "D10" }, { "tag": "m", "addr": "M5" } ])"), "4e");
    cfg["transport"] = "udp";
    cfg["reconnect_ms"] = 100;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([&] { return d->get_number() == 42 && tagv("online") == 1; }));

    // a write goes out as one datagram, and is read back
    m->set_number(1, nullptr);
    REQUIRE(wait_for([&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.bit(kM, 5); }));
    REQUIRE(wait_for([&] { return m->get_number() == 1; }));

    // no answer: offline, then a new socket (a late answer goes to the old port), and it reads again
    const int c0 = srv.connections;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = [](const Bytes&) { return Bytes{ 0xAA }; }; }
    REQUIRE(wait_for([] { return tagv("online") == 0; }, 4000));
    { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = nullptr; srv.word(kD, 10) = 43; }
    REQUIRE(wait_for([&] { return d->get_number() == 43 && tagv("online") == 1; }, 6000));
    CHECK(srv.connections > c0);
    rt.drivers.stop_all();
}

TEST_CASE("slmp: over UDP with \"local_port\" - every request from that port, also after no answer (#715)")
{
    Runtime rt;
    FakeSlmpServer srv(true);
    uint16_t mine = 0;
    {   // a UDP port that was free a moment ago
        FakeSlmpServer gone(true);
        mine = gone.port();
    }
    rt.tag("online", TagType::Bool);
    Tag* d = rt.tag("d", TagType::Float, 0);
    { std::lock_guard<std::mutex> g(srv.mutex); srv.word(kD, 10) = 42; }
    json cfg = slmp_cfg(srv, json::parse(R"([ { "tag": "d", "addr": "D10" } ])"), "4e");
    cfg["transport"] = "udp";
    cfg["local_port"] = mine;
    cfg["reconnect_ms"] = 100;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([&] { return d->get_number() == 42 && tagv("online") == 1; }));
    { std::lock_guard<std::mutex> g(srv.mutex); CHECK(srv.connections == 1); }

    // no answer: offline, a new socket - on the same port this time - and it reads again
    { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = [](const Bytes&) { return Bytes{ 0xAA }; }; }
    REQUIRE(wait_for([] { return tagv("online") == 0; }, 4000));
    // it answers again
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.word(kD, 10) = 43;
        srv.override_answer = nullptr;
    }
    REQUIRE(wait_for([&] { return d->get_number() == 43 && tagv("online") == 1; }, 6000));
    { std::lock_guard<std::mutex> g(srv.mutex); CHECK(srv.connections == 1); }       // (one port all the time: the PLC's connection names it)
    rt.drivers.stop_all();
}

TEST_CASE("slmp: \"local_port\" taken by another program - not connected, and the log names the port (#715)")
{
    Runtime rt;
    FakeSlmpServer srv(true);
    // another program holds a UDP port (on every address, as a program that serves it does)
    const sock_t other = socket(AF_INET, SOCK_DGRAM, 0);
    REQUIRE(other != kBadSock);
    struct Close { sock_t s; ~Close() { close_sock(s); } } close_other{ other };
    sockaddr_in any{};
    any.sin_family = AF_INET;
    any.sin_addr.s_addr = htonl(INADDR_ANY);
    REQUIRE(bind(other, reinterpret_cast<sockaddr*>(&any), sizeof(any)) == 0);
    socklen_t any_len = sizeof(any);
    REQUIRE(getsockname(other, reinterpret_cast<sockaddr*>(&any), &any_len) == 0);
    rt.tag("online", TagType::Bool, 1);
    rt.tag("d", TagType::Float, 0);
    json cfg = slmp_cfg(srv, json::parse(R"([ { "tag": "d", "addr": "D0" } ])"), "4e");
    cfg["transport"] = "udp";
    cfg["local_port"] = ntohs(any.sin_port);
    static std::mutex mu;
    static int said;
    { std::lock_guard<std::mutex> l(mu); said = 0; }
    set_log_sink([](LogLevel, const std::string& m) {
        std::lock_guard<std::mutex> l(mu);
        if(m.find("(local_port) is in use or not allowed") != std::string::npos) said++;
    });
    struct NoSink { ~NoSink() { set_log_sink(nullptr); } } no_sink;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([] { std::lock_guard<std::mutex> l(mu); return said > 0; }, 4000));
    CHECK(tagv("online") == 0);
    { std::lock_guard<std::mutex> g(srv.mutex); CHECK(srv.requests.empty()); }
    rt.drivers.stop_all();
}

TEST_CASE("slmp: over UDP to a port nobody listens on - offline, and the log says so")
{
    Runtime rt;
    uint16_t port = 0;
    {   // a port that was free a moment ago
        FakeSlmpServer gone(true);
        port = gone.port();
    }
    rt.tag("online", TagType::Bool, 1);
    rt.tag("d", TagType::Float, 0);
    json cfg{ { "type", "slmp" }, { "host", "127.0.0.1" }, { "port", port }, { "transport", "udp" }, { "poll_ms", 20 },
              { "timeout_ms", 300 }, { "status_tag", "online" }, { "map", json::parse(R"([ { "tag": "d", "addr": "D0" } ])") } };
    static std::mutex mu;
    static int refused;
    { std::lock_guard<std::mutex> l(mu); refused = 0; }
    set_log_sink([](LogLevel, const std::string& m) {
        std::lock_guard<std::mutex> l(mu);
        if(m.find("(UDP)") != std::string::npos && m.find("nothing answers on this UDP port") != std::string::npos) refused++;
    });
    struct NoSink { ~NoSink() { set_log_sink(nullptr); } } no_sink;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([] { std::lock_guard<std::mutex> l(mu); return refused > 0; }, 4000));
    CHECK(tagv("online") == 0);
    rt.drivers.stop_all();
}
