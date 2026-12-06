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
#include "refused_release.hpp"
#include "util.hpp"
#include "modbus_link.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <atomic>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace hml;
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
    // what the requests asked for (review 5 PCP3: neighbours in one request)
    struct Asked { uint8_t fc; uint16_t addr, qty; bool operator==(const Asked& o) const { return fc == o.fc && addr == o.addr && qty == o.qty; } };
    std::vector<Asked> asked;                   // every read request (guarded by mutex)
    std::set<uint16_t> no_holding;              // holding registers the unit does not have: a read that touches one is refused (guarded by mutex)
    std::atomic<int>   most{ 0 };               // > 0: more registers or bits than this in one read are refused (exception 3)
    std::atomic<int>   over{ 0 };               // ... or (1) not answered, (2) the connection is closed, (3) only `most` are answered
    std::atomic<int>   busy_at{ 0 };            // > 0: the read of more than one register or bit with this number is refused once (exception 6)
    std::atomic<bool>  mute{ false };           // nothing is answered
    std::atomic<bool>  refuse_all{ false };     // every read is refused (exception 2): a PLC in program mode
    std::atomic<int>   multi{ 0 };              // (the reads of more than one so far)
    std::atomic<int>   delay_ms{ 0 };           // the unit takes this long for an answer
    std::atomic<int>   requests{ 0 };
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

            uint8_t resp[260];
            int rlen = handle(pdu, len, resp);
            if(rlen == 0) continue;                                      // (no answer)
            if(rlen < 0) return;                                         // (the connection is closed)
            uint8_t frame[7 + 260];
            std::memcpy(frame, hdr, 7);
            frame[4] = static_cast<uint8_t>((rlen + 1) >> 8);
            frame[5] = static_cast<uint8_t>((rlen + 1) & 0xFF);
            std::memcpy(frame + 7, resp, static_cast<size_t>(rlen));
            if(send(c, reinterpret_cast<const char*>(frame), 7 + rlen, 0) != 7 + rlen) return;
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
            if(most > 0 && qty > most) {
                if(over == 1) return 0;
                if(over == 2) return -1;
                if(over == 3) qty = static_cast<uint16_t>(most.load());
                else { resp[0] = static_cast<uint8_t>(fc | 0x80); resp[1] = 3; return 2; }
            }
            if(qty > 1 && ++multi == busy_at) { resp[0] = static_cast<uint8_t>(fc | 0x80); resp[1] = 6; return 2; }
            if(refuse_all) { resp[0] = static_cast<uint8_t>(fc | 0x80); resp[1] = 2; return 2; }
            if(fc == 0x03)
                for(int i = 0; i < qty; i++)
                    if(no_holding.count(static_cast<uint16_t>(addr + i))) { resp[0] = static_cast<uint8_t>(fc | 0x80); resp[1] = 2; return 2; }
        }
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

TEST_CASE("modbus: a value outside the tag's limits is shown as the device holds it, writes are clamped" * doctest::test_suite("safety"))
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
    sp->set_number(500, nullptr);                              // the operator's write is limited to 100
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
    { auto g = srv.lock(); srv.holding[0] = 1; srv.holding[1] = 2; srv.holding[2] = 3; srv.input[0] = 4; srv.discrete[0] = true; }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "rw", "ro", "wo", "in", "di", "c" }) rt.tag(n, TagType::Float);
    json map = json::parse(R"([
        { "tag": "rw", "area": "holding", "addr": 0 },
        { "tag": "ro", "area": "holding", "addr": 1, "access": "ro" },
        { "tag": "wo", "area": "holding", "addr": 2, "access": "WO" },
        { "tag": "in", "area": "input",   "addr": 0 },
        { "tag": "di", "area": "discrete","addr": 0 },
        { "tag": "c",  "area": "coil",    "addr": 0, "access": "ro" }
    ])");
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map)) == 1);
    // (online: the values come during the first round, the driver takes writes once it is complete)
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("rw") == 1 && tagv("ro") == 2 && tagv("in") == 4 && tagv("di") == 1; }));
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

    // read-only / input / discrete tags: UI writes never reach the wire
    int before06 = srv.count(0x06), before05 = srv.count(0x05);
    tags().find("ro")->set_number(50, nullptr);
    tags().find("in")->set_number(50, nullptr);
    tags().find("di")->set_number(0, nullptr);
    tags().find("c")->set_number(1, nullptr);
    tags().dispatch(false);
    sleep_ms(150);
    CHECK(srv.count(0x06) == before06);
    CHECK(srv.count(0x05) == before05);
    auto g = srv.lock();
    CHECK(srv.holding[1] == 2);
    CHECK_FALSE(srv.coils[0]);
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
    {   // ... and the screen can say which writes did not go out, and why
        int blocked = 0;
        for(const WriteNotice& n : write_notices(millis(), 10000)) if(n.why == WriteProblem::NotAllowed) blocked++;
        CHECK(blocked == 3);                                    // out, wide, c_out
    }
    write_notices_clear();

    // an address typed on the device: the same rule, and the page says why
    Driver* d = rt.drivers.all().at(0);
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

