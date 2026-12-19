// End-to-end tests for the Modbus TCP client driver against an in-process fake server
// (127.0.0.1, ephemeral port). Covers register decoding, scaling, writes, access modes,
// exceptions and reconnection.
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
#include "comm_watch.hpp"
#include "lvgl_fixture.hpp"
#include "reconnect_read_first.hpp"
#include "refused_release.hpp"
#include "util.hpp"
#include "modbus_link.hpp"
#include "project.hpp"
#include "write_tag.hpp"
#include "temp_dir.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace hml;
namespace fs = std::filesystem;
using hmltest::Runtime;

namespace {

// ---------------------------------------------------------------- fake Modbus TCP server

class FakeModbusServer {
public:
    explicit FakeModbusServer(uint16_t port = 0)             // 0 = any free port
    {
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
        listen_ = socket(AF_INET, SOCK_STREAM, 0);
        REQUIRE(listen_ != kBadSock);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(port);
        REQUIRE(bind(listen_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
        REQUIRE(listen(listen_, 1) == 0);
        socklen_t len = sizeof(addr);
        REQUIRE(getsockname(listen_, reinterpret_cast<sockaddr*>(&addr), &len) == 0);
        port_ = ntohs(addr.sin_port);
        running_ = true;
        thread_ = std::thread([this] { run(); });
    }

    ~FakeModbusServer()
    {
        running_ = false;
        if(thread_.joinable()) thread_.join();
        close_sock(listen_);
    }

    uint16_t port() const { return port_; }

    // Register tables (guard with lock() when the server is running)
    std::array<uint16_t, 64> holding{}, input{};
    std::array<bool, 64>     coils{}, discrete{};
    std::mutex               mutex;
    std::lock_guard<std::mutex> lock() { return std::lock_guard<std::mutex>(mutex); }

    uint8_t          unit_expected = 1;
    std::atomic<int> exception_fc{ 0 };        // reply with exception code 2 to this function code
    std::atomic<bool> kick{ false };            // drop the current client once
    std::atomic<int> connections{ 0 };
    std::atomic<int> bad_unit{ 0 };
    std::array<std::atomic<int>, 17> fc_count{};
    std::set<uint16_t> polled_holding;          // addresses seen in FC3 requests (guarded by mutex)
    // what the requests asked for (one request per mapped item)
    struct Asked { uint8_t fc; uint16_t addr, qty; bool operator==(const Asked& o) const { return fc == o.fc && addr == o.addr && qty == o.qty; } };
    std::vector<Asked> asked;                   // every read request (guarded by mutex)
    std::vector<Asked> written;                 // every write request, in the order they came (qty: the value of 05 / 06) (guarded by mutex)
    std::set<uint16_t> no_holding;              // holding registers the unit does not have: a read that touches one is refused (guarded by mutex)
    std::atomic<int>   most{ 0 };               // > 0: more registers or bits than this in one read are refused (exception 3)
    std::atomic<int>   over{ 0 };               // ... or (1) not answered, (2) the connection is closed, (3) only `most` are answered
    std::atomic<bool>  mute{ false };           // nothing is answered
    std::atomic<int>   delay_ms{ 0 };           // the unit takes this long for an answer
    std::atomic<int>   requests{ 0 };
    std::vector<std::chrono::steady_clock::time_point> asked_at;   // when each read came (guarded by mutex; #579)
    std::atomic<int>   gateway_silent_unit{ -1 };  // a gateway: a request for this unit gets exception 0x0B (the unit behind it did not answer)
    std::atomic<bool>  bad_tid{ false };        // the next answer carries another transaction id
    std::atomic<int>   silent_unit{ -1 };       // a gateway: a request for this unit gets no answer (#523)
    std::atomic<int>   silent_asked{ 0 };       // requests that came for silent_unit
    std::atomic<int>   late_unit{ -1 };         // a gateway: a request for this unit is answered late_ms later (#523)
    std::atomic<int>   late_ms{ 0 };
    std::atomic<int>   late_answers{ 0 };       // answers sent late
    std::atomic<bool>  wrong_fc{ false };       // the next answer is to another function
    std::atomic<bool>  short_read{ false };     // the next read of holding registers is answered with fewer bytes than asked for
    std::vector<Asked> asked_since(size_t from) { auto g = lock(); return std::vector<Asked>(asked.begin() + static_cast<std::ptrdiff_t>(std::min(from, asked.size())), asked.end()); }
    size_t asked_count() { auto g = lock(); return asked.size(); }

    int count(int fc) const { return fc_count[static_cast<size_t>(fc)].load(); }

private:
    static bool recv_all(sock_t s, uint8_t* buf, int len)
    {
        while(len > 0) {
            int n = static_cast<int>(recv(s, reinterpret_cast<char*>(buf), len, 0));
            if(n <= 0) return false;
            buf += n; len -= n;
        }
        return true;
    }

    static bool wait_readable(sock_t s, int ms)
    {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(s, &set);
        timeval tv{ 0, ms * 1000 };
        return select(static_cast<int>(s + 1), &set, nullptr, nullptr, &tv) > 0;
    }

    void run()
    {
        while(running_) {
            if(!wait_readable(listen_, 20)) continue;
            sock_t c = accept(listen_, nullptr, nullptr);
            if(c == kBadSock) continue;
            connections++;
            serve(c);
            close_sock(c);
        }
    }

    void serve(sock_t c)
    {
        while(running_) {
            if(kick.exchange(false)) return;
            if(!wait_readable(c, 20)) continue;
            uint8_t hdr[7];
            if(!recv_all(c, hdr, 7)) return;
            int len = ((hdr[4] << 8) | hdr[5]) - 1;
            if(len < 1 || len > 260) return;
            uint8_t pdu[260];
            if(!recv_all(c, pdu, len)) return;
            if(hdr[6] != unit_expected) bad_unit++;
            if(hdr[6] == silent_unit) { silent_asked++; continue; }
            const bool late = hdr[6] == late_unit;
            if(late) std::this_thread::sleep_for(std::chrono::milliseconds(late_ms.load()));

            uint8_t resp[260];
            int rlen = 0;
            if(hdr[6] == gateway_silent_unit) { resp[0] = static_cast<uint8_t>(pdu[0] | 0x80); resp[1] = 0x0B; rlen = 2; }
            else rlen = handle(pdu, len, resp);
            if(rlen == 0) continue;                                      // (no answer)
            if(rlen < 0) return;                                         // (the connection is closed)
            if(wrong_fc.exchange(false)) resp[0] = static_cast<uint8_t>(resp[0] == 0x04 ? 0x03 : 0x04);
            uint8_t frame[7 + 260];
            std::memcpy(frame, hdr, 7);
            if(bad_tid.exchange(false)) frame[1] = static_cast<uint8_t>(frame[1] ^ 0x5A);
            frame[4] = static_cast<uint8_t>((rlen + 1) >> 8);
            frame[5] = static_cast<uint8_t>((rlen + 1) & 0xFF);
            std::memcpy(frame + 7, resp, static_cast<size_t>(rlen));
            if(send(c, reinterpret_cast<const char*>(frame), 7 + rlen, 0) != 7 + rlen) return;
            if(late) late_answers++;
        }
    }

    int handle(const uint8_t* pdu, int len, uint8_t* resp)
    {
        uint8_t fc = pdu[0];
        if(fc <= 16) fc_count[fc]++;
        uint16_t addr = static_cast<uint16_t>((pdu[1] << 8) | pdu[2]);
        uint16_t qty = len >= 5 ? static_cast<uint16_t>((pdu[3] << 8) | pdu[4]) : 0;
        if(mute) return 0;
        if(exception_fc == fc) { resp[0] = static_cast<uint8_t>(fc | 0x80); resp[1] = 2; return 2; }
        requests++;
        if(delay_ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms.load()));

        std::lock_guard<std::mutex> g(mutex);
        if(fc >= 1 && fc <= 4) {
            asked.push_back({ fc, addr, qty });
            asked_at.push_back(std::chrono::steady_clock::now());
            if(most > 0 && qty > most) {
                if(over == 1) return 0;
                if(over == 2) return -1;
                if(over == 3) qty = static_cast<uint16_t>(most.load());
                else { resp[0] = static_cast<uint8_t>(fc | 0x80); resp[1] = 3; return 2; }
            }
            if(fc == 0x03 && short_read.exchange(false)) { resp[0] = fc; resp[1] = static_cast<uint8_t>(qty * 2); resp[2] = 0; return 3; }
            if(fc == 0x03)
                for(int i = 0; i < qty; i++)
                    if(no_holding.count(static_cast<uint16_t>(addr + i))) { resp[0] = static_cast<uint8_t>(fc | 0x80); resp[1] = 2; return 2; }
        }
        if(fc == 0x05 || fc == 0x06 || fc == 0x0F || fc == 0x10) written.push_back({ fc, addr, fc == 0x05 || fc == 0x06 ? static_cast<uint16_t>((pdu[3] << 8) | pdu[4]) : qty });
        switch(fc) {
            case 0x01: case 0x02: {
                const auto& bits = fc == 0x01 ? coils : discrete;
                int nbytes = (qty + 7) / 8;
                resp[0] = fc; resp[1] = static_cast<uint8_t>(nbytes);
                std::memset(resp + 2, 0, static_cast<size_t>(nbytes));
                for(int i = 0; i < qty; i++) if(bits[(addr + i) % bits.size()]) resp[2 + i / 8] |= static_cast<uint8_t>(1 << (i % 8));
                return 2 + nbytes;
            }
            case 0x03: case 0x04: {
                const auto& regs = fc == 0x03 ? holding : input;
                if(fc == 0x03) for(int i = 0; i < qty; i++) polled_holding.insert(static_cast<uint16_t>(addr + i));
                resp[0] = fc; resp[1] = static_cast<uint8_t>(qty * 2);
                for(int i = 0; i < qty; i++) {
                    uint16_t v = regs[(addr + i) % regs.size()];
                    resp[2 + i * 2] = static_cast<uint8_t>(v >> 8);
                    resp[3 + i * 2] = static_cast<uint8_t>(v & 0xFF);
                }
                return 2 + qty * 2;
            }
            case 0x05:
                coils[addr % coils.size()] = pdu[3] == 0xFF;
                std::memcpy(resp, pdu, 5);
                return 5;
            case 0x06:
                holding[addr % holding.size()] = static_cast<uint16_t>((pdu[3] << 8) | pdu[4]);
                std::memcpy(resp, pdu, 5);
                return 5;
            case 0x10: {
                for(int i = 0; i < qty; i++) holding[(addr + i) % holding.size()] = static_cast<uint16_t>((pdu[6 + i * 2] << 8) | pdu[7 + i * 2]);
                std::memcpy(resp, pdu, 5);
                return 5;
            }
            default:
                resp[0] = static_cast<uint8_t>(fc | 0x80); resp[1] = 1;
                return 2;
        }
    }

    sock_t            listen_ = kBadSock;
    uint16_t          port_ = 0;
    std::atomic<bool> running_{ false };
    std::thread       thread_;
};

// ---------------------------------------------------------------- helpers

template <class Pred>
bool wait_for(Pred pred, uint32_t timeout_ms = 3000)
{
    uint32_t t0 = millis();
    for(;;) {
        tags().dispatch(false);           // deliver UI writes to the driver, like the main loop does
        if(pred()) return true;
        if(millis() - t0 > timeout_ms) return false;
        sleep_ms(5);
    }
}

json modbus_cfg(const FakeModbusServer& srv, const json& map, int poll_ms = 20)
{
    return json{ { "type", "modbus_tcp" }, { "host", "127.0.0.1" }, { "port", srv.port() }, { "unit_id", 1 },
                 { "poll_ms", poll_ms }, { "timeout_ms", 500 }, { "status_tag", "online" }, { "map", map } };
}

int start_modbus(Runtime& rt, const json& cfg)
{
    json arr = json::array({ cfg });
    return rt.drivers.load(&arr);
}

double tagv(const char* name) { return tags().find(name)->get_number(); }

} // namespace

// ---------------------------------------------------------------- tests


namespace {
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

TEST_CASE("modbus: an address without a tag is read and written, an exception is told")
{
    Runtime rt;
    FakeModbusServer srv;
    srv.holding[10] = 0xFFFE; srv.holding[11] = 0x0001; srv.holding[12] = 300;
    srv.input[5] = 1234;
    srv.coils[3] = true; srv.coils[5] = true;
    srv.discrete[0] = true;
    rt.tag("online", TagType::Bool);
    rt.tag("h0", TagType::Int);
    REQUIRE(start_modbus(rt, modbus_cfg(srv, json::parse(R"([ { "tag": "h0", "area": "holding", "addr": 0 } ])"))) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    Driver* d = rt.drivers.all().at(0);
    REQUIRE(d->device_access());

    // registers: unsigned unless asked otherwise, a 32-bit value has its high word first
    CHECK(ask(d, "holding:10").values == Strings{ "65534" });
    CHECK(ask(d, "HR 10", "int16").values == Strings{ "-2" });
    CHECK(ask(d, "holding:10", "uint32").values == Strings{ "4294836225" });   // 0xFFFE0001
    CHECK(ask(d, "holding:10", "uint16", 3).values == Strings{ "65534", "1", "300" });
    CHECK(ask(d, "input:5").values == Strings{ "1234" });
    CHECK(ask(d, "coil:3", "", 3).values == Strings{ "1", "0", "1" });
    CHECK(ask(d, "discrete:0").values == Strings{ "1" });
    CHECK(ask(d, "holding:12@1").values == Strings{ "300" });

    CHECK(put(d, "holding:20", "777").ok);
    CHECK(put(d, "holding:21", "-2", "int16").ok);
    CHECK(put(d, "holding:22", "70000", "int32").ok);
    CHECK(put(d, "coil:7", "1").ok);
    CHECK(put(d, "coil:3", "0").ok);
    {
        auto g = srv.lock();
        CHECK(srv.holding[20] == 777);
        CHECK(srv.holding[21] == 0xFFFE);
        CHECK(srv.holding[22] == 0x0001);
        CHECK(srv.holding[23] == 0x1170);
        CHECK(srv.coils[7]);
        CHECK_FALSE(srv.coils[3]);
    }

    CHECK(put(d, "input:5", "1").error.find("cannot be written") != std::string::npos);
    CHECK(put(d, "holding:20", "70000").error.find("uint16") != std::string::npos);
    CHECK(put(d, "coil:7", "yes").error.find("0 or 1") != std::string::npos);
    CHECK(ask(d, "D100").error.find("holding:100") != std::string::npos);
    CHECK(ask(d, "holding:70000").error != "");
    CHECK(ask(d, "holding:1@300").error.find("unit") != std::string::npos);

    // an exception is told on the page; the connection and the tags go on
    srv.exception_fc = 4;
    DeviceResult r = ask(d, "input:5");
    CHECK_FALSE(r.ok);
    CHECK(r.error.find("illegal data address") != std::string::npos);
    srv.exception_fc = 0;
    CHECK(ask(d, "input:5").values == Strings{ "1234" });
    CHECK(tagv("online") == 1);
}

TEST_CASE("modbus: connects, reports status and polls every area and data type")
{
    Runtime rt;
    FakeModbusServer srv;
    {
        auto g = srv.lock();
        srv.holding[0] = 1234;
        srv.holding[1] = 0xFFFE;              // s16 -2
        srv.holding[2] = 250;                 // scaled
        srv.holding[3] = 0x0001; srv.holding[4] = 0x0002;     // u32 65538, swapped 131073
        srv.holding[5] = 0xFFFF; srv.holding[6] = 0xFFFF;     // s32 -1
        srv.holding[7] = 0x3FC0; srv.holding[8] = 0x0000;     // float 1.5
        srv.holding[9] = 0x0000; srv.holding[10] = 0x3FC0;    // float 1.5 with swapped words
        srv.holding[11] = 7;                  // unknown dtype -> u16
        srv.input[0] = 42;
        srv.coils[3] = true;
        srv.discrete[1] = true;
    }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "u16", "s16", "scaled", "u32", "u32sw", "s32", "f32", "f32sw", "odd", "in", "coil", "di" }) rt.tag(n, TagType::Float);

    json map = json::parse(R"([
        { "tag": "u16",    "area": "holding", "addr": 0 },
        { "tag": "s16",    "area": "holding", "addr": 1, "dtype": "s16" },
        { "tag": "scaled", "area": "holding", "addr": 2, "scale": 0.1, "offset": -5 },
        { "tag": "u32",    "area": "holding", "addr": 3, "dtype": "u32" },
        { "tag": "u32sw",  "area": "holding", "addr": 3, "dtype": "uint32", "swap_words": true },
        { "tag": "s32",    "area": "holding", "addr": 5, "dtype": "int32" },
        { "tag": "f32",    "area": "holding", "addr": 7, "dtype": "float" },
        { "tag": "f32sw",  "area": "holding", "addr": 9, "dtype": "real", "swap_words": true },
        { "tag": "odd",    "area": "holding", "addr": 11, "dtype": "quaternion" },
        { "tag": "in",     "area": "input",   "addr": 0 },
        { "tag": "coil",   "area": "coil",    "addr": 3 },
        { "tag": "di",     "area": "discrete","addr": 1 },
        { "tag": "ghost",  "area": "holding", "addr": 20 }
    ])");
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map)) == 1);

    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    REQUIRE(wait_for([] { return tagv("di") == 1 && tagv("f32sw") != 0; }));
    CHECK(tagv("u16") == doctest::Approx(1234));
    CHECK(tagv("s16") == doctest::Approx(-2));
    CHECK(tagv("scaled") == doctest::Approx(20));          // 250 * 0.1 - 5
    CHECK(tagv("u32") == doctest::Approx(65538));
    CHECK(tagv("u32sw") == doctest::Approx(131073));
    CHECK(tagv("s32") == doctest::Approx(-1));
    CHECK(tagv("f32") == doctest::Approx(1.5));
    CHECK(tagv("f32sw") == doctest::Approx(1.5));
    CHECK(tagv("odd") == doctest::Approx(7));
    CHECK(tagv("in") == doctest::Approx(42));
    CHECK(tagv("coil") == doctest::Approx(1));
    CHECK(tagv("di") == doctest::Approx(1));
    CHECK(srv.bad_unit == 0);
    CHECK(srv.count(0x03) > 0);
    CHECK(srv.count(0x04) > 0);
    CHECK(srv.count(0x01) > 0);
    CHECK(srv.count(0x02) > 0);
    CHECK(srv.count(0x06) == 0);                          // polling never writes

    SUBCASE("changes on the server show up in the tags") {
        { auto g = srv.lock(); srv.holding[0] = 99; srv.coils[3] = false; }
        CHECK(wait_for([] { return tagv("u16") == 99 && tagv("coil") == 0; }));
    }
    SUBCASE("stopping the driver clears the status tag") {
        rt.drivers.stop_all();
        CHECK(tagv("online") == 0);
    }
}

TEST_CASE("modbus: writes from the UI are sent with the right function code and encoding")
{
    Runtime rt;
    FakeModbusServer srv;
    rt.tag("online", TagType::Bool);
    rt.tag("h16", TagType::Int);
    rt.tag("hs16", TagType::Int);
    rt.tag("hscaled", TagType::Float);
    rt.tag("h32", TagType::Float);
    rt.tag("h32sw", TagType::Float);
    rt.tag("hf", TagType::Float);
    rt.tag("c", TagType::Bool);
    json map = json::parse(R"([
        { "tag": "h16",     "area": "holding", "addr": 0 },
        { "tag": "hs16",    "area": "holding", "addr": 1, "dtype": "s16" },
        { "tag": "hscaled", "area": "holding", "addr": 2, "scale": 0.1, "offset": -5 },
        { "tag": "h32",     "area": "holding", "addr": 3, "dtype": "u32" },
        { "tag": "h32sw",   "area": "holding", "addr": 5, "dtype": "s32", "swap_words": true },
        { "tag": "hf",      "area": "holding", "addr": 7, "dtype": "float" },
        { "tag": "c",       "area": "coil",    "addr": 2 }
    ])");
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));

    REQUIRE(rt.wait_writable());
    tags().find("h16")->set_number(1234, nullptr);
    tags().find("hs16")->set_number(-2, nullptr);
    tags().find("hscaled")->set_number(20, nullptr);       // raw = (20 + 5) / 0.1 = 250
    tags().find("h32")->set_number(65538, nullptr);
    tags().find("h32sw")->set_number(-2, nullptr);         // 0xFFFFFFFE, words swapped -> FFFE FFFF
    tags().find("hf")->set_number(1.5, nullptr);
    tags().find("c")->set_number(1, nullptr);

    REQUIRE(wait_for([&] { auto g = srv.lock(); return srv.coils[2] && srv.holding[7] != 0 && srv.holding[0] == 1234; }));
    auto g = srv.lock();
    CHECK(srv.holding[0] == 1234);
    CHECK(srv.holding[1] == 0xFFFE);
    CHECK(srv.holding[2] == 250);
    CHECK(srv.holding[3] == 0x0001);
    CHECK(srv.holding[4] == 0x0002);
    CHECK(srv.holding[5] == 0xFFFE);
    CHECK(srv.holding[6] == 0xFFFF);
    CHECK(srv.holding[7] == 0x3FC0);
    CHECK(srv.holding[8] == 0x0000);
    CHECK(srv.coils[2]);
    CHECK(srv.count(0x06) == 3);                           // three 16-bit registers
    CHECK(srv.count(0x10) == 3);                           // three 32-bit values
    CHECK(srv.count(0x05) == 1);
}

TEST_CASE("modbus: writes go out in the order they were made, not in the order of the tags (#452 P8)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    rt.tag("online", TagType::Bool);
    // listed go first: the setpoint written before the start bit went out after it, and the PLC started on the old one
    Tag* go = rt.tag("go", TagType::Bool);
    Tag* sp = rt.tag("sp", TagType::Int);
    Tag* a = rt.tag("a", TagType::Int);
    Tag* b = rt.tag("b", TagType::Int);
    json map = json::parse(R"([
        { "tag": "go", "area": "coil",    "addr": 1 },
        { "tag": "sp", "area": "holding", "addr": 10 },
        { "tag": "a",  "area": "holding", "addr": 11 },
        { "tag": "b",  "area": "holding", "addr": 12 }
    ])");
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    REQUIRE(rt.wait_writable());
    using W = FakeModbusServer::Asked;
    auto written = [&] { auto g = srv.lock(); return srv.written; };

    sp->set_number(42, nullptr);
    go->set_number(1, nullptr);
    REQUIRE(wait_for([&] { return written().size() >= 2; }));
    CHECK(written() == std::vector<W>{ { 0x06, 10, 42 }, { 0x05, 1, 0xFF00 } });

    // a tag written again before the drivers are told: once, with its newest value, at the place of its newest write -
    // "set 1, set 0" is no pulse
    { auto g = srv.lock(); srv.written.clear(); }
    a->set_number(1, nullptr);
    b->set_number(2, nullptr);
    a->set_number(3, nullptr);
    go->set_number(0, nullptr);
    go->set_number(1, nullptr);
    go->set_number(0, nullptr);
    REQUIRE(wait_for([&] { return written().size() >= 3; }));
    sleep_ms(100);
    CHECK(written() == std::vector<W>{ { 0x06, 12, 2 }, { 0x06, 11, 3 }, { 0x05, 1, 0x0000 } });
    rt.drivers.stop_all();
}

TEST_CASE("modbus: a value outside the tag's limits is shown as the device holds it, a slider's write takes the nearest limit" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    { auto g = srv.lock(); srv.holding[0] = 1234; }
    rt.tag("online", TagType::Bool);
    Tag* sp = tags().create("sp", TagType::Int, nullptr, true, 0, 100);
    REQUIRE(start_modbus(rt, modbus_cfg(srv, json::parse(R"([{ "tag": "sp", "area": "holding", "addr": 0 }])"), 10)) == 1);
    REQUIRE(wait_for([] { return tagv("sp") == 1234; }));      // not clamped to 100
    sleep_ms(60);
    { auto g = srv.lock(); CHECK(srv.holding[0] == 1234); CHECK(srv.count(0x06) == 0); }   // and nothing is written back

    REQUIRE(rt.wait_writable());
    write_tag(*sp, WriteInput::clamped(500), { WriteFrom::Widget });      // the operator's slider is limited to 100 (write_tag.hpp)
    REQUIRE(wait_for([&] { auto g = srv.lock(); return srv.holding[0] == 100; }));
    CHECK(sp->get_number() == doctest::Approx(100));
}

TEST_CASE("modbus: written values are not overwritten by a stale poll")
{
    Runtime rt;
    FakeModbusServer srv;
    { auto g = srv.lock(); srv.holding[0] = 5; }
    rt.tag("online", TagType::Bool);
    Tag* sp = rt.tag("sp", TagType::Int);
    REQUIRE(start_modbus(rt, modbus_cfg(srv, json::parse(R"([{ "tag": "sp", "area": "holding", "addr": 0 }])"), 10)) == 1);
    REQUIRE(wait_for([] { return tagv("sp") == 5; }));

    for(int v = 10; v <= 30; v += 10) {
        REQUIRE(rt.wait_writable());
        sp->set_number(v, nullptr);
        REQUIRE(wait_for([&] { auto g = srv.lock(); return srv.holding[0] == v; }));
    }
    // let several polls go by: the tag must still hold the last written value
    sleep_ms(100);
    wait_for([] { return false; }, 50);
    CHECK(sp->get_number() == doctest::Approx(30));
    auto g = srv.lock();
    CHECK(srv.holding[0] == 30);
}

TEST_CASE("modbus: access modes")
{
    Runtime rt;
    FakeModbusServer srv;
    { auto g = srv.lock(); srv.holding[0] = 1; srv.holding[1] = 2; srv.holding[2] = 3; srv.holding[3] = 6; srv.holding[4] = 7; srv.input[0] = 4; srv.discrete[0] = true; }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "rw", "ro", "wo", "in", "di", "c", "typo", "upper" }) rt.tag(n, TagType::Float);
    json map = json::parse(R"([
        { "tag": "rw", "area": "holding", "addr": 0 },
        { "tag": "ro", "area": "holding", "addr": 1, "access": "ro" },
        { "tag": "wo", "area": "holding", "addr": 2, "access": "WO" },
        { "tag": "in", "area": "input",   "addr": 0 },
        { "tag": "di", "area": "discrete","addr": 0 },
        { "tag": "c",  "area": "coil",    "addr": 0, "access": "ro" },
        { "tag": "typo", "area": "holding", "addr": 3, "access": "r0" },
        { "tag": "upper", "area": "holding", "addr": 4, "access": "RW" }
    ])");
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map)) == 1);
    // (online: the values come during the first round, the driver takes writes once it is complete)
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("rw") == 1 && tagv("ro") == 2 && tagv("in") == 4 && tagv("di") == 1 && tagv("typo") == 6 && tagv("upper") == 7; }));
    CHECK(tagv("wo") == 0);                                 // write-only: never polled
    {
        auto g = srv.lock();
        CHECK(srv.polled_holding.count(0) == 1);
        CHECK(srv.polled_holding.count(1) == 1);
        CHECK(srv.polled_holding.count(2) == 0);
    }

    REQUIRE(rt.wait_writable());
    tags().find("wo")->set_number(77, nullptr);
    REQUIRE(wait_for([&] { auto g = srv.lock(); return srv.holding[2] == 77; }));
    tags().find("upper")->set_number(78, nullptr);                // "RW" is rw
    REQUIRE(wait_for([&] { auto g = srv.lock(); return srv.holding[4] == 78; }));

    // read-only / input / discrete tags: UI writes never reach the wire
    int before06 = srv.count(0x06), before05 = srv.count(0x05);
    tags().find("ro")->set_number(50, nullptr);
    tags().find("in")->set_number(50, nullptr);
    tags().find("di")->set_number(0, nullptr);
    tags().find("c")->set_number(1, nullptr);
    tags().find("typo")->set_number(50, nullptr);                 // an access it does not know: read only (#452), not rw
    tags().dispatch(false);
    sleep_ms(150);
    CHECK(srv.count(0x06) == before06);
    CHECK(srv.count(0x05) == before05);
    auto g = srv.lock();
    CHECK(srv.holding[1] == 2);
    CHECK(srv.holding[3] == 6);
    CHECK_FALSE(srv.coils[0]);
}

namespace {
std::mutex g_access_mu;
std::vector<std::string> g_access_log;
void access_capture(LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(g_access_mu); g_access_log.push_back(m); }
}

TEST_CASE("drivers: the access of a map row - any case of the letters; one it does not know is read only, said once (issue #452)" * doctest::test_suite("safety"))
{
    const json rows = json::parse(R"([ {}, { "access": "RW" }, { "access": "Ro" }, { "access": "wo" }, { "access": "r0" }, { "access": "read" },
                                       { "access": "writeonly" }, { "access": 1 }, { "access": null } ])");
    CHECK(map_access(rows[0], "rw") == "rw");
    CHECK(map_access(rows[0], "ro") == "ro");                    // (the default of the driver: an input register, an OPC UA node)
    CHECK(map_access(rows[1], "ro") == "rw");
    CHECK(map_access(rows[2], "rw") == "ro");
    CHECK(map_access(rows[3], "rw") == "wo");
    for(size_t i = 4; i <= 7; i++) { CAPTURE(rows[i].dump()); CHECK(map_access(rows[i], "rw") == "ro"); }
    CHECK(map_access(rows[8], "rw") == "rw");                    // null: not written
    {
        std::lock_guard<std::mutex> l(g_access_mu);
        g_access_log.clear();
    }
    set_log_sink(access_capture);
    map_access(rows[4], "rw", "slmp", "speed");
    map_access(rows[1], "rw", "slmp", "speed");                  // (a known one says nothing)
    map_access(rows[4], "rw");                                   // (without a driver: --check, --capabilities - nothing in the log)
    set_log_sink(nullptr);
    std::lock_guard<std::mutex> l(g_access_mu);
    REQUIRE(g_access_log.size() == 1);
    CHECK(g_access_log[0].find("slmp: tag 'speed': unknown access \"r0\": read only") != std::string::npos);
}