// review 4, S1 and S14: with the real driver and a server
TEST_CASE("modbus: the OFF of a held button written while the PLC is away is sent first when it is back; a refused write is told" * doctest::test_suite("safety"))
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
    auto wait_polling = [&](auto pred, uint32_t ms) {            // (as the main loop: the tags, then the drivers)
        const uint32_t t0 = millis();
        for(;;) {
            tags().dispatch(false);
            rt.drivers.poll(millis());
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
    { MustArrive release; jog->set_number(0, nullptr); }         // the finger is lifted ("on_release")
    sp->set_number(5, nullptr);                                  // and something else is written: dropped, as before
    tags().dispatch(false);
    CHECK(d->kept_writes() == std::vector<std::string>{ "jog" });

    srv = std::make_unique<FakeModbusServer>(port);              // it is back, with the coil still ON
    { auto g = srv->lock(); srv->coils[0] = true; }
    REQUIRE(wait_polling([&] { auto g = srv->lock(); return !srv->coils[0]; }, 9000));
    REQUIRE(wait_polling([&] { return d->kept_writes().empty() && tagv("jog") == 0 && tagv("sp") == 0; }, 3000));
    CHECK(srv->count(0x05) == 1);
    CHECK(srv->count(0x06) == 0);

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
            rt.drivers.poll(millis());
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
    // none of them reached the PLC, and every one is said: no connection, or no answer for the one that was on the wire
    const std::vector<WriteNotice> said = write_notices(millis(), 60000);
    for(int i = 0; i < 6; i++) {
        CAPTURE(i);
        CHECK(std::any_of(said.begin(), said.end(), [&](const WriteNotice& n) { return n.tag == "sp" + std::to_string(i) && (n.why == WriteProblem::NotConnected || n.why == WriteProblem::NoAnswer); }));
    }
    write_notices_clear();
}

// The rule for a write without a connection is one, in the base (driver.hpp): every driver with a connection asks it,
// and tells what became of each write - a driver that does not keeps the ON of a held button in the PLC.
TEST_CASE("drivers: every PLC driver takes its writes through Driver::accept_write and reports them with write_done" * doctest::test_suite("safety"))
{
    for(const char* name : { "driver_modbus.cpp", "driver_fins.cpp", "driver_slmp.cpp", "driver_s7.cpp", "driver_enip.cpp", "driver_opcua_client.cpp" }) {
        CAPTURE(name);
        const std::string src = read_file((hmltest::source_dir() / "src" / name).u8string(), 4u << 20).value_or("");
        REQUIRE_FALSE(src.empty());
        CHECK(src.find("accept_write(") != std::string::npos);
        CHECK(src.find("write_done(") != std::string::npos);
        CHECK(src.find("requeue_write(") != std::string::npos);
        CHECK(src.find("writes_waiting()") != std::string::npos);
    }
}

// ================================================================ a release the device refuses (review 5, SAF3)

TEST_CASE("modbus: the OFF of a held button that the PLC refuses with an exception is kept, asked again, and arrives" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeModbusServer srv;
    rt.tag("online", TagType::Bool);
    Tag* jog = rt.tag("jog", TagType::Bool);
    REQUIRE(start_modbus(rt, modbus_cfg(srv, json::parse(R"([ { "tag": "jog", "area": "coil", "addr": 0 } ])"))) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    hmltest::check_refused_release_is_asked_again(rt, jog, [&]() -> bool { auto g = srv.lock(); return srv.coils[0]; },
                                                  [&](bool on) { srv.exception_fc = on ? 0x05 : 0; });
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
        rt.drivers.poll(millis());
        CHECK_FALSE(d->takes_writes());
        rt.drivers.stop_all();
        CHECK(rt.drivers.all().empty());
    }
    // a serial line has the stations 0 .. 247
    CHECK(driver_address_problem(json::parse(R"({ "unit_id": 248 })"), "modbus_rtu") == "unit_id 248 is not a whole number 0 .. 247");
    CHECK(driver_address_problem(json::parse(R"({ "unit_id": 247, "map": [ { "unit_id": 250 } ] })"), "modbus_ascii") == "map[0]: unit_id 250 is not a whole number 0 .. 247");
    CHECK(driver_address_problem(json::parse(R"({ "unit_id": 247, "map": [ { "unit_id": 0 }, "x" ] })"), "modbus_rtu").empty());
}

// ================================================================ review 5 PCP3: neighbours in one request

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
} // namespace