TEST_CASE("modbus: an exception response keeps the connection and the other items alive")
{
    Runtime rt;
    FakeModbusServer srv;
    { auto g = srv.lock(); srv.holding[0] = 11; srv.input[0] = 22; }
    srv.exception_fc = 0x03;
    rt.tag("online", TagType::Bool);
    rt.tag("h", TagType::Float);
    rt.tag("in", TagType::Float);
    json map = json::parse(R"([ { "tag": "h", "area": "holding", "addr": 0 }, { "tag": "in", "area": "input", "addr": 0 } ])");
    // what the log says about it (the driver's thread writes it)
    static std::mutex said_mu;
    static std::vector<std::string> said;
    { std::lock_guard<std::mutex> l(said_mu); said.clear(); }
    set_log_sink([](LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(said_mu); said.push_back(m); });
    struct NoSink { ~NoSink() { set_log_sink(nullptr); } } no_sink;
    auto count = [](const char* part) {
        std::lock_guard<std::mutex> l(said_mu);
        return std::count_if(said.begin(), said.end(), [part](const std::string& m) { return m.find(part) != std::string::npos; });
    };
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("in") == 22; }));
    sleep_ms(300);                                          // (several polls)
    // The refusal is said once for the item, not at every poll (review 5 FR7: 145 MB of log a day and the system log
    // pushed out in 83 minutes - two lines in turn, so that the folding of repeated lines never applied)
    CHECK(count("reading 'h' (unit 1, holding:0): the unit refuses: illegal data address (2)") == 1);
    CHECK(count("refuses") == 1);
    CHECK(count("exception fc") == 0);
    CHECK(tagv("h") == 0);                                  // FC3 answered with an exception
    CHECK(tagv("online") == 1);
    CHECK(srv.connections == 1);
    // the tag does not hold the machine's value, and says so: the display greys it, its alarm is "not checked"
    // (review 4 SAF11: it kept its initial value, shown as good)
    CHECK(tags().find("h")->device_refused());
    CHECK_FALSE(tags().find("in")->device_refused());

    srv.exception_fc = 0;
    CHECK(wait_for([] { return tagv("h") == 11; }));
    CHECK_FALSE(tags().find("h")->device_refused());
    CHECK(srv.connections == 1);
    CHECK(wait_for([&] { return count("'h' (unit 1, holding:0) can be read again") == 1; }));     // (and that it is read again: once)
    // refused again later, with a value already read: said too (the value shown is an old one)
    srv.exception_fc = 0x04;
    CHECK(wait_for([] { return tags().find("in")->device_refused(); }));
    CHECK_FALSE(tags().find("h")->device_refused());
    srv.exception_fc = 0;
    CHECK(wait_for([] { return !tags().find("in")->device_refused(); }));
}

TEST_CASE("modbus: reconnects after the server drops the connection")
{
    Runtime rt;
    FakeModbusServer srv;
    { auto g = srv.lock(); srv.holding[0] = 1; }
    rt.tag("online", TagType::Bool);
    rt.tag("h", TagType::Float);
    REQUIRE(start_modbus(rt, modbus_cfg(srv, json::parse(R"([{ "tag": "h", "area": "holding", "addr": 0 }])"))) == 1);
    REQUIRE(wait_for([] { return tagv("h") == 1; }));
    CHECK(srv.connections == 1);

    // The server drops the client; the driver notices on its next poll and reconnects at once
    // (the offline blip on the status tag is too short to observe from here).
    srv.kick = true;
    REQUIRE(wait_for([&] { return srv.connections == 2; }, 5000));
    { auto g = srv.lock(); srv.holding[0] = 2; }
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("h") == 2; }, 5000));
    CHECK(srv.connections == 2);
}

TEST_CASE("modbus: with nobody listening the driver stays offline and stops promptly")
{
    Runtime rt;
    uint16_t free_port;
    { FakeModbusServer probe; free_port = probe.port(); }   // closed again: nothing listens there now
    rt.tag("online", TagType::Bool, 1);
    rt.tag("h", TagType::Float);
    json cfg = json{ { "type", "modbus_tcp" }, { "host", "127.0.0.1" }, { "port", free_port }, { "poll_ms", 20 }, { "timeout_ms", 300 },
                     { "status_tag", "online" }, { "map", json::parse(R"([{ "tag": "h", "area": "holding", "addr": 0 }])") } };
    REQUIRE(start_modbus(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 0; }, 3000));

    uint32_t t0 = millis();
    rt.drivers.stop_all();
    CHECK(millis() - t0 < 1500);
    CHECK(tagv("h") == 0);
}

TEST_CASE("modbus: writes made while offline are not sent when the PLC comes; the values come back from it")
{
    Runtime rt;
    uint16_t free_port;
    { FakeModbusServer probe; free_port = probe.port(); }
    rt.tag("online", TagType::Bool, 1);
    rt.tag("h", TagType::Int);
    rt.tag("g", TagType::Int);
    json cfg = json{ { "type", "modbus_tcp" }, { "host", "127.0.0.1" }, { "port", free_port }, { "poll_ms", 20 }, { "timeout_ms", 300 },
                     { "status_tag", "online" }, { "map", json::parse(R"([{ "tag": "h", "area": "holding", "addr": 0 },
                                                                         { "tag": "g", "area": "holding", "addr": 1 }])") } };
    REQUIRE(start_modbus(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 0; }, 3000));
    // a script that writes a setpoint twice a second, for minutes, with no PLC: far more writes
    // than the queue holds. One other tag was written once, before all of them.
    tags().find("g")->set_number(7, nullptr);
    tags().dispatch(false);
    for(int i = 1; i <= 300; i++) { tags().find("h")->set_number(i, nullptr); tags().dispatch(false); }

    FakeModbusServer srv(free_port);                           // the PLC comes up
    REQUIRE(wait_for([] { return tagv("online") == 1; }, 8000));
    // (they were kept and sent then: a press of a button a long while later, setpoints from minutes ago)
    REQUIRE(wait_for([] { return tagv("h") == 0 && tagv("g") == 0; }, 3000));      // what the PLC holds
    CHECK(srv.count(0x06) == 0);
    tags().find("g")->set_number(8, nullptr);                  // with the connection: written
    tags().dispatch(false);
    REQUIRE(wait_for([&] { auto g = srv.lock(); return srv.holding[1] == 8; }, 3000));
}

TEST_CASE("modbus: configuration defaults and validation")
{
    Runtime rt;
    FakeModbusServer srv;
    srv.unit_expected = 9;
    { auto g = srv.lock(); srv.holding[0] = 3; }
    rt.tag("h", TagType::Float);

    SUBCASE("unit_id is sent in every request") {
        json cfg = modbus_cfg(srv, json::parse(R"([{ "tag": "h", "addr": 0 }])"));   // area defaults to holding
        cfg["unit_id"] = 9;
        cfg.erase("status_tag");
        REQUIRE(start_modbus(rt, cfg) == 1);
        REQUIRE(wait_for([] { return tagv("h") == 3; }));
        CHECK(srv.bad_unit == 0);
    }
    SUBCASE("a wrong unit id is still answered by this lenient server, but counted") {
        REQUIRE(start_modbus(rt, modbus_cfg(srv, json::parse(R"([{ "tag": "h", "addr": 0 }])"))) == 1);
        REQUIRE(wait_for([] { return tagv("h") == 3; }));
        CHECK(srv.bad_unit > 0);
    }
    SUBCASE("a map whose tags are all unknown still yields a driver that polls nothing") {
        REQUIRE(start_modbus(rt, modbus_cfg(srv, json::parse(R"([{ "tag": "nope", "addr": 0 }])"))) == 1);
        sleep_ms(100);
        CHECK(srv.count(0x03) == 0);
    }
}

namespace {
std::mutex g_mlog_mutex;
std::vector<std::string> g_mlog;
struct MLog {
    MLog() { { std::lock_guard<std::mutex> l(g_mlog_mutex); g_mlog.clear(); }
             set_log_sink([](LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(g_mlog_mutex); g_mlog.push_back(m); }); }
    ~MLog() { set_log_sink(nullptr); }
    int count(const std::string& part) const { std::lock_guard<std::mutex> l(g_mlog_mutex); int n = 0; for(const auto& m : g_mlog) if(m.find(part) != std::string::npos) n++; return n; }
};
} // namespace

TEST_CASE("modbus: a value that does not fit the register is not written; a silent device is not online")
{
    // (a u16 written 70000 went out as 4464, an s16 40000 came back -25536)
    Runtime rt;
    FakeModbusServer srv;
    rt.tag("online", TagType::Bool, 0);
    rt.tag("u", TagType::Int);
    rt.tag("s", TagType::Int);
    MLog log;
    json cfg = json{ { "type", "modbus_tcp" }, { "host", "127.0.0.1" }, { "port", srv.port() }, { "poll_ms", 20 }, { "timeout_ms", 300 },
                     { "status_tag", "online" }, { "map", json::parse(R"([{ "tag": "u", "area": "holding", "addr": 0 },
                                                                         { "tag": "s", "area": "holding", "addr": 1, "dtype": "s16" }])") } };
    REQUIRE(start_modbus(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }, 3000));
    REQUIRE(rt.wait_writable());
    tags().find("u")->set_number(70000, nullptr);
    tags().find("s")->set_number(40000, nullptr);
    tags().dispatch(false);
    sleep_ms(300);
    CHECK(log.count("does not fit u16") == 1);
    CHECK(log.count("does not fit s16") == 1);
    CHECK(srv.count(0x06) == 0);
    tags().find("u")->set_number(65535, nullptr);                // the edge fits
    tags().dispatch(false);
    REQUIRE(wait_for([&] { auto g = srv.lock(); return srv.holding[0] == 65535; }, 3000));
}

// ================================================================ write_ranges (review 4 SEC18: Modbus took it without a word and limited nothing)

TEST_CASE("modbus: write_ranges - only the registers and coils it lists are written, by a tag or from System > Addresses" * doctest::test_suite("safety"))
{
    Runtime rt;
    MLog log;
    FakeModbusServer srv;
    rt.tag("online", TagType::Bool);
    for(const char* n : { "in", "out", "wide", "c_in", "c_out" }) rt.tag(n, TagType::Int);
    json cfg = modbus_cfg(srv, json::parse(R"([
        { "tag": "in",    "area": "holding", "addr": 10 },
        { "tag": "out",   "area": "holding", "addr": 20 },
        { "tag": "wide",  "area": "holding", "addr": 19, "dtype": "u32" },
        { "tag": "c_in",  "area": "coil",    "addr": 3 },
        { "tag": "c_out", "area": "coil",    "addr": 8 } ])"));
    cfg["write_ranges"] = json::array({ "holding:10-19", "Coil: 0-7", "holding:30", "nonsense" });
    REQUIRE(start_modbus(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    // said once when the project is loaded, as the other PLC drivers say it
    CHECK(log.count("tag 'out': holding:20 is not written (outside \"write_ranges\")") == 1);
    CHECK(log.count("tag 'wide': holding:19 is not written (outside \"write_ranges\")") == 1);     // (its second register is 20)
    CHECK(log.count("tag 'c_out': coil:8 is not written (outside \"write_ranges\")") == 1);
    CHECK(log.count("write_ranges: \"nonsense\" is not a range like") == 1);

    REQUIRE(rt.wait_writable());
    for(const char* n : { "in", "out", "wide", "c_in", "c_out" }) tags().find(n)->set_number(1, nullptr);
    REQUIRE(wait_for([&] { auto g = srv.lock(); return srv.holding[10] == 1 && srv.coils[3]; }));
    wait_for([] { return false; }, 300);                        // (time for the others to go out, if they would)
    {
        auto g = srv.lock();
        CHECK(srv.holding[20] == 0);
        CHECK(srv.holding[19] == 0);
        CHECK_FALSE(srv.coils[8]);
    }
    CHECK(srv.count(0x06) == 1);
    CHECK(srv.count(0x10) == 0);
    CHECK(srv.count(0x05) == 1);
    // ... and the driver says which do not go out, and why, when it is asked before the tag changes (write_tag, step 4:
    // the "Not sent" sign - test_write_pipeline.cpp)
    Driver* d = rt.drivers.all().at(0);
    for(const char* n : { "out", "wide", "c_out" }) { CAPTURE(n); CHECK(d->write_route(*tags().find(n), Value::number(1)) == WriteProblem::NotAllowed); }
    for(const char* n : { "in", "c_in" }) { CAPTURE(n); CHECK_FALSE(d->write_route(*tags().find(n), Value::number(1))); }
    write_notices_clear();

    // an address typed on the device: the same rule, and the page says why
    CHECK(put(d, "holding:15", "7").ok);
    CHECK(put(d, "holding:30", "8").ok);
    CHECK(put(d, "coil:7", "1").ok);
    CHECK(put(d, "holding:20", "9").error == "not written: outside \"write_ranges\"");
    CHECK(put(d, "holding:19", "9", "uint32").error == "not written: outside \"write_ranges\"");
    CHECK(put(d, "coil:8", "1").error == "not written: outside \"write_ranges\"");
    CHECK(ask(d, "holding:20").ok);                            // reading is not limited
    auto g = srv.lock();
    CHECK(srv.holding[15] == 7);
    CHECK(srv.holding[30] == 8);
    CHECK(srv.coils[7]);
    CHECK(srv.holding[20] == 0);
}

TEST_CASE("modbus: write_ranges that names no valid range allows nothing (it does not turn into everything)" * doctest::test_suite("safety"))
{
    for(const json& ranges : { json::array({ "nonsense" }), json::array(), json("holding:0-99"), json::array({ "input:0-9" }), json::array({ "holding:9-0" }),
                               json::array({ "holding:0-70000" }), json::array({ 5 }) }) {
        Runtime rt;
        FakeModbusServer srv;
        rt.tag("online", TagType::Bool);
        rt.tag("h0", TagType::Int);
        json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "h0", "area": "holding", "addr": 0 } ])"));
        cfg["write_ranges"] = ranges;
        REQUIRE(start_modbus(rt, cfg) == 1);
        REQUIRE(wait_for([] { return tagv("online") == 1; }));
        Driver* d = rt.drivers.all().at(0);
        CHECK_MESSAGE(put(d, "holding:5", "1").error.find("write_ranges") != std::string::npos, ranges.dump());
        REQUIRE(rt.wait_writable());
        tags().find("h0")->set_number(7, nullptr);                  // a tag of the map is not written either
        wait_for([] { return false; }, 300);
        CHECK_MESSAGE(srv.count(0x06) + srv.count(0x10) + srv.count(0x05) + srv.count(0x0F) == 0, ranges.dump());
        rt.drivers.stop_all();
    }
}

TEST_CASE("modbus link: connecting to a closed port says \"refused\", and gives up within the wait")
{
    // (Windows tells "refused" only after about 2 s: with a 1 s wait it said "no answer - check the cable")
    uint16_t closed;
    { FakeModbusServer probe; closed = probe.port(); }
    auto s = make_tcp_stream("127.0.0.1", closed, 300);
    const auto t0 = std::chrono::steady_clock::now();
    CHECK_FALSE(s->open());
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    CHECK_MESSAGE(s->last_error().rfind("refused", 0) == 0, s->last_error());
    CHECK(ms < 4000);                                             // (at most the wait: 1 s, 2.5 s on Windows)
    // a server that is there: connected
    FakeModbusServer srv;
    auto ok = make_tcp_stream("127.0.0.1", srv.port(), 300);
    CHECK(ok->open());
}