TEST_CASE("modbus: neighbours of an area are read in one request - up to 125 registers; a gap the map does not name is not read through (review 5 PCP3)")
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

    // a round: 6 requests for 56 items (it was 56)
    const std::vector<Asked> round = one_round(srv, { 3, 0, 44 });
    CHECK(round.size() == 6);
    CHECK(has(round, { 3, 0, 44 }));                     // 40 words, the float, the s32
    CHECK(has(round, { 3, 50, 1 }));                     // beyond the gap: by itself
    CHECK(has(round, { 1, 0, 10 }));
    CHECK(has(round, { 1, 20, 1 }));
    CHECK(has(round, { 4, 7, 2 }));
    CHECK(has(round, { 2, 1, 1 }));
    {
        auto g = srv.lock();
        for(uint16_t a = 44; a < 50; a++) { CAPTURE(a); CHECK(srv.polled_holding.count(a) == 0); }     // never asked for
    }
    // a change of the PLC arrives, a write goes out and is not read over
    { auto g = srv.lock(); srv.holding[17] = 4242; srv.coils[4] = true; }
    CHECK(wait_for([] { return tagv("h17") == 4242 && tagv("c4") == 1; }));
}

TEST_CASE("modbus: 300 registers in a row are 3 requests a round (125 at most in one)")
{
    Runtime rt;
    FakeModbusServer srv;
    rt.tag("online", TagType::Bool);
    json map = json::array();
    for(int i = 0; i < 300; i++) { rt.tag("r" + std::to_string(i), TagType::Int); map.push_back({ { "tag", "r" + std::to_string(i) }, { "area", "holding" }, { "addr", 1000 + i } }); }
    { auto g = srv.lock(); srv.holding[(1000 + 299) % srv.holding.size()] = 321; }
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("r299") == 321; }));
    const std::vector<Asked> round = one_round(srv, { 3, 1000, 125 });
    REQUIRE(round.size() == 3);
    CHECK(has(round, { 3, 1125, 125 }));
    CHECK(has(round, { 3, 1250, 50 }));
}

TEST_CASE("modbus: one address the unit refuses does not hide its neighbours - they are read at once and stay in blocks; the refusal is said once (review 5 PCP3)" * doctest::test_suite("safety"))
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
    // from then on: the refused one by itself, its neighbours in two requests
    const std::vector<Asked> round = one_round(srv, { 3, 0, 5 });
    CHECK(round.size() == 3);
    CHECK(has(round, { 3, 5, 1 }));
    CHECK(has(round, { 3, 6, 4 }));
    // the neighbours go on following the PLC
    { auto g = srv.lock(); srv.holding[4] = 444; srv.holding[6] = 666; }
    CHECK(wait_for([] { return tagv("t4") == 444 && tagv("t6") == 666; }));
    sleep_ms(200);                                               // (several rounds)
    CHECK(log.count("reading 't5' (unit 1, holding:5): the unit refuses: illegal data address (2)") == 1);
    CHECK(log.count("the unit refuses") == 1);                   // nothing about the neighbours, nothing again
    // the unit has the register after all: it is read, and that is said once
    { auto g = srv.lock(); srv.no_holding.clear(); }
    CHECK(wait_for([] { return tagv("t5") == 15; }));
    CHECK_FALSE(tags().find("t5")->device_refused());
    CHECK(wait_for([&] { return log.count("'t5' (unit 1, holding:5) can be read again") == 1; }));
}