// issue #452, rule A (and review 4, S14): with the real driver and a server
TEST_CASE("modbus: rule A: the OFF of a held button made while the PLC is away is not sent when it is back - the PLC's ON is read; a refused write is told" * doctest::test_suite("safety"))
{
    Runtime rt;
    auto srv = std::make_unique<FakeModbusServer>();
    const uint16_t port = srv->port();
    rt.tag("online", TagType::Bool);
    Tag* jog = rt.tag("jog", TagType::Bool);
    Tag* sp = rt.tag("sp", TagType::Int);
    json map = json::parse(R"([ { "tag": "jog", "area": "coil", "addr": 0 }, { "tag": "sp", "area": "holding", "addr": 0 } ])");
    REQUIRE(start_modbus(rt, modbus_cfg(*srv, map)) == 1);
    Driver* d = rt.drivers.all()[0];
    auto wait_polling = [&](auto pred, uint32_t ms) {            // (as the main loop)
        const uint32_t t0 = millis();
        for(;;) {
            tags().dispatch(false);
            if(pred()) return true;
            if(millis() - t0 > ms) return false;
            sleep_ms(5);
        }
    };
    REQUIRE(wait_polling([] { return tagv("online") == 1; }, 3000));
    for(int i = 0; i < 3; i++) tags().dispatch(false);
    jog->set_number(1, nullptr);                                 // the press
    REQUIRE(wait_polling([&] { auto g = srv->lock(); return srv->coils[0]; }, 3000));

    srv.reset();                                                 // the PLC goes
    REQUIRE(wait_polling([] { return tagv("online") == 0; }, 5000));
    { HeldRelease release; jog->set_number(0, nullptr); }        // the finger is lifted ("on_release"): not sent, not kept
    sp->set_number(5, nullptr);                                  // and something else is written: dropped, as before
    tags().dispatch(false);
    CHECK_FALSE(d->takes_writes());
    bool said = false;
    for(const WriteNotice& n : write_notices(millis(), 60000)) said = said || (n.tag == "jog" && n.why == WriteProblem::NotConnected);
    CHECK(said);

    srv = std::make_unique<FakeModbusServer>(port);              // it is back, with the coil still ON: that is the truth now
    { auto g = srv->lock(); srv->coils[0] = true; }
    REQUIRE(wait_polling([] { return tagv("online") == 1 && tagv("jog") == 1; }, 9000));
    wait_polling([] { return false; }, 1500);                    // (rounds of reading: nothing goes out by itself)
    CHECK(srv->count(0x05) == 0);
    CHECK(srv->count(0x06) == 0);
    { auto g = srv->lock(); CHECK(srv->coils[0]); }
    CHECK(tagv("sp") == 0);

    // the PLC refuses a write with an exception: told (the screen shows it, write_watch.cpp)
    srv->exception_fc = 0x06;
    sp->set_number(6, nullptr);
    REQUIRE(wait_polling([&] {
        for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == "sp" && n.why == WriteProblem::Refused) return true;
        return false;
    }, 3000));
    write_notices_clear();
}

// issue #417: what waited in the queue when the connection went was thrown away without a word
TEST_CASE("modbus: writes made as the PLC goes are each said on the screen - sent, or \"Not sent\"" * doctest::test_suite("safety"))
{
    Runtime rt;
    write_notices_clear();
    auto srv = std::make_unique<FakeModbusServer>();
    rt.tag("online", TagType::Bool);
    std::vector<Tag*> sp;
    json map = json::array();
    for(int i = 0; i < 6; i++) {
        sp.push_back(rt.tag("sp" + std::to_string(i), TagType::Int));
        map.push_back(json{ { "tag", "sp" + std::to_string(i) }, { "area", "holding" }, { "addr", i } });
    }
    REQUIRE(start_modbus(rt, modbus_cfg(*srv, map)) == 1);
    auto wait_polling = [&](auto pred, uint32_t ms) {
        const uint32_t t0 = millis();
        for(;;) {
            tags().dispatch(false);
            if(pred()) return true;
            if(millis() - t0 > ms) return false;
            sleep_ms(5);
        }
    };
    REQUIRE(wait_polling([] { return tagv("online") == 1; }, 3000));
    for(int i = 0; i < 3; i++) tags().dispatch(false);
    sp[0]->set_number(1, nullptr);
    REQUIRE(wait_polling([&] { auto g = srv->lock(); return srv->holding[0] == 1; }, 3000));     // (writes are taken)

    srv.reset();                                                 // the PLC goes ...
    for(Tag* t : sp) t->set_number(9, nullptr);                  // ... as six setpoints are written
    tags().dispatch(false);
    REQUIRE(wait_polling([] { return tagv("online") == 0; }, 5000));
    // none of them reached the PLC, and every one is said: no connection, or no answer for the one that was on the wire.
    // (The link is said to be down before the driver has said what it dropped: wait for the notices, not for "online"
    // alone - on a slow machine the first one came a moment after the look.)
    auto said_of = [](const std::vector<WriteNotice>& said, int i) {
        return std::any_of(said.begin(), said.end(), [&](const WriteNotice& n) { return n.tag == "sp" + std::to_string(i) && (n.why == WriteProblem::NotConnected || n.why == WriteProblem::NoAnswer); });
    };
    wait_polling([&] { const auto said = write_notices(millis(), 60000); for(int i = 0; i < 6; i++) if(!said_of(said, i)) return false; return true; }, 3000);
    const std::vector<WriteNotice> said = write_notices(millis(), 60000);
    for(int i = 0; i < 6; i++) {
        CAPTURE(i);
        CHECK(said_of(said, i));
    }
    write_notices_clear();
}

// The rule for a write without a connection is one, in the base (driver.hpp): every driver with a connection asks it,
// and tells what became of each write - a driver that does not leaves a refused OFF of a held button unseen.
TEST_CASE("drivers: every PLC driver takes its writes through Driver::accept_write and reports them with write_done" * doctest::test_suite("safety"))
{
    for(const char* name : { "driver_modbus.cpp", "driver_fins.cpp", "driver_slmp.cpp", "driver_s7.cpp", "driver_enip.cpp", "driver_opcua_client.cpp" }) {
        CAPTURE(name);
        std::string src = read_file((hmltest::source_dir() / "src" / name).u8string(), 4u << 20).value_or("");
        REQUIRE_FALSE(src.empty());
        // (a driver on the common flow takes and reports its writes through FlowDriver - #483)
        if(src.find(": public FlowDriver") != std::string::npos)
            src = read_file((hmltest::source_dir() / "src" / "driver_flow.cpp").u8string(), 4u << 20).value_or("");
        CHECK(src.find("accept_write(") != std::string::npos);
        CHECK(src.find("write_done(") != std::string::npos);
        CHECK(src.find("writes_waiting()") != std::string::npos);
    }
}

// ================================================================ a release the device refuses (issue #452, rule A)

TEST_CASE("modbus: rule A: the OFF of a held button that the PLC refuses with an exception is shown and not asked again" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    rt.tag("online", TagType::Bool);
    Tag* jog = rt.tag("jog", TagType::Bool);
    REQUIRE(start_modbus(rt, modbus_cfg(srv, json::parse(R"([ { "tag": "jog", "area": "coil", "addr": 0 } ])"))) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    hmltest::check_refused_release_is_shown_and_not_asked_again(rt, jog, [&]() -> bool { auto g = srv.lock(); return srv.coils[0]; },
                                                  [&](bool on) { srv.exception_fc = on ? 0x05 : 0; });
}

TEST_CASE("modbus: a reconnect is a start: nothing is written until the device was read on the new connection (review 5 re-check, P3)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    { auto g = srv.lock(); srv.holding[10] = 5; }
    hmltest::LinkProxy proxy(srv.port());
    rt.tag("online", TagType::Bool);
    Tag* count = rt.tag("count", TagType::Int);
    rt.tag("run", TagType::Bool);
    json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "count", "area": "holding", "addr": 10 }, { "tag": "run", "area": "coil", "addr": 1 } ])"));
    cfg["port"] = proxy.port();
    cfg["timeout_ms"] = 3000;
    // (#483: connected at the TCP connection, before the first round - the moment between is looked at)
    hmltest::check_reconnect_reads_first(rt, proxy, cfg, count, [&] { auto g = srv.lock(); return static_cast<double>(srv.holding[10]); },
                                         [&](double v) { auto g = srv.lock(); srv.holding[10] = static_cast<uint16_t>(v); }, 5, true);
}

// ================================================================ "swap_words" of the driver (review 5, FR10)
// The designer offered "swap words" among the settings of the Modbus driver; the runtime read it in the rows of the map
// only, and the map table had no such column: ticking it did nothing, and --check said nothing.

TEST_CASE("modbus: \"default_swap_words\" of the driver is the word order of every 32-bit row; a row may say its own (review 5, FR10)")
{
    Runtime rt;
    FakeModbusServer srv;
    {
        auto g = srv.lock();
        srv.holding[3] = 0x0001; srv.holding[4] = 0x0002;         // high word first: 65538; low word first: 131073
    }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "a", "own_off", "own_on", "w" }) rt.tag(n, TagType::Float);
    const json map = json::parse(R"([
        { "tag": "a",       "area": "holding", "addr": 3, "dtype": "uint32" },
        { "tag": "own_off", "area": "holding", "addr": 3, "dtype": "uint32", "swap_words": false },
        { "tag": "own_on",  "area": "holding", "addr": 3, "dtype": "uint32", "swap_words": true },
        { "tag": "w",       "area": "holding", "addr": 20, "dtype": "uint32" }
    ])");
    SUBCASE("the driver says it: every row without its own is swapped") {
        json cfg = modbus_cfg(srv, map);
        cfg["default_swap_words"] = true;
        REQUIRE(start_modbus(rt, cfg) == 1);
        REQUIRE(wait_for([] { return tagv("online") == 1; }));
        REQUIRE(wait_for([] { return tagv("own_on") != 0 && tagv("a") != 0; }));
        CHECK(tagv("a") == doctest::Approx(131073));
        CHECK(tagv("own_off") == doctest::Approx(65538));           // the row's own word wins
        CHECK(tagv("own_on") == doctest::Approx(131073));
        // ... and a write goes out the same way: the low word first
        REQUIRE(rt.wait_writable());
        tags().find("w")->set_number(65538, nullptr);
        REQUIRE(wait_for([&] { auto g = srv.lock(); return srv.holding[20] != 0 || srv.holding[21] != 0; }));
        auto g = srv.lock();
        CHECK(srv.holding[20] == 0x0002);
        CHECK(srv.holding[21] == 0x0001);
    }
    SUBCASE("the driver does not say it: as ever, only the rows that say so") {
        REQUIRE(start_modbus(rt, modbus_cfg(srv, map)) == 1);
        REQUIRE(wait_for([] { return tagv("online") == 1; }));
        REQUIRE(wait_for([] { return tagv("own_on") != 0 && tagv("a") != 0; }));
        CHECK(tagv("a") == doctest::Approx(65538));
        CHECK(tagv("own_off") == doctest::Approx(65538));
        CHECK(tagv("own_on") == doctest::Approx(131073));
    }
}

// ================================================================ the driver's own "swap_words" (review 5, Q2)
// The designer of 0.9.1 offered "swap words" among the settings of the Modbus TCP driver and no runtime used it. Read as
// the default of the rows (FR10, for some hours of main), a project that had it ticked read u32 65538 as 131073 and
// wrote 100000 with its words the other way round after an update. The key stays without effect and is named.

TEST_CASE("modbus: a project of 0.9.1 with the driver's own \"swap_words\" reads and writes every value as 0.9.1 did; the key is named (review 5, Q2)")
{
    Runtime rt;
    FakeModbusServer srv;
    {
        auto g = srv.lock();
        const uint16_t init[] = { 1, 2, 16840, 52429, 65535, 31072, 1, 2, 777 };
        for(size_t i = 0; i < 9; i++) srv.holding[i] = init[i];
    }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "u", "f", "s", "own", "w16", "wu", "wf", "ws", "wown" }) rt.tag(n, TagType::Float);
    // (the map of the trial that was run against the runtime of v0.9.1: the values below are what it logged and wrote)
    const json map = json::parse(R"([
        { "tag": "u",    "area": "holding", "addr": 0,  "dtype": "u32" },
        { "tag": "f",    "area": "holding", "addr": 2,  "dtype": "f32" },
        { "tag": "s",    "area": "holding", "addr": 4,  "dtype": "s32" },
        { "tag": "own",  "area": "holding", "addr": 6,  "dtype": "u32", "swap_words": true },
        { "tag": "w16",  "area": "holding", "addr": 8,  "dtype": "u16" },
        { "tag": "wu",   "area": "holding", "addr": 20, "dtype": "u32" },
        { "tag": "wf",   "area": "holding", "addr": 22, "dtype": "f32" },
        { "tag": "ws",   "area": "holding", "addr": 24, "dtype": "s32" },
        { "tag": "wown", "area": "holding", "addr": 26, "dtype": "u32", "swap_words": true }
    ])");
    static std::mutex said_mu;
    static std::vector<std::string> said;
    { std::lock_guard<std::mutex> l(said_mu); said.clear(); }
    set_log_sink([](LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(said_mu); said.push_back(m); });
    struct NoSink { ~NoSink() { set_log_sink(nullptr); } } no_sink;
    auto named = [] {
        std::lock_guard<std::mutex> l(said_mu);
        int n = 0;
        for(const std::string& m : said) if(m.find("\"swap_words\" among the settings of the driver is not used, and never was") != std::string::npos
                                           && m.find("\"default_swap_words\": true") != std::string::npos) n++;
        return n;
    };
    auto write_all = [&] {
        REQUIRE(rt.wait_writable());
        tags().find("wu")->set_number(100000, nullptr);
        tags().find("wf")->set_number(25.5, nullptr);
        tags().find("ws")->set_number(-100000, nullptr);
        tags().find("wown")->set_number(100000, nullptr);
        REQUIRE(wait_for([&] { auto g = srv.lock(); return (srv.holding[26] != 0 || srv.holding[27] != 0) && (srv.holding[24] != 0 || srv.holding[25] != 0); }));
    };
    auto words = [&](int a) { auto g = srv.lock(); return std::pair<int, int>(srv.holding[a], srv.holding[a + 1]); };
    json cfg = modbus_cfg(srv, map);

    SUBCASE("\"swap_words\": true on the driver, as the designer of 0.9.1 wrote it") {
        cfg["swap_words"] = true;
        REQUIRE(start_modbus(rt, cfg) == 1);
        REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("w16") != 0 && tagv("own") != 0; }));
        // read: what v0.9.1 logged ("V u=65538.0 f=25.10000038147 s=-34464.0 own=131073.0 w16=777.0")
        CHECK(tagv("u") == 65538);                                   // (131073 with the key read as the default)
        CHECK(tagv("f") == doctest::Approx(25.1));                   // (-107613760)
        CHECK(tagv("s") == -34464);                                  // (2036400127)
        CHECK(tagv("own") == 131073);
        CHECK(tagv("w16") == 777);                                   // (0)
        // written: what v0.9.1 put into the PLC
        write_all();
        CHECK(words(20) == std::pair<int, int>(1, 34464));           // (34464, 1)
        CHECK(words(22) == std::pair<int, int>(16844, 0));           // (0, 16844)
        CHECK(words(24) == std::pair<int, int>(65534, 31072));       // (31072, 65534)
        CHECK(words(26) == std::pair<int, int>(34464, 1));
        CHECK(named() == 1);                                         // said once, with the key to use
    }
    SUBCASE("\"swap_words\": false on the driver: nothing to say") {
        cfg["swap_words"] = false;
        REQUIRE(start_modbus(rt, cfg) == 1);
        REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("own") != 0; }));
        CHECK(tagv("u") == 65538);
        CHECK(named() == 0);
    }
    SUBCASE("\"default_swap_words\": the 32-bit rows the other way round, a 16-bit row as it is") {
        cfg["default_swap_words"] = true;
        REQUIRE(start_modbus(rt, cfg) == 1);
        REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("w16") != 0 && tagv("own") != 0; }));
        CHECK(tagv("u") == 131073);
        CHECK(tagv("s") == 2036400127);
        CHECK(tagv("own") == 131073);
        CHECK(tagv("w16") == 777);                                   // (a 16-bit row has no word order: swapped, it read 0)
        write_all();
        CHECK(words(20) == std::pair<int, int>(34464, 1));
        CHECK(words(24) == std::pair<int, int>(31072, 65534));
        CHECK(named() == 0);
    }
}