TEST_CASE("modbus: a unit that takes fewer registers in one request than the protocol allows is asked for less; every value still arrives (review 5 PCP3)")
{
    Runtime rt;
    FakeModbusServer srv;
    BlockLog log;
    srv.most = 4;
    { auto g = srv.lock(); for(size_t i = 0; i < 20; i++) srv.holding[i] = static_cast<uint16_t>(200 + i); }
    rt.tag("online", TagType::Bool);
    json map = json::array();
    for(int i = 0; i < 20; i++) { rt.tag("t" + std::to_string(i), TagType::Int, -1); map.push_back({ { "tag", "t" + std::to_string(i) }, { "area", "holding" }, { "addr", i } }); }
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("t19") == 219; }));
    for(int i = 0; i < 20; i++) { CAPTURE(i); CHECK(tagv(("t" + std::to_string(i)).c_str()) == 200 + i); CHECK_FALSE(tags().find("t" + std::to_string(i))->device_refused()); }
    // it settles: no request is refused any more, and the values follow
    CHECK(wait_for([&] {
        const size_t from = srv.asked_count();
        sleep_ms(120);
        const std::vector<Asked> later = srv.asked_since(from);
        return !later.empty() && std::all_of(later.begin(), later.end(), [](const Asked& a) { return a.qty <= 4; });
    }, 5000));
    { auto g = srv.lock(); srv.holding[13] = 1313; }
    CHECK(wait_for([] { return tagv("t13") == 1313; }));
    CHECK(log.count("in one request") >= 1);
    CHECK(log.count("the unit refuses:") == 0);                  // (no item is refused: nothing is said about one)
}

TEST_CASE("modbus: a round of reading that takes longer than poll_ms is said once, with the numbers (review 5 PCP3)")
{
    Runtime rt;
    FakeModbusServer srv;
    BlockLog log;
    srv.delay_ms = 15;
    rt.tag("online", TagType::Bool);
    json map = json::array();
    for(int i = 0; i < 6; i++) { rt.tag("t" + std::to_string(i), TagType::Int); map.push_back({ { "tag", "t" + std::to_string(i) }, { "area", "holding" }, { "addr", i * 2 } }); }   // no neighbours: 6 requests
    REQUIRE(start_modbus(rt, modbus_cfg(srv, map, 20)) == 1);
    REQUIRE(wait_for([&] { return log.count("longer than \"poll_ms\" (20 ms): 6 request(s) for 6 item(s)") == 1; }, 5000));
    sleep_ms(400);                                               // (more late rounds)
    CHECK(log.count("longer than \"poll_ms\"") == 1);
    // in time again: said, and a later overrun would be said anew
    srv.delay_ms = 0;
    CHECK(wait_for([&] { return log.count("within \"poll_ms\" (20 ms) again") == 1; }, 8000));
}

// ================================================================ review 5, Z1 / Z7: a block that fails

namespace {
// 20 registers in a row, holding 0 .. 19 = 300 + i; the unit takes `most` in one request and does `over` with more
struct TwentyInARow {
    Runtime rt;
    FakeModbusServer srv;
    BlockLog log;
    explicit TwentyInARow(int most, int over, int timeout_ms = 300)
    {
        srv.most = most;
        srv.over = over;
        { auto g = srv.lock(); for(size_t i = 0; i < 20; i++) srv.holding[i] = static_cast<uint16_t>(300 + i); }
        rt.tag("online", TagType::Bool);
        json map = json::array();
        for(int i = 0; i < 20; i++) { rt.tag("t" + std::to_string(i), TagType::Int, -1); map.push_back({ { "tag", "t" + std::to_string(i) }, { "area", "holding" }, { "addr", i } }); }
        json cfg = modbus_cfg(srv, map);
        cfg["timeout_ms"] = timeout_ms;
        REQUIRE(start_modbus(rt, cfg) == 1);
    }
    bool all_read() { for(int i = 0; i < 20; i++) if(tagv(("t" + std::to_string(i)).c_str()) != 300 + i) return false; return true; }
    // what the requests of the next rounds asked for
    std::vector<Asked> later(uint32_t ms = 150) { const size_t from = srv.asked_count(); sleep_ms(ms); return srv.asked_since(from); }
};
bool all_qty(const std::vector<Asked>& l, int lo, int hi) { return !l.empty() && std::all_of(l.begin(), l.end(), [&](const Asked& a) { return a.qty >= lo && a.qty <= hi; }); }
}