TEST_CASE("modbus: \"swap_words\" in a 16-bit row changes nothing (it read 0)")
{
    Runtime rt;
    FakeModbusServer srv;
    { auto g = srv.lock(); srv.holding[0] = 777; srv.holding[1] = 65535; }
    rt.tag("online", TagType::Bool);
    rt.tag("a", TagType::Float);
    rt.tag("b", TagType::Float);
    REQUIRE(start_modbus(rt, modbus_cfg(srv, json::parse(R"([ { "tag": "a", "area": "holding", "addr": 0, "swap_words": true },
                                                             { "tag": "b", "area": "holding", "addr": 1, "dtype": "s16", "swap_words": true } ])"))) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("a") != 0 && tagv("b") != 0; }));
    CHECK(tagv("a") == 777);
    CHECK(tagv("b") == -1);
}

// ================================================================ the unit id (review 5, Q3)
// "unit_id 255 is not a whole number 0 .. 247: 247 is used": 255 is the usual unit id of a Modbus TCP device addressed
// by its IP alone, 0.9.1 sent the number as written, and the HMI lost its PLC after an update.

TEST_CASE("modbus tcp: unit_id 248 .. 255 is sent as it is written (review 5, Q3)")
{
    for(int unit : { 255, 248, 0 }) {
        CAPTURE(unit);
        Runtime rt;
        FakeModbusServer srv;
        srv.unit_expected = static_cast<uint8_t>(unit);
        { auto g = srv.lock(); srv.holding[0] = 4711; }
        rt.tag("online", TagType::Bool);
        rt.tag("h", TagType::Float);
        json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "h", "area": "holding", "addr": 0 } ])"));
        cfg["unit_id"] = unit;
        CHECK(driver_address_problem(cfg, "modbus_tcp").empty());
        REQUIRE(start_modbus(rt, cfg) == 1);
        REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("h") == 4711; }));
        CHECK(srv.bad_unit == 0);                                 // (every request went to that unit: 247 was asked)
    }
    // a row of the map may name its own unit: the same numbers
    Runtime rt;
    FakeModbusServer srv;
    srv.unit_expected = 255;
    { auto g = srv.lock(); srv.holding[0] = 4711; }
    rt.tag("online", TagType::Bool);
    rt.tag("h", TagType::Float);
    REQUIRE(start_modbus(rt, modbus_cfg(srv, json::parse(R"([ { "tag": "h", "area": "holding", "addr": 0, "unit_id": 255 } ])"))) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("h") == 4711; }));
    CHECK(srv.bad_unit == 0);
}

TEST_CASE("modbus: an address that names no device - unit 300, port 99999, a unit in a row - does not start the driver; it is shown as a lost connection (review 5, Q3)" * doctest::test_suite("safety"))
{
    struct Bad { const char* key; json value; bool row; const char* says; };
    for(const Bad& b : { Bad{ "unit_id", 300, false, "unit_id 300 is not a whole number 0 .. 255" }, Bad{ "unit_id", -1, false, "unit_id -1 is not" },
                         Bad{ "unit_id", 1.5, false, "unit_id 1.5 is not" }, Bad{ "unit_id", "seven", false, "unit_id \"seven\" is not" },
                         Bad{ "port", 99999, false, "port 99999 is not a whole number 1 .. 65535" }, Bad{ "unit_id", 256, true, "map[0]: unit_id 256 is not a whole number 0 .. 255" } }) {
        CAPTURE(b.says);
        Runtime rt;
        FakeModbusServer srv;                                     // (unit 300 in 8 bits is 44, 256 is 0: this server would answer them)
        { auto g = srv.lock(); srv.holding[0] = 4711; }
        Tag* online = rt.tag("online", TagType::Bool, 1);         // (a project may say "init": true)
        rt.tag("h", TagType::Float);
        json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "h", "area": "holding", "addr": 0 } ])"));
        if(b.row) cfg["map"][0][b.key] = b.value; else cfg[b.key] = b.value;
        static std::mutex said_mu;
        static std::vector<std::string> said;
        { std::lock_guard<std::mutex> l(said_mu); said.clear(); }
        set_log_sink([](LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(said_mu); said.push_back(m); });
        struct NoSink { ~NoSink() { set_log_sink(nullptr); } } no_sink;
        CHECK(start_modbus(rt, cfg) == 0);                        // not started ...
        REQUIRE(rt.drivers.all().size() == 1);                    // ... but there, as a driver without its device
        Driver* d = rt.drivers.all()[0];
        CHECK(d->parked());
        CHECK(d->link_state() == 0);
        CHECK(online->get_number() == 0);
        sleep_ms(150);
        rt.pump();
        CHECK(tagv("h") == 0);                                    // nothing was read from the device the number would have wrapped to
        CHECK(srv.connections == 0);
        {
            std::lock_guard<std::mutex> l(said_mu);
            int n = 0;
            for(const std::string& m : said) if(m.find(b.says) != std::string::npos && m.find("the driver is NOT started") != std::string::npos) n++;
            CHECK(n == 1);
        }
        // what is written to its tag is not sent, and the runtime stops as ever
        tags().find("h")->set_number(5, nullptr);
        rt.pump();
        CHECK_FALSE(d->takes_writes());
        rt.drivers.stop_all();
        CHECK(rt.drivers.all().empty());
    }
    // a serial line has the stations 0 .. 247
    CHECK(driver_address_problem(json::parse(R"({ "unit_id": 248 })"), "modbus_rtu") == "unit_id 248 is not a whole number 0 .. 247");
    CHECK(driver_address_problem(json::parse(R"({ "unit_id": 247, "map": [ { "unit_id": 250 } ] })"), "modbus_ascii") == "map[0]: unit_id 250 is not a whole number 0 .. 247");
    CHECK(driver_address_problem(json::parse(R"({ "unit_id": 247, "map": [ { "unit_id": 0 }, "x" ] })"), "modbus_rtu").empty());
}

// ================================================================ one request per mapped item, as 0.9.1
// (Review 5 put neighbours into one request (PCP3, Z1, Z7); re-checks found real devices it lost for good - one that
// ignores long requests, one connection slot, a gateway that serves one request at a time, an RTU unit off at start.
// Taken out again: every mapped item is read by a request of its own, and a unit that stops answering is handled as
// 0.9.1 handled it.)

namespace {
// what the log says (the driver's thread writes it)
std::mutex g_block_log_mu;
std::vector<std::string> g_block_log;
struct BlockLog {
    BlockLog() { { std::lock_guard<std::mutex> l(g_block_log_mu); g_block_log.clear(); } set_log_sink([](LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(g_block_log_mu); g_block_log.push_back(m); }); }
    ~BlockLog() { set_log_sink(nullptr); }
    int count(const std::string& part) const
    {
        std::lock_guard<std::mutex> l(g_block_log_mu);
        return static_cast<int>(std::count_if(g_block_log.begin(), g_block_log.end(), [&](const std::string& m) { return m.find(part) != std::string::npos; }));
    }
};
using Asked = FakeModbusServer::Asked;
// the requests of one whole round, once the rounds repeat: what was asked between two requests for `first`
std::vector<Asked> one_round(FakeModbusServer& srv, const Asked& first)
{
    std::vector<Asked> round;
    wait_for([&] {
        const std::vector<Asked> all = srv.asked_since(0);
        std::vector<size_t> at;
        for(size_t i = 0; i < all.size(); i++) if(all[i] == first) at.push_back(i);
        if(at.size() < 3) return false;
        round.assign(all.begin() + static_cast<std::ptrdiff_t>(at[at.size() - 2]), all.begin() + static_cast<std::ptrdiff_t>(at.back()));
        return true;
    });
    return round;
}
bool has(const std::vector<Asked>& round, const Asked& a) { return std::find(round.begin(), round.end(), a) != round.end(); }
bool all_qty(const std::vector<Asked>& l, int lo, int hi) { return !l.empty() && std::all_of(l.begin(), l.end(), [&](const Asked& a) { return a.qty >= lo && a.qty <= hi; }); }
} // namespace

TEST_CASE("modbus: every mapped item is read with a request of its own, as in 0.9.1 - neighbours are never asked together, a gap is never read")
{
    Runtime rt;
    FakeModbusServer srv;
    {
        auto g = srv.lock();
        for(size_t i = 0; i < srv.holding.size(); i++) srv.holding[i] = static_cast<uint16_t>(100 + i);
        srv.holding[40] = 0x4148; srv.holding[41] = 0x0000;          // 12.5 as a float
        srv.holding[42] = 0xFFFF; srv.holding[43] = 0xFFFE;          // -2 as s32
        srv.coils[3] = true; srv.coils[9] = true; srv.coils[20] = true;
        srv.input[7] = 77; srv.input[8] = 88;
        srv.discrete[1] = true;
    }
    rt.tag("online", TagType::Bool);
    json map = json::array();
    for(int i = 0; i < 40; i++) { rt.tag("h" + std::to_string(i), TagType::Int); map.push_back({ { "tag", "h" + std::to_string(i) }, { "area", "holding" }, { "addr", i } }); }
    rt.tag("f", TagType::Float); map.push_back({ { "tag", "f" }, { "area", "holding" }, { "addr", 40 }, { "dtype", "float" } });
    rt.tag("l", TagType::Int);   map.push_back({ { "tag", "l" }, { "area", "holding" }, { "addr", 42 }, { "dtype", "s32" } });
    rt.tag("far", TagType::Int); map.push_back({ { "tag", "far" }, { "area", "holding" }, { "addr", 50 } });          // (44 .. 49: not in the map)
    rt.tag("twin", TagType::Int); map.push_back({ { "tag", "twin" }, { "area", "holding" }, { "addr", 5 } });         // (the same register as h5)
    for(int i = 0; i < 10; i++) { rt.tag("c" + std::to_string(i), TagType::Bool); map.push_back({ { "tag", "c" + std::to_string(i) }, { "area", "coil" }, { "addr", i } }); }
    rt.tag("c20", TagType::Bool); map.push_back({ { "tag", "c20" }, { "area", "coil" }, { "addr", 20 } });
    rt.tag("i7", TagType::Int); map.push_back({ { "tag", "i7" }, { "area", "input" }, { "addr", 7 } });
    rt.tag("i8", TagType::Int); map.push_back({ { "tag", "i8" }, { "area", "input" }, { "addr", 8 } });
    rt.tag("d1", TagType::Bool); map.push_back({ { "tag", "d1" }, { "area", "discrete" }, { "addr", 1 } });
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("far") == 150 && tagv("d1") == 1 && tagv("c20") == 1 && tagv("i8") == 88; }));

    // every value is where it belongs
    for(int i = 0; i < 40; i++) { CAPTURE(i); CHECK(tagv(("h" + std::to_string(i)).c_str()) == 100 + i); }
    CHECK(tagv("twin") == 105);
    CHECK(tagv("f") == doctest::Approx(12.5));
    CHECK(tagv("l") == -2);
    for(int i = 0; i < 10; i++) { CAPTURE(i); CHECK(tagv(("c" + std::to_string(i)).c_str()) == (i == 3 || i == 9 ? 1 : 0)); }
    CHECK(tagv("i7") == 77);

    // a round: 58 requests for 58 items, in the order of the map; one register or bit each, two for a 32-bit value
    const std::vector<Asked> round = one_round(srv, { 3, 0, 1 });
    REQUIRE(round.size() == map.size());
    for(size_t i = 0; i < round.size(); i++) {
        CAPTURE(i);
        const json& m = map[i];
        const std::string area = m["area"].get<std::string>();
        const uint8_t fc = area == "coil" ? 1 : area == "discrete" ? 2 : area == "holding" ? 3 : 4;
        const int qty = m.contains("dtype") ? 2 : 1;
        CHECK(round[i] == Asked{ fc, static_cast<uint16_t>(m["addr"].get<int>()), static_cast<uint16_t>(qty) });
    }
    {
        auto g = srv.lock();
        for(uint16_t a = 44; a < 50; a++) { CAPTURE(a); CHECK(srv.polled_holding.count(a) == 0); }     // never asked for
    }
    // a change of the PLC arrives
    { auto g = srv.lock(); srv.holding[17] = 4242; srv.coils[4] = true; }
    CHECK(wait_for([] { return tagv("h17") == 4242 && tagv("c4") == 1; }));
}

TEST_CASE("modbus: one address the unit refuses does not hide the others; the refusal is said once, and that it is read again (review 5 FR7)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    BlockLog log;
    { auto g = srv.lock(); for(size_t i = 0; i < 10; i++) srv.holding[i] = static_cast<uint16_t>(10 + i); srv.no_holding.insert(5); }
    rt.tag("online", TagType::Bool);
    json map = json::array();
    for(int i = 0; i < 10; i++) { rt.tag("t" + std::to_string(i), TagType::Int, -1); map.push_back({ { "tag", "t" + std::to_string(i) }, { "area", "holding" }, { "addr", i } }); }
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("t9") == 19; }));
    for(int i = 0; i < 10; i++) {
        CAPTURE(i);
        const Tag* t = tags().find("t" + std::to_string(i));
        if(i == 5) { CHECK(t->get_number() == -1); CHECK(t->device_refused()); }
        else { CHECK(t->get_number() == 10 + i); CHECK_FALSE(t->device_refused()); }
    }
    // every round: ten requests, one register each
    const std::vector<Asked> round = one_round(srv, { 3, 0, 1 });
    CHECK(round.size() == 10);
    CHECK(all_qty(round, 1, 1));
    // the others go on following the PLC
    { auto g = srv.lock(); srv.holding[4] = 444; srv.holding[6] = 666; }
    CHECK(wait_for([] { return tagv("t4") == 444 && tagv("t6") == 666; }));
    sleep_ms(200);                                               // (several rounds)
    CHECK(log.count("reading 't5' (unit 1, holding:5): the unit refuses: illegal data address (2)") == 1);
    CHECK(log.count("the unit refuses") == 1);                   // nothing about the others, nothing again
    CHECK(srv.connections == 1);
    // the unit has the register after all: it is read, and that is said once
    { auto g = srv.lock(); srv.no_holding.clear(); }
    CHECK(wait_for([] { return tagv("t5") == 15; }));
    CHECK_FALSE(tags().find("t5")->device_refused());
    CHECK(wait_for([&] { return log.count("'t5' (unit 1, holding:5) can be read again") == 1; }));
}

namespace {
// 20 registers in a row, holding 0 .. 19 = 300 + i; the unit takes `most` in one request and does `over` with more
struct TwentyInARow {
    Runtime rt;
    FakeModbusServer srv;
    BlockLog log;
    explicit TwentyInARow(int most, int over, int timeout_ms = 300, int read_max = 1)
    {
        srv.most = most;
        srv.over = over;
        { auto g = srv.lock(); for(size_t i = 0; i < 20; i++) srv.holding[i] = static_cast<uint16_t>(300 + i); }
        rt.tag("online", TagType::Bool);
        json map = json::array();
        for(int i = 0; i < 20; i++) { rt.tag("t" + std::to_string(i), TagType::Int, -1); map.push_back({ { "tag", "t" + std::to_string(i) }, { "area", "holding" }, { "addr", i } }); }
        json cfg = modbus_cfg(srv, map);
        cfg["timeout_ms"] = timeout_ms;
        if(read_max != 1) cfg["read_max"] = read_max;
        REQUIRE(start_modbus(rt, cfg) == 1);
    }
    bool all_read() { for(int i = 0; i < 20; i++) if(tagv(("t" + std::to_string(i)).c_str()) != 300 + i) return false; return true; }
    // what the requests of the next rounds asked for
    std::vector<Asked> later(uint32_t ms = 150) { const size_t from = srv.asked_count(); sleep_ms(ms); return srv.asked_since(from); }
};
}

TEST_CASE("modbus: a unit that takes one register a request - and refuses, ignores, closes the connection on or answers short a longer one - is read as ever (review 5, Z1, Y1 - Y4)" * doctest::test_suite("safety"))
{
    for(int over : { 0, 1, 2, 3 }) {                             // exception 3, no answer, the connection closed, a short answer
        CAPTURE(over);
        TwentyInARow u(1, over);
        // the first round already: every value, and online
        REQUIRE(wait_for([&] { return u.all_read() && tagv("online") == 1; }, 3000));
        const std::vector<Asked> later = u.later();
        CHECK(later.size() >= 20);
        CHECK(all_qty(later, 1, 1));                             // never more than one register: nothing for the unit to refuse
        CHECK(u.srv.connections == 1);
        { auto g = u.srv.lock(); u.srv.holding[13] = 1313; }
        CHECK(wait_for([] { return tagv("t13") == 1313; }));
        CHECK(tagv("online") == 1);
        CHECK(u.log.count("reconnecting") == 0);
        CHECK(u.log.count("the unit refuses") == 0);
    }
}

TEST_CASE("modbus: a unit that stops answering - the connection is dropped and made anew with the back-off, as in 0.9.1; the values come back")
{
    TwentyInARow u(0, 0, 150);
    REQUIRE(wait_for([&] { return u.all_read() && tagv("online") == 1; }, 3000));
    u.srv.mute = true;
    REQUIRE(wait_for([] { return tagv("online") == 0; }, 3000));
    CHECK(u.log.count("reconnecting") >= 1);
    REQUIRE(wait_for([&] { return u.srv.connections >= 2; }, 3000));        // (a new connection, not a wait on the old one)
    { auto g = u.srv.lock(); u.srv.holding[5] = 555; }
    u.srv.mute = false;
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("t5") == 555; }, 8000));
    CHECK(wait_for([&] { return all_qty(u.later(), 1, 1); }, 3000));
    for(int i = 0; i < 20; i++) if(i != 5) { CAPTURE(i); CHECK(tagv(("t" + std::to_string(i)).c_str()) == 300 + i); }
}

TEST_CASE("modbus: \"read_max\" - items whose addresses touch share a request of at most read_max registers; a gap is never read")
{
    Runtime rt;
    FakeModbusServer srv;
    {
        auto g = srv.lock();
        for(size_t i = 0; i < srv.holding.size(); i++) srv.holding[i] = static_cast<uint16_t>(100 + i);
        srv.holding[20] = 0x4148; srv.holding[21] = 0x0000;          // 12.5 as a float
        srv.coils[3] = true; srv.coils[9] = true; srv.coils[20] = true;
        srv.input[7] = 77; srv.input[8] = 88;
    }
    rt.tag("online", TagType::Bool);
    json map = json::array();
    for(int i = 19; i >= 0; i--) { rt.tag("h" + std::to_string(i), TagType::Int); map.push_back({ { "tag", "h" + std::to_string(i) }, { "area", "holding" }, { "addr", i } }); }
    rt.tag("f", TagType::Float); map.push_back({ { "tag", "f" }, { "area", "holding" }, { "addr", 20 }, { "dtype", "float" } });
    rt.tag("far", TagType::Int); map.push_back({ { "tag", "far" }, { "area", "holding" }, { "addr", 50 } });          // (22 .. 49: not in the map)
    rt.tag("twin", TagType::Int); map.push_back({ { "tag", "twin" }, { "area", "holding" }, { "addr", 5 } });         // (the same register as h5)
    for(int i = 0; i < 10; i++) { rt.tag("c" + std::to_string(i), TagType::Bool); map.push_back({ { "tag", "c" + std::to_string(i) }, { "area", "coil" }, { "addr", i } }); }
    rt.tag("c20", TagType::Bool); map.push_back({ { "tag", "c20" }, { "area", "coil" }, { "addr", 20 } });
    rt.tag("i7", TagType::Int); map.push_back({ { "tag", "i7" }, { "area", "input" }, { "addr", 7 } });
    rt.tag("i8", TagType::Int); map.push_back({ { "tag", "i8" }, { "area", "input" }, { "addr", 8 } });
    json cfg = modbus_cfg(srv, map);
    cfg["read_max"] = 10;
    REQUIRE(start_modbus(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("far") == 150 && tagv("c20") == 1 && tagv("i8") == 88 && tagv("h0") == 100; }));
    for(int i = 0; i < 20; i++) { CAPTURE(i); CHECK(tagv(("h" + std::to_string(i)).c_str()) == 100 + i); }
    CHECK(tagv("twin") == 105);
    CHECK(tagv("f") == doctest::Approx(12.5));
    for(int i = 0; i < 10; i++) { CAPTURE(i); CHECK(tagv(("c" + std::to_string(i)).c_str()) == (i == 3 || i == 9 ? 1 : 0)); }
    CHECK(tagv("i7") == 77);

    // a round: 7 requests in the order of the map (the first item of each)
    const std::vector<Asked> round = one_round(srv, { 3, 10, 10 });
    const std::vector<Asked> want = { { 3, 10, 10 }, { 3, 0, 10 }, { 3, 20, 2 }, { 3, 50, 1 }, { 1, 0, 10 }, { 1, 20, 1 }, { 4, 7, 2 } };
    CHECK(round == want);
    { auto g = srv.lock(); for(uint16_t a = 22; a < 50; a++) { CAPTURE(a); CHECK(srv.polled_holding.count(a) == 0); } }
    { auto g = srv.lock(); srv.holding[17] = 4242; srv.coils[4] = true; }
    CHECK(wait_for([] { return tagv("h17") == 4242 && tagv("c4") == 1; }));
    CHECK(srv.connections == 1);
}

TEST_CASE("modbus: \"read_max\" - a unit that refuses, ignores, closes the connection on or answers short a longer request is read item by item, said in the log" * doctest::test_suite("safety"))
{
    for(int over : { 0, 1, 2, 3 }) {                             // exception 3, no answer, the connection closed, a short answer
        CAPTURE(over);
        TwentyInARow u(4, over, 300, 10);
        REQUIRE(wait_for([&] { return u.all_read() && tagv("online") == 1; }, 5000));
        CHECK(wait_for([&] { return all_qty(u.later(), 1, 4); }, 3000));      // (nothing longer than the unit takes)
        CHECK(all_qty(u.later(), 1, 1));
        { auto g = u.srv.lock(); u.srv.holding[13] = 1313; }
        CHECK(wait_for([] { return tagv("t13") == 1313; }));
        CHECK(tagv("online") == 1);
        CHECK(u.log.count("a read of 10 registers from holding:") >= 1);
        CHECK(u.log.count("the unit refuses") == 0);
        if(over == 2) CHECK(u.srv.connections <= 3);             // (closed on: once, merged again once it answered, then for good)
        else { CHECK(u.srv.connections == 1); CHECK(u.log.count("reconnecting") == 0); }
    }
}

TEST_CASE("modbus: \"read_max\" - a unit that goes away and comes back is read with merged requests again, each time")
{
    TwentyInARow u(0, 0, 150, 10);
    REQUIRE(wait_for([&] { return u.all_read() && tagv("online") == 1; }, 3000));
    CHECK(all_qty(u.later(), 10, 10));
    for(int time = 0; time < 2; time++) {
        CAPTURE(time);
        u.srv.mute = true;
        REQUIRE(wait_for([] { return tagv("online") == 0; }, 3000));
        { auto g = u.srv.lock(); u.srv.holding[5] = static_cast<uint16_t>(500 + time); }
        u.srv.mute = false;
        REQUIRE(wait_for([&] { return tagv("online") == 1 && tagv("t5") == 500 + time; }, 8000));
        CHECK(wait_for([&] { return all_qty(u.later(), 10, 10); }, 3000));
    }
}

TEST_CASE("modbus: a round of reading that takes longer than poll_ms is said once, with the numbers (review 5 PCP3)")
{
    Runtime rt;
    FakeModbusServer srv;
    BlockLog log;
    srv.delay_ms = 15;
    rt.tag("online", TagType::Bool);
    json map = json::array();
    for(int i = 0; i < 6; i++) { rt.tag("t" + std::to_string(i), TagType::Int); map.push_back({ { "tag", "t" + std::to_string(i) }, { "area", "holding" }, { "addr", i } }); }   // 6 requests
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map, 20)) == 1);
    // (#483: said by FlowDriver for every driver - "6 request(s), about N ms each")
    REQUIRE(wait_for([&] { return log.count("longer than \"poll_ms\" (20 ms): 6 request(s), about ") == 1; }, 5000));
    sleep_ms(400);                                               // (more late rounds)
    CHECK(log.count("longer than \"poll_ms\"") == 1);
    // in time again: said, and a later overrun would be said anew
    srv.delay_ms = 0;
    CHECK(wait_for([&] { return log.count("within \"poll_ms\" (20 ms) again") == 1; }, 8000));
}

TEST_CASE("modbus: an address written as a text that is a number, or a unit written true, runs as it did in 0.9.1 (review 5, Z9)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    { auto g = srv.lock(); srv.holding[0] = 4711; srv.holding[1] = 42; }
    rt.tag("online", TagType::Bool);
    rt.tag("h", TagType::Float);
    rt.tag("u", TagType::Float);
    json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "h", "area": "holding", "addr": 0 }, { "tag": "u", "area": "holding", "addr": 1, "unit_id": true } ])"));
    cfg["port"] = std::to_string(srv.port());                     // "port": "502"
    cfg["unit_id"] = " 1 ";                                       // "unit_id": "1"
    CHECK(driver_address_problem(cfg, "modbus_tcp").empty());
    REQUIRE(start_modbus(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("h") == 4711 && tagv("u") == 42; }));
    CHECK(srv.bad_unit == 0);                                     // (true is unit 1, as 0.9.1 read it)
    // what 0.9.1 read otherwise: false is 0, null / a list the default; a text that is no number names no device
    double n = -1;
    CHECK(driver_address_form(json(false), n) == AddressForm::Bool);
    CHECK(n == 0);
    CHECK(driver_address_form(json(nullptr), n) == AddressForm::Default);
    CHECK(driver_address_form(json::array(), n) == AddressForm::Default);
    CHECK(driver_address_form(json("12abc"), n) == AddressForm::NoNumber);
    CHECK(driver_address_form(json(""), n) == AddressForm::NoNumber);
    CHECK(driver_address_form(json("502"), n) == AddressForm::Text);
    CHECK(n == 502);
    CHECK(driver_address_problem(json::parse(R"({ "port": null })"), "modbus_tcp").empty());
    CHECK(driver_address_problem(json::parse(R"({ "port": false })"), "modbus_tcp") == "port false is not a whole number 1 .. 65535");
    CHECK(driver_address_problem(json::parse(R"({ "port": "502x" })"), "modbus_tcp") == "port \"502x\" is not a whole number 1 .. 65535");
}

TEST_CASE("a driver that is not started says why on the badge and on its System > Driver page - not as a cable fault (review 5, Z10)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    rt.tag("online", TagType::Bool);
    rt.tag("h", TagType::Float);
    json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "h", "area": "holding", "addr": 0 } ])"));
    cfg["unit_id"] = 300;
    cfg["name"] = "press";
    json arr = json::array({ cfg });                              // (the registry the badge looks at)
    drivers().register_builtins();
    CHECK(drivers().load(&arr) == 0);
    REQUIRE(drivers().all().size() == 1);
    Driver* d = drivers().all()[0];
    REQUIRE(d->parked());
    CHECK(d->parked_why().key == "unit_id");
    CHECK(d->parked_why().value == "300");
    CHECK(d->parked_why().range == "0 .. 255");
    CHECK(driver_parked_text(d->parked_why()) == "Not started: unit_id 300 is out of range (0 .. 255)");
    tags().find("h")->set_device_driver("press");
    comm_watch_configure(nullptr);
    comm_watch_poll(1000);
    comm_watch_poll(9000);                                        // (after the grace time)
    const std::string badge = comm_watch_text();
    MESSAGE(badge);
    CHECK(badge.find("press: Not started: unit_id 300 is out of range (0 .. 255)") != std::string::npos);
    CHECK(badge.find("No connection") == std::string::npos);
    drivers().stop_all();
    comm_watch_poll(10000);
}