TEST_CASE("modbus: a unit that gives no answer to a request longer than it takes, or closes the connection on it - its items are read one by one at once, the connection stays (review 5, Z1)" * doctest::test_suite("safety"))
{
    for(int over : { 1, 2 }) {
        CAPTURE(over);
        TwentyInARow u(8, over);
        // the first round already: every value, and online (the HMI never connected again)
        REQUIRE(wait_for([&] { return u.all_read() && tagv("online") == 1; }, 3000));
        // from then on one by one, as 0.9.1 read them: the block is not asked again - no timeout, no new connection
        const std::vector<Asked> later = u.later();
        CHECK(later.size() >= 20);
        CHECK(all_qty(later, 1, 1));
        CHECK(u.srv.connections == 2);                           // (the one the block broke, and the one after it)
        { auto g = u.srv.lock(); u.srv.holding[13] = 1313; }
        CHECK(wait_for([] { return tagv("t13") == 1313; }));
        CHECK(tagv("online") == 1);
        CHECK(u.log.count("a request for 20 registers from holding:0 got no answer") == 1);
        CHECK(u.log.count("reconnecting") == 0);
    }
}

TEST_CASE("modbus: a unit that is gone is not taken for a block that fails - the block stays, the connection goes and comes as ever (review 5, Z1)")
{
    TwentyInARow u(0, 0, 150);
    REQUIRE(wait_for([&] { return u.all_read() && tagv("online") == 1; }, 3000));
    u.srv.mute = true;
    REQUIRE(wait_for([] { return tagv("online") == 0; }, 3000));
    { auto g = u.srv.lock(); u.srv.holding[5] = 555; }
    u.srv.mute = false;
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("t5") == 555; }, 5000));
    CHECK(wait_for([&] { return all_qty(u.later(), 20, 20); }, 3000));
    CHECK(u.log.count("got no answer") == 0);
}

TEST_CASE("modbus: a unit that answers a long request short is asked for less (review 5, Z1)")
{
    TwentyInARow u(8, 3);
    REQUIRE(wait_for([&] { return u.all_read() && tagv("online") == 1; }, 3000));
    CHECK(wait_for([&] { return all_qty(u.later(), 2, 8); }, 3000));
    CHECK(u.log.count("short or wrong") >= 1);
    { auto g = u.srv.lock(); u.srv.holding[17] = 1717; }
    CHECK(wait_for([] { return tagv("t17") == 1717; }));
}

TEST_CASE("modbus: a busy unit, or one that refuses everything for a while, does not cut the blocks for good (review 5, Z7)")
{
    {
        TwentyInARow u(0, 0);
        u.srv.busy_at = 3;                                       // (exception 6, once)
        REQUIRE(wait_for([&] { return u.all_read() && u.srv.multi >= 6; }, 3000));
        CHECK(all_qty(u.later(), 20, 20));
        CHECK(u.log.count("from now on at most") == 0);
    }
    {
        TwentyInARow u(0, 0);
        REQUIRE(wait_for([&] { return u.all_read(); }, 3000));
        u.srv.refuse_all = true;                                 // a PLC in program mode
        CHECK(wait_for([] { return tags().find("t7")->device_refused(); }, 3000));
        sleep_ms(100);
        u.srv.refuse_all = false;
        { auto g = u.srv.lock(); u.srv.holding[7] = 777; }
        REQUIRE(wait_for([] { return tagv("t7") == 777 && !tags().find("t7")->device_refused(); }, 3000));
        CHECK(wait_for([&] { return all_qty(u.later(), 20, 20); }, 3000));          // back in one request
    }
    {
        // a unit that refuses a long request every time (exception 3) is asked for less, as before
        TwentyInARow u(8, 0);
        REQUIRE(wait_for([&] { return u.all_read(); }, 3000));
        CHECK(wait_for([&] { return all_qty(u.later(), 1, 8); }, 3000));
    }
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