// Modbus TCP through a gateway to several units: a unit behind it that does not answer - the gateway says so with
// exception 0x0B - is a silent unit as on a serial line: its tags have no value, the badge names it; the connection and
// the other units go on (review of #473, Q2-2). A write to it is sent and told "Not sent (no answer)" - it was refused
// before it went out up to 0.11.0 (decided in #483: the unit is marked by its reads only).
TEST_CASE("modbus_tcp: a unit behind a gateway that does not answer (exception 0x0B) - its tags have no value, a write to it is told \"no answer\", the badge names it" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    { auto g = srv.lock(); srv.holding[0] = 7; }
    rt.tag("online", TagType::Bool);
    Tag* a = rt.tag("a", TagType::Int);
    Tag* b = rt.tag("b", TagType::Int);
    a->set_device_driver("gw");
    b->set_device_driver("gw");
    json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "a", "area": "holding", "addr": 0 }, { "tag": "b", "area": "holding", "addr": 1, "unit_id": 2 } ])"));
    cfg["name"] = "gw";
    json arr = json::array({ cfg });
    drivers().register_builtins();
    REQUIRE(drivers().load(&arr) == 1);
    comm_watch_configure(nullptr);
    REQUIRE(wait_for([] { return tagv("a") == 7; }));
    REQUIRE(rt.wait_writable());
    CHECK_FALSE(b->device_refused());

    srv.gateway_silent_unit = 2;
    REQUIRE(wait_for([&] { return b->device_refused(); }));
    CHECK_FALSE(a->device_refused());
    comm_watch_poll(millis());
    CHECK(comm_watch_text().find("gw unit 2: no answer") != std::string::npos);
    CHECK(tag_no_value(*b));
    const int conns = srv.connections;
    write_notices_clear();
    CHECK(write_tag(*b, WriteInput::exact(Value::number(5)), { WriteFrom::Action }).ok());     // (sent: #483)
    auto no_answer = [] {
        for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == "b" && n.why == WriteProblem::NoAnswer) return true;
        return false;
    };
    CHECK(wait_for(no_answer));                                  // "Not sent: b (no answer)"
    { auto g = srv.lock(); CHECK(srv.holding[1] == 0); }
    CHECK(b->get_number() == 0);                                 // (not shown: never read - #489)
    CHECK(b->device_refused());
    CHECK(write_tag(*a, WriteInput::exact(Value::number(8)), { WriteFrom::Action }).ok());
    REQUIRE(wait_for([&] { auto g = srv.lock(); return srv.holding[0] == 8; }));
    CHECK(srv.connections == conns);                             // (the connection stays: it is the unit that is away)

    srv.gateway_silent_unit = -1;
    REQUIRE(wait_for([&] { return !b->device_refused(); }));
    comm_watch_poll(millis());
    CHECK(comm_watch_text().find("unit 2") == std::string::npos);
    CHECK(write_tag(*b, WriteInput::exact(Value::number(5)), { WriteFrom::Action }).ok());
    CHECK(wait_for([&] { auto g = srv.lock(); return srv.holding[1] == 5; }));
    drivers().stop_all();
    write_notices_clear();
}

TEST_CASE("modbus: two drivers of one type, the second named as the designer names it (\"modbus_tcp2\") - each one's tags are written to its own device (review 6, Q2-1; #483)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv1, srv2;                                  // (two devices: the fake takes one connection at a time)
    struct Stop { ~Stop() { drivers().stop_all(); mark_device_drivers(nullptr); } } stop;
    rt.tag("online", TagType::Bool);
    Tag* a = rt.tag("a", TagType::Int);
    Tag* b = rt.tag("b", TagType::Int);
    json c1 = modbus_cfg(srv1, json::parse(R"([ { "tag": "a", "area": "holding", "addr": 1 } ])"));
    json c2 = modbus_cfg(srv2, json::parse(R"([ { "tag": "b", "area": "holding", "addr": 2 } ])"));
    c2.erase("status_tag");
    c2["name"] = "modbus_tcp2";                                  // (a driver's name is its ID: nothing is numbered - #483)
    json arr = json::array({ c1, c2 });
    drivers().register_builtins();
    mark_device_drivers(&arr);                                    // (the tags' devices, as Project::load gives them)
    CHECK(a->write_driver() == "modbus_tcp");
    CHECK(b->write_driver() == "modbus_tcp2");
    REQUIRE(drivers().load(&arr) == 2);
    REQUIRE(drivers().all().size() == 2);
    CHECK(drivers().all()[0]->name() == "modbus_tcp");
    CHECK(drivers().all()[1]->name() == "modbus_tcp2");
    REQUIRE(rt.wait_writable());
    // b went to the first driver, which does not have it: "'modbus_tcp' does not write it (not writable)" - not sent
    const WriteResult wa = write_tag(*a, WriteInput::exact(Value::number(11, TagType::Int)), { WriteFrom::Action });
    const WriteResult wb = write_tag(*b, WriteInput::exact(Value::number(22, TagType::Int)), { WriteFrom::Action });
    MESSAGE(wb.why);
    CHECK(wa.ok());
    CHECK(wb.ok());
    CHECK(wait_for([&] { auto g = srv1.lock(); return srv1.holding[1] == 11; }));
    CHECK(wait_for([&] { auto g = srv2.lock(); return srv2.holding[2] == 22; }));
}

// Review of #486, Q5B-1 / Q5B-2: two drivers WITHOUT a name (a project of 0.11.0 on an updated device). The second ran as
// "modbus_tcp" too: its tag b took the first one as its device - read good from PLC A, or written into PLC A after a
// Save. Now the second is not started (parked as "modbus_tcp#2"): b is greyed and its write refused; nothing reaches PLC A
// at b's address, and the first driver runs as before.
TEST_CASE("modbus: two drivers of one name (0.11.0's project) - the second is not started: its tag greyed, its write refused, nothing written into the first one's PLC (Q5B-1)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv1, srv2;
    struct Stop { ~Stop() { drivers().stop_all(); mark_device_drivers(nullptr); } } stop;
    rt.tag("online", TagType::Bool);
    Tag* a = rt.tag("a", TagType::Int);
    Tag* b = rt.tag("b", TagType::Int);
    { auto g = srv1.lock(); srv1.holding[2] = 250; }               // (PLC A at b's address: b must not show it)
    json c1 = modbus_cfg(srv1, json::parse(R"([ { "tag": "a", "area": "holding", "addr": 1 } ])"));
    json c2 = modbus_cfg(srv2, json::parse(R"([ { "tag": "b", "area": "holding", "addr": 2 } ])"));
    c2.erase("status_tag");
    json arr = json::array({ c1, c2 });
    drivers().register_builtins();
    mark_device_drivers(&arr);
    CHECK(b->write_driver() == "modbus_tcp#2");
    REQUIRE(drivers().load(&arr) == 1);
    REQUIRE(drivers().all().size() == 2);
    CHECK(drivers().all()[1]->name() == "modbus_tcp#2");
    CHECK(drivers().all()[1]->parked());
    REQUIRE(wait_for([] { return drivers().all()[0]->takes_writes(); }));     // (the first: the second never takes writes)
    CHECK(tag_device_offline(*b));
    CHECK(b->get_number() != 250);
    const WriteResult wa = write_tag(*a, WriteInput::exact(Value::number(11, TagType::Int)), { WriteFrom::Action });
    const WriteResult wb = write_tag(*b, WriteInput::exact(Value::number(7, TagType::Int)), { WriteFrom::Action });
    MESSAGE(wb.why);
    CHECK(wa.ok());
    CHECK_FALSE(wb.ok());
    CHECK(wait_for([&] { auto g = srv1.lock(); return srv1.holding[1] == 11; }));
    { auto g = srv1.lock(); CHECK(srv1.holding[2] == 250); }       // (PLC A untouched at b's address)
    { auto g = srv2.lock(); CHECK(srv2.holding[2] == 0); }
    CHECK(srv2.connections == 0);                                  // (the second is not started at all)
}

// An MQTT message or an OPC UA write to a PLC tag that comes while the drivers are (re)started - the network driver
// runs before the PLC driver does, or the tags were not given their drivers yet - was taken with no driver: the tag
// showed a value never sent to its PLC. The tags know their drivers before any driver runs, and a PLC driver that is
// not running refuses (write_tag).
TEST_CASE("modbus: a write from the network while the drivers start, stop and start again is refused while the PLC is away" * doctest::test_suite("safety"))
{
    static bool builtins_registered = (drivers().register_builtins(), true);
    (void)builtins_registered;
    Runtime rt;
    const hmltest::TempDir tmp("hml_net_write_restart");
    const fs::path dir = tmp.path();
    const std::string pj = (dir / "project.json").generic_string();
    Project p;
    // (port 46590: nobody listens - the PLC is away)
    std::ofstream(pj, std::ios::binary) << R"({ "tags": [ { "name": "sp", "type": "int" } ],
      "drivers": [ { "type": "modbus_tcp", "name": "plc", "host": "127.0.0.1", "port": 46590, "timeout_ms": 200, "map": [ { "tag": "sp", "addr": 1 } ] } ] })";
    REQUIRE(p.load(pj));
    Tag* sp = tags().find("sp");
    REQUIRE(sp);
    std::atomic<bool> stop{ false };
    std::atomic<int> writes{ 0 }, taken{ 0 };
    // The peer writes from the moment the tag knows its PLC: the first start_drivers marks it (mark_device_drivers), before
    // any driver runs. Before that "sp" is a tag of the HMI, and writing it is right - but in the runtime nothing writes
    // from the network then: the MQTT driver and the OPC UA server are drivers, started after the mark. (The peer that
    // began at once wrote it there on Linux CI: the failure of PR #477's first run.)
    REQUIRE(sp->write_driver().empty());
    // The peer queues (network_writes.hpp, as the MQTT driver does); the UI thread - this one - writes what it queued in
    // its loop (rt.pump), between the starts and stops.
    std::thread peer([&] {
        while(!stop && sp->write_driver().empty()) std::this_thread::yield();
        for(int i = 1; !stop; i++) {
            while(!stop && network_writes().waiting() > NetworkWrites::kLimit / 2) std::this_thread::yield();   // (not a flood)
            if(!network_writes().post(nullptr, *sp, Value::number(i % 100 + 1, TagType::Int), { WriteFrom::Mqtt, &stop },
                                      [&](const WriteResult& r) { if(r.ok()) taken++; writes++; }))
                std::this_thread::yield();                      // (full, or the drivers are stopping: not queued)
        }
    });
    sleep_ms(20);                                                // (the peer waits for the mark meanwhile: nothing is taken)
    for(int round = 0; round < 5; round++) {
        p.start_drivers();                                       // (the start, a reload, Driver Apply: load_drivers_and_transfers)
        for(int i = 0; i < 3; i++) { rt.pump(); std::this_thread::yield(); }
        drivers().stop_all();
        rt.pump();
    }
    p.start_drivers();
    const int before = writes;
    while(writes < before + 200) { rt.pump(); std::this_thread::yield(); }
    stop = true;
    peer.join();
    rt.pump();
    CHECK(taken == 0);
    CHECK(sp->get_number() == 0);                                // (never shown as if the PLC had it)
    drivers().stop_all();
    p.unload();
}

// #483: what each answer of Modbus TCP is to the common connection flow (FlowDriver), through the real codec against the
// fake server - an exception refuses the item (greyed, said once, the connection stays); 0x0B refuses the unit (its rows
// greyed, the badge names it, the connection stays); another transaction id, an answer to another function, a read
// answered short, a closed socket are a broken connection, and no answer within timeout_ms is NoAnswer: one line
// "communication error (...)", a new connection that reads again.
TEST_CASE("modbus_tcp: the flow's classification - an exception and 0x0B are refusals, another transaction / function, a short read, a closed socket and silence end the connection (#483)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    BlockLog log;
    { auto g = srv.lock(); srv.holding[0] = 7; srv.holding[1] = 8; srv.input[0] = 9; }
    rt.tag("online", TagType::Bool);
    Tag* a = rt.tag("a", TagType::Int);
    Tag* b = rt.tag("b", TagType::Int);
    Tag* in = rt.tag("in", TagType::Int);
    json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "a", "area": "holding", "addr": 0 }, { "tag": "b", "area": "holding", "addr": 1, "unit_id": 2 },
                                                { "tag": "in", "area": "input", "addr": 0 } ])"));
    cfg["timeout_ms"] = 200;
    cfg["reconnect_ms"] = 100;
    REQUIRE(start_modbus(rt, cfg) == 1);
    Driver* d = rt.drivers.all().at(0);
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("a") == 7 && tagv("b") == 8 && tagv("in") == 9; }));
    CHECK(srv.connections == 1);

    // an exception: the item is refused (greyed, said once), the others and the connection go on
    srv.exception_fc = 0x04;
    REQUIRE(wait_for([&] { return in->device_refused(); }));
    sleep_ms(150);
    CHECK(log.count("reading 'in' (unit 1, input:0): the unit refuses: illegal data address (2)") == 1);
    CHECK_FALSE(a->device_refused());
    CHECK(d->not_answering().empty());
    srv.exception_fc = 0;
    REQUIRE(wait_for([&] { return !in->device_refused(); }));
    CHECK(srv.connections == 1);
    CHECK(log.count("communication error") == 0);

    // 0x0B: the unit behind the gateway is refused - its rows greyed, the badge names it; the connection stays, the status too
    srv.gateway_silent_unit = 2;
    REQUIRE(wait_for([&] { return b->device_refused(); }));
    CHECK(d->not_answering() == std::vector<std::string>{ "unit 2" });
    CHECK(log.count("unit 2 does not answer") == 1);
    sleep_ms(150);
    CHECK(tagv("online") == 1);
    CHECK_FALSE(a->device_refused());
    srv.gateway_silent_unit = -1;
    // (the driver gives the tag its value, then says it - the line comes a moment after the tag: wait for it, #585)
    REQUIRE(wait_for([&] { return !b->device_refused() && log.count("unit 2 answers again") >= 1; }));
    CHECK(d->not_answering().empty());
    CHECK(log.count("unit 2 answers again") == 1);
    CHECK(srv.connections == 1);
    CHECK(log.count("communication error") == 0);

    // what ends the connection: one line naming it, a new connection that reads again
    struct Case { const char* what; std::function<void()> make; };
    const Case cases[] = {
        { "communication error (reading: an answer to another request)", [&] { srv.bad_tid = true; } },
        { "communication error (reading: an answer to function ", [&] { srv.wrong_fc = true; } },
        { "communication error (reading: a read answered short)", [&] { srv.short_read = true; } },
        { "communication error (reading: no unit answers)", [&] { srv.mute = true; } },      // (units 1 and 2: no unit answers - #523)
        { "communication error (reading: ", [&] { srv.kick = true; } },      // (the socket's words: "connection closed" ...)
    };
    int conns = srv.connections, said = 0;
    for(const Case& c : cases) {
        CAPTURE(c.what);
        { auto g = srv.lock(); srv.holding[0] = static_cast<uint16_t>(100 + conns); }
        c.make();
        REQUIRE(wait_for([&] { return log.count(c.what) > 0 && log.count("communication error") > said; }, 3000));
        srv.mute = false;
        REQUIRE(wait_for([&] { return srv.connections > conns; }, 3000));
        REQUIRE(wait_for([&] { return tagv("online") == 1 && tagv("a") == 100 + conns; }, 3000));
        CHECK(log.count("communication error") == said + 1);
        said = log.count("communication error");
        conns = srv.connections;
    }
    CHECK_FALSE(b->device_refused());
}

// #523: a unit behind a gateway that does not answer is that unit's problem on Modbus TCP too - one connection, the
// others read on; a late answer (its transaction id was given up) is dropped and the next request's answer taken.
namespace {
struct Gateway3 {
    Runtime rt;
    FakeModbusServer srv;
    BlockLog log;
    Driver* d = nullptr;
    Tag *a = nullptr, *b = nullptr, *c = nullptr;
    explicit Gateway3(const char* map = R"([ { "tag": "a", "area": "holding", "addr": 0 }, { "tag": "b", "area": "holding", "addr": 1, "unit_id": 2 },
                                              { "tag": "c", "area": "holding", "addr": 2, "unit_id": 3 } ])")
    {
        { auto g = srv.lock(); srv.holding[0] = 111; srv.input[0] = 111; srv.holding[1] = 222; srv.holding[2] = 333; }
        rt.tag("online", TagType::Bool);
        a = rt.tag("a", TagType::Int);
        b = rt.tag("b", TagType::Int);
        c = rt.tag("c", TagType::Int);
        json cfg = modbus_cfg(srv, json::parse(map));
        cfg["timeout_ms"] = 200;
        cfg["reconnect_ms"] = 100;
        REQUIRE(start_modbus(rt, cfg) == 1);
        d = rt.drivers.all().at(0);
        REQUIRE(wait_for([&] { return tagv("online") == 1 && tagv("a") == 111 && tagv("b") == 222 && tagv("c") == 333; }));
    }
    // the values the device holds now are shown for units 1 and 3 (another station changes them)
    void others_read_on(int n)
    {
        { auto g = srv.lock(); srv.holding[0] = static_cast<uint16_t>(1000 + n); srv.holding[2] = static_cast<uint16_t>(3000 + n); }
        REQUIRE(wait_for([&] { return tagv("a") == 1000 + n && tagv("c") == 3000 + n; }, 3000));
    }
};
} // namespace

TEST_CASE("modbus_tcp: a gateway's unit that does not answer is greyed and named, units 1 and 3 read on - one connection, no re-init (#523)" * doctest::test_suite("safety"))
{
    Gateway3 g;
    g.srv.silent_unit = 2;
    REQUIRE(wait_for([&] { return g.b->device_refused(); }));
    CHECK(g.d->not_answering() == std::vector<std::string>{ "unit 2" });
    for(int n = 1; n <= 3; n++) g.others_read_on(n);
    CHECK_FALSE(g.a->device_refused());
    CHECK_FALSE(g.c->device_refused());
    CHECK(tagv("online") == 1);
    CHECK(g.srv.connections == 1);
    CHECK(g.log.count("unit 2 does not answer") == 1);
    CHECK(g.log.count("communication error") == 0);
    // a write to the silent unit: "no answer", the connection stays (reads decide)
    write_notices_clear();
    CHECK(write_tag(*g.b, WriteInput::exact(Value::number(5)), { WriteFrom::Action }).ok());
    CHECK(wait_for([] {
        for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == "b" && n.why == WriteProblem::NoAnswer) return true;
        return false;
    }));
    g.others_read_on(4);
    CHECK(g.srv.connections == 1);
    // it answers again: its value comes back, the badge clears
    g.srv.silent_unit = -1;
    // (the driver gives the tag its value, then says it - the line comes a moment after the tag: wait for it, #585)
    REQUIRE(wait_for([&] { return !g.b->device_refused() && tagv("b") == 222 && g.log.count("unit 2 answers again") >= 1; }));
    CHECK(g.d->not_answering().empty());
    CHECK(g.log.count("unit 2 answers again") == 1);
    CHECK(g.srv.connections == 1);
    write_notices_clear();
}

TEST_CASE("modbus_tcp: a gateway's unit that answers late - the late answer (its old transaction id) is dropped, the next request's answer taken (#523)" * doctest::test_suite("safety"))
{
    Gateway3 g;
    g.srv.late_ms = 300;                              // (timeout_ms 200: the answer comes 100 ms after it was given up)
    g.srv.late_unit = 2;
    REQUIRE(wait_for([&] { return g.b->device_refused() && g.srv.late_answers >= 3; }, 5000));
    for(int n = 1; n <= 3; n++) g.others_read_on(n);
    CHECK(g.srv.late_answers >= 3);
    CHECK(g.srv.connections == 1);                    // (a late answer is not "an answer to another request")
    CHECK(g.log.count("communication error") == 0);
    CHECK_FALSE(g.c->device_refused());
    CHECK(g.d->not_answering() == std::vector<std::string>{ "unit 2" });
    g.srv.late_unit = -1;
    REQUIRE(wait_for([&] { return !g.b->device_refused() && tagv("b") == 222; }));
    CHECK(g.srv.connections == 1);
}

TEST_CASE("modbus_tcp: a gateway - an answer with an id nobody asked with still makes the connection anew; an error answer counts as answered (#523)" * doctest::test_suite("safety"))
{
    Gateway3 g(R"([ { "tag": "a", "area": "input", "addr": 0 }, { "tag": "b", "area": "holding", "addr": 1, "unit_id": 2 },
                    { "tag": "c", "area": "holding", "addr": 2, "unit_id": 2 } ])");
    // unit 1 refuses (exception 2), unit 2 is silent: unit 1 answers - the connection stays
    g.srv.exception_fc = 0x04;
    g.srv.silent_unit = 2;
    REQUIRE(wait_for([&] { return g.a->device_refused() && g.b->device_refused(); }));
    sleep_ms(800);                                    // (several rounds)
    CHECK(g.srv.connections == 1);
    CHECK(g.log.count("communication error") == 0);
    g.srv.exception_fc = 0;
    g.srv.silent_unit = -1;
    REQUIRE(wait_for([&] { return !g.a->device_refused() && !g.b->device_refused(); }));
    // an id that was never given up: Broken - a new connection
    g.srv.bad_tid = true;
    REQUIRE(wait_for([&] { return g.log.count("communication error (reading: an answer to another request)") == 1; }));
    REQUIRE(wait_for([&] { return g.srv.connections == 2 && tagv("online") == 1; }));
}

TEST_CASE("modbus_tcp: a gateway's silent unit rests - asked after reconnect_ms, twice as long after each timeout up to 5 s; the other units every round; a write to it goes at once (#523)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    BlockLog log;
    { auto g = srv.lock(); for(int i = 0; i < 4; i++) srv.holding[i] = static_cast<uint16_t>(100 * (i + 1)); }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "a", "b", "c", "e" }) rt.tag(n, TagType::Int);
    json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "a", "area": "holding", "addr": 0 }, { "tag": "b", "area": "holding", "addr": 1, "unit_id": 2 },
                                                { "tag": "c", "area": "holding", "addr": 2, "unit_id": 3 }, { "tag": "e", "area": "holding", "addr": 3, "unit_id": 4 } ])"));
    cfg["timeout_ms"] = 100;
    cfg["reconnect_ms"] = 100;
    REQUIRE(start_modbus(rt, cfg) == 1);
    Driver* d = rt.drivers.all().at(0);
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("c") == 300; }));
    srv.silent_unit = 3;
    REQUIRE(wait_for([&] { return tags().find("c")->device_refused(); }));
    const auto reads_of = [&](uint16_t addr) { auto g = srv.lock(); return std::count_if(srv.asked.begin(), srv.asked.end(), [addr](const FakeModbusServer::Asked& q) { return q.fc == 3 && q.addr == addr; }); };
    const auto a0 = reads_of(0), e0 = reads_of(3);
    const int s0 = srv.silent_asked;
    // 3 s: rests of 100, 200, 400, 800, 1600 ms after the timeouts (100 ms each) - unit 3 is asked 4 or 5 times, not in
    // every round (0.13.0 / step a: about 3000 / (100 + 20) = 25 times); units 1 and 4 in every round (poll_ms 20)
    sleep_ms(3000);
    const int asked3 = srv.silent_asked - s0;
    CHECK(asked3 >= 3);
    CHECK(asked3 <= 6);
    CHECK(reads_of(0) - a0 >= 40);
    CHECK(reads_of(3) - e0 >= 40);
    CHECK(srv.connections == 1);
    CHECK(tagv("online") == 1);
    CHECK(d->not_answering() == std::vector<std::string>{ "unit 3" });
    // a write to it goes at once (it is not held for its rest): "no answer", the connection stays
    write_notices_clear();
    const uint32_t t0 = millis();
    CHECK(write_tag(*tags().find("c"), WriteInput::exact(Value::number(5)), { WriteFrom::Action }).ok());
    REQUIRE(wait_for([] {
        for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == "c" && n.why == WriteProblem::NoAnswer) return true;
        return false;
    }));
    CHECK(millis() - t0 < 600);                       // (its timeout of 100 ms, not the rest of up to 1.6 s)
    CHECK(srv.connections == 1);
    write_notices_clear();
    // it answers again: read in every round
    srv.silent_unit = -1;
    REQUIRE(wait_for([] { return !tags().find("c")->device_refused() && tagv("c") == 300; }, 8000));
    CHECK(d->not_answering().empty());
    const auto c1 = reads_of(2), a1 = reads_of(0);
    sleep_ms(500);
    CHECK(reads_of(2) - c1 + 1 >= reads_of(0) - a1);
    CHECK(srv.connections == 1);
}

TEST_CASE("modbus_tcp: one unit (direct) - its timeout makes the connection anew, as before (#523)")
{
    Runtime rt;
    FakeModbusServer srv;
    BlockLog log;
    { auto g = srv.lock(); srv.holding[0] = 7; }
    rt.tag("online", TagType::Bool);
    rt.tag("a", TagType::Int);
    rt.tag("b", TagType::Int);
    json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "a", "area": "holding", "addr": 0 }, { "tag": "b", "area": "holding", "addr": 1 } ])"));
    cfg["timeout_ms"] = 200;
    cfg["reconnect_ms"] = 100;
    REQUIRE(start_modbus(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("a") == 7; }));
    srv.silent_unit = 1;
    REQUIRE(wait_for([&] { return log.count("communication error (reading: timeout), reconnecting") == 1; }));
    REQUIRE(wait_for([&] { return srv.connections >= 2; }));
    srv.silent_unit = -1;
    REQUIRE(wait_for([] { return tagv("online") == 1; }, 5000));
}

// inc / dec / toggle are read-modify-write (#531): each press reads the register when its turn comes in the queue.
TEST_CASE("modbus: inc / dec / toggle read the PLC first - three quick presses count three, a coil toggled twice is back; a refused read writes nothing; a timeout drops what waits (#531)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    rt.tag("online", TagType::Bool);
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 1000);
    Tag* s = rt.tag("s", TagType::Float, 0);
    Tag* c = rt.tag("c", TagType::Bool, 0);
    Tag* gone = rt.tag("gone", TagType::Int, 0, 0, 1000);
    { auto g = srv.lock(); srv.holding[0] = 10; srv.holding[2] = 250; srv.no_holding.insert(5); }
    json map = json::parse(R"([ { "tag": "n", "area": "holding", "addr": 0 }, { "tag": "s", "area": "holding", "addr": 2, "scale": 0.1 },
                                { "tag": "c", "area": "coil", "addr": 3 }, { "tag": "gone", "area": "holding", "addr": 5 } ])");
    json arr = json::array({ modbus_cfg(srv, map, 3000) });       // (slow rounds: only the presses read between them)
    drivers().register_builtins();
    REQUIRE(drivers().load(&arr) == 1);
    for(Tag* t : { n, s, c, gone }) t->set_device_driver("modbus_tcp");
    REQUIRE(rt.wait_writable());
    auto press = [&](Tag* t, const WriteInput& in) { CHECK(write_tag(*t, in, { WriteFrom::Action }).ok()); rt.pump(); };
    for(int i = 0; i < 3; i++) press(n, WriteInput::add(1));
    press(s, WriteInput::add(-0.5));
    press(c, WriteInput::toggle());
    press(c, WriteInput::toggle());
    REQUIRE(wait_for([&] { auto g = srv.lock(); return srv.holding[0] == 13 && srv.holding[2] == 245 && srv.written.size() == 6; }));
    {
        auto g = srv.lock();
        CHECK_FALSE(srv.coils[3]);
        CHECK(srv.written[3].fc == 0x06);                     // (n three times, s, then the coil twice)
        CHECK(srv.written[5].fc == 0x05);
        CHECK(srv.written[4].fc == 0x05);
    }
    CHECK(wait_for([&] { return n->get_number() == 12; }));          // (the value the last inc read: a read)
    // a refused read: nothing written, the sign
    write_notices_clear();
    press(gone, WriteInput::add(1));
    REQUIRE(wait_for([&] { return !write_notices(millis(), 60000).empty(); }));
    CHECK(write_notices(millis(), 60000)[0].why == WriteProblem::Refused);
    { auto g = srv.lock(); CHECK(srv.written.size() == 6); }
    // no answer: the connection is made anew, what waited is dropped and never sent
    const int conns = srv.connections.load();
    srv.mute = true;
    press(n, WriteInput::add(1));
    press(n, WriteInput::add(1));
    REQUIRE(wait_for([&] { return srv.connections.load() > conns; }, 5000));
    srv.mute = false;
    REQUIRE(rt.wait_writable());
    sleep_ms(200);
    rt.pump();
    { auto g = srv.lock(); CHECK(srv.holding[0] == 13); CHECK(srv.written.size() == 6); }
}

TEST_CASE("modbus_tcp: \"send_wait_ms\" - the wait from an answer to the next request; none by default (#579)")
{
    auto least_gap = [](int wait) {
        Runtime rt;
        FakeModbusServer srv;
        rt.tag("a", TagType::Int, 0);
        rt.tag("b", TagType::Int, 0);
        { auto g = srv.lock(); srv.holding[0] = 1; srv.holding[1] = 2; }
        // two rows: two requests a round (one a row)
        json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "a", "area": "holding", "addr": 0 }, { "tag": "b", "area": "holding", "addr": 1 } ])"), 20);
        if(wait >= 0) cfg["send_wait_ms"] = wait;
        REQUIRE(start_modbus(rt, cfg) == 1);
        REQUIRE(wait_for([] { return tagv("a") == 1 && tagv("b") == 2; }));
        sleep_ms(wait > 0 ? 1500 : 300);
        rt.drivers.stop_all();
        auto g = srv.lock();
        REQUIRE(srv.asked_at.size() >= 6);
        double least = 1e9;
        for(size_t i = 2; i < srv.asked_at.size(); i++)
            least = std::min(least, std::chrono::duration<double, std::milli>(srv.asked_at[i] - srv.asked_at[i - 1]).count());
        return least;
    };
    // (each request 150 ms after the answer before - seen by the server, whose thread may wake 15 ms late on Windows)
    CHECK(least_gap(150) >= 125);
    CHECK(least_gap(-1) < 60);                                // (none: the second request of a round follows at once)
}

TEST_CASE("modbus_tcp: a driver stopped during its \"send_wait_ms\" sends no read after it, without the wait (#779)")
{
    Runtime rt;
    FakeModbusServer srv;
    rt.tag("a", TagType::Int, 0);
    rt.tag("b", TagType::Int, 0);
    { auto g = srv.lock(); srv.holding[0] = 1; srv.holding[1] = 2; }
    json cfg = modbus_cfg(srv, json::parse(R"([ { "tag": "a", "area": "holding", "addr": 0 }, { "tag": "b", "area": "holding", "addr": 1 } ])"), 20);
    cfg["send_wait_ms"] = 1000;                               // (the driver is in the wait almost all the time)
    REQUIRE(start_modbus(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("a") == 1; }));
    sleep_ms(300);
    size_t before = 0;
    { auto g = srv.lock(); before = srv.asked_at.size(); }
    rt.drivers.stop_all();
    sleep_ms(100);
    auto g = srv.lock();
    CHECK(srv.asked_at.size() == before);                     // (0.16: one more read at once - CI saw two 0.75 ms apart)
}

