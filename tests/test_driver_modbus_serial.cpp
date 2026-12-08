// Modbus RTU and Modbus ASCII: the frame helpers, and the drivers against a fake slave line.
// The fake line is reached through TCP ("host" / "port" instead of "device"), which carries
// exactly the same frames as a serial port; on Linux one test also runs over a pseudo terminal
// to cover the serial port code.
#ifdef _WIN32
#  include <winsock2.h>
#  include <ws2tcpip.h>
using tsock_t = SOCKET;
using socklen_t = int;
static const tsock_t kBadSock = INVALID_SOCKET;
static void close_sock(tsock_t s) { closesocket(s); }
#else
#  include <arpa/inet.h>
#  include <fcntl.h>
#  include <netinet/in.h>
#  include <pty.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
using tsock_t = int;
static const tsock_t kBadSock = -1;
static void close_sock(tsock_t s) { close(s); }
#endif

#include <doctest.h>
#include "comm_watch.hpp"
#include "data_transfer.hpp"
#include "lvgl_fixture.hpp"
#include "modbus_link.hpp"
#include "project.hpp"
#include "reconnect_read_first.hpp"
#include "util.hpp"
#include "write_tag.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace hml;
using hmltest::Runtime;

namespace {

// ---------------------------------------------------------------- a line with two slaves
// Units 1 and 2 answer (each with its own registers), every other unit stays silent, as on a
// real RS-485 line. Speaks RTU or ASCII frames.
struct Slaves {
    std::mutex mu;
    std::array<std::array<uint16_t, 64>, 3> holding{};   // [unit]
    std::array<std::array<uint16_t, 64>, 3> input{};
    std::array<std::array<bool, 64>, 3>     coils{};
    std::atomic<int>  requests{ 0 };
    std::atomic<int>  corrupt{ 0 };                       // damage the next N answers (wrong checksum)
    std::atomic<bool> mute{ false };                      // nobody answers
    std::atomic<int>  most{ 0 };                          // > 0: a read of more registers than this is not answered
    std::atomic<bool> unit2_off{ false };                 // unit 2 is switched off
    std::atomic<bool> unit2_off_at_write{ false };        // unit 2 is switched off by the next write to it (not answered)
    std::atomic<bool> unit2_reads_off{ false };           // unit 2 answers writes but not reads
    std::atomic<int>  longest{ 0 };                       // the most registers or bits asked for in one read
    std::atomic<int>  spoil2{ 0 };                        // unit 2's answers: 1 a bad checksum, 2 from unit 3, 3 to another function
    std::atomic<int>  unit2_exception{ 0 };               // > 0: unit 2 answers reads with this exception
    std::atomic<bool> kick{ false };                      // the line's connection is closed (the gateway, a stream error)
    std::atomic<int>  connections{ 0 };
    std::atomic<int>  late2_ms{ 0 };                      // > 0: unit 2 answers this long after the request (later than timeout_ms)
    int answered_unit = -1;                               // the unit of the answer feed returned
    int requests_to[256] = {};

    // adu = unit + PDU; returns the answer adu, empty = no answer
    std::vector<uint8_t> handle(const std::vector<uint8_t>& adu)
    {
        std::lock_guard<std::mutex> lock(mu);
        requests++;
        if(adu.size() < 6) return {};
        uint8_t unit = adu[0], fc = adu[1];
        requests_to[unit]++;
        if(mute || (unit != 1 && unit != 2)) return {};
        if(unit == 2 && unit2_off_at_write && (fc == 0x05 || fc == 0x06 || fc == 0x10)) { unit2_off_at_write = false; unit2_off = true; }
        if(unit == 2 && unit2_off) return {};
        if(unit == 2 && unit2_reads_off && fc >= 0x01 && fc <= 0x04) return {};
        if(unit == 2 && unit2_exception > 0 && fc >= 0x01 && fc <= 0x04) return { unit, static_cast<uint8_t>(fc | 0x80), static_cast<uint8_t>(unit2_exception.load()) };
        uint16_t addr = static_cast<uint16_t>((adu[2] << 8) | adu[3]), n = static_cast<uint16_t>((adu[4] << 8) | adu[5]);
        std::vector<uint8_t> out{ unit, fc };
        if(fc >= 1 && fc <= 4 && n > longest) longest = n;
        if(most > 0 && (fc == 0x03 || fc == 0x04) && n > most) return {};
        if(addr >= 60) return { unit, static_cast<uint8_t>(fc | 0x80), 2 };                 // illegal data address
        switch(fc) {
            case 0x01: out.push_back(1); out.push_back(coils[unit][addr] ? 1 : 0); break;
            case 0x03: case 0x04:
                out.push_back(static_cast<uint8_t>(n * 2));
                for(int i = 0; i < n; i++) {
                    uint16_t v = fc == 3 ? holding[unit][addr + i] : input[unit][addr + i];
                    out.push_back(static_cast<uint8_t>(v >> 8)); out.push_back(static_cast<uint8_t>(v & 0xFF));
                }
                break;
            case 0x05: coils[unit][addr] = adu[4] == 0xFF; out.insert(out.end(), adu.begin() + 2, adu.begin() + 6); break;
            case 0x06: holding[unit][addr] = n; out.insert(out.end(), adu.begin() + 2, adu.begin() + 6); break;
            case 0x10:
                for(int i = 0; i < n; i++) holding[unit][addr + i] = static_cast<uint16_t>((adu[7 + i * 2] << 8) | adu[8 + i * 2]);
                out.insert(out.end(), adu.begin() + 2, adu.begin() + 6);
                break;
            default: return { unit, static_cast<uint8_t>(fc | 0x80), 1 };
        }
        return out;
    }

    // Feed received bytes; returns what to send back (possibly nothing yet).
    std::string feed(bool ascii, std::string& buf, const char* data, int len)
    {
        buf.append(data, static_cast<size_t>(len));
        std::vector<uint8_t> adu;
        if(ascii) {
            size_t nl = buf.find('\n');
            if(nl == std::string::npos) return {};
            bool ok = modbus_ascii_decode(buf.substr(0, nl + 1), adu);
            buf.erase(0, nl + 1);
            if(!ok) return {};
        }
        else {
            // requests of this client: FC 1-6 are 8 bytes, FC 16 is 9 + byte count
            if(buf.size() < 8) return {};
            size_t total = static_cast<uint8_t>(buf[1]) == 0x10 ? 9 + static_cast<uint8_t>(buf[6]) : 8;
            if(buf.size() < total) return {};
            int n = modbus_rtu_check(reinterpret_cast<const uint8_t*>(buf.data()), static_cast<int>(total));
            if(n > 0) adu.assign(buf.begin(), buf.begin() + n);
            buf.erase(0, total);
            if(n <= 0) return {};
        }
        std::vector<uint8_t> out = handle(adu);
        if(out.empty()) return {};
        answered_unit = out[0];
        const int spoil = out[0] == 2 ? spoil2.load() : 0;
        if(spoil == 2) out[0] = 3;
        if(spoil == 3) out[1] = static_cast<uint8_t>(out[1] == 0x03 ? 0x04 : 0x03);
        std::string frame;
        if(ascii) frame = modbus_ascii_frame(out.data(), out.size());
        else { auto f = modbus_rtu_frame(out.data(), out.size()); frame.assign(f.begin(), f.end()); }
        if(corrupt > 0 || spoil == 1) { if(corrupt > 0) corrupt--; frame[frame.size() - (ascii ? 3 : 1)] ^= 0x01; }       // spoil the checksum
        return frame;
    }
};

class FakeLine {
public:
    explicit FakeLine(bool ascii) : ascii_(ascii)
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
        REQUIRE(bind(listen_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
        REQUIRE(listen(listen_, 1) == 0);
        socklen_t len = sizeof(addr);
        REQUIRE(getsockname(listen_, reinterpret_cast<sockaddr*>(&addr), &len) == 0);
        port_ = ntohs(addr.sin_port);
        running_ = true;
        thread_ = std::thread([this] { run(); });
    }
    ~FakeLine()
    {
        running_ = false;
        if(thread_.joinable()) thread_.join();
        close_sock(listen_);
    }
    int port() const { return port_; }
    Slaves s;

private:
    static bool readable(tsock_t fd, int ms)
    {
        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(fd, &rd);
        timeval tv{ 0, ms * 1000 };
        return select(static_cast<int>(fd) + 1, &rd, nullptr, nullptr, &tv) > 0;
    }
    void run()
    {
        while(running_) {
            if(!readable(listen_, 20)) continue;
            tsock_t c = accept(listen_, nullptr, nullptr);
            if(c == kBadSock) continue;
            s.connections++;
            std::string buf;
            std::vector<std::pair<uint32_t, std::string>> late;     // answers of a late unit 2: when they go out
            while(running_) {
                if(s.kick.exchange(false)) break;
                for(auto it = late.begin(); it != late.end();) {
                    if(static_cast<int32_t>(millis() - it->first) < 0) { ++it; continue; }
                    send(c, it->second.data(), static_cast<int>(it->second.size()), 0);
                    it = late.erase(it);
                }
                if(!readable(c, late.empty() ? 20 : 2)) continue;
                char in[256];
                int n = static_cast<int>(recv(c, in, sizeof(in), 0));
                if(n <= 0) break;
                // (every request that is in)
                for(size_t had = buf.size() + 1; buf.size() != had || n > 0; n = 0) {
                    had = buf.size();
                    std::string out = s.feed(ascii_, buf, in, n);
                    if(out.empty()) continue;
                    if(s.answered_unit == 2 && s.late2_ms > 0) late.emplace_back(millis() + static_cast<uint32_t>(s.late2_ms.load()), out);
                    else send(c, out.data(), static_cast<int>(out.size()), 0);
                }
            }
            close_sock(c);
        }
    }
    bool ascii_;
    tsock_t listen_ = kBadSock;
    int port_ = 0;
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

double tagv(const char* name) { return tags().find(name)->get_number(); }

int start(Runtime& rt, const json& cfg)
{
    json arr = json::array({ cfg });
    return rt.drivers.load(&arr);
}

json line_cfg(const char* type, int port, const json& map)
{
    return json{ { "type", type }, { "host", "127.0.0.1" }, { "port", port }, { "unit_id", 1 },
                 { "poll_ms", 20 }, { "timeout_ms", 150 }, { "status_tag", "online" }, { "map", map } };
}

} // namespace

// ---------------------------------------------------------------- frames

TEST_CASE("modbus frames: CRC-16, LRC, RTU and ASCII encoding")
{
    const uint8_t req[] = { 0x01, 0x03, 0x00, 0x00, 0x00, 0x0A };          // read 10 holding registers of unit 1
    CHECK(modbus_crc16(req, sizeof(req)) == 0xCDC5);                        // on the wire: C5 CD
    std::vector<uint8_t> rtu = modbus_rtu_frame(req, sizeof(req));
    REQUIRE(rtu.size() == 8);
    CHECK(rtu[6] == 0xC5);
    CHECK(rtu[7] == 0xCD);
    CHECK(modbus_rtu_check(rtu.data(), 8) == 6);
    rtu[3] ^= 1;
    CHECK(modbus_rtu_check(rtu.data(), 8) == -1);
    CHECK(modbus_rtu_check(rtu.data(), 3) == -1);

    CHECK(modbus_lrc(req, sizeof(req)) == 0xF2);
    CHECK(modbus_ascii_frame(req, sizeof(req)) == ":01030000000AF2\r\n");

    std::vector<uint8_t> adu;
    REQUIRE(modbus_ascii_decode(":01030000000AF2\r\n", adu));
    CHECK(adu == std::vector<uint8_t>(req, req + 6));
    CHECK(modbus_ascii_decode("noise:01030000000af2\n", adu));              // lower case, junk before the frame
    CHECK(adu.size() == 6);
    CHECK_FALSE(modbus_ascii_decode(":01030000000AF3\r\n", adu));           // wrong LRC
    CHECK_FALSE(modbus_ascii_decode(":01030000000AF\r\n", adu));            // odd number of digits
    CHECK_FALSE(modbus_ascii_decode(":0103000000ZZF2\r\n", adu));
    CHECK_FALSE(modbus_ascii_decode("01030000000AF2\r\n", adu));            // no start character
    CHECK_FALSE(modbus_ascii_decode(":01\r\n", adu));
}

TEST_CASE("modbus frames: the length of an RTU response is known from its first bytes")
{
    const uint8_t rd[] = { 0x01, 0x03, 0x04, 0, 0, 0, 0 };
    CHECK(modbus_rtu_response_len(rd, 1) == 0);
    CHECK(modbus_rtu_response_len(rd, 2) == 0);                             // the byte count is still missing
    CHECK(modbus_rtu_response_len(rd, 3) == 3 + 4 + 2);
    const uint8_t wr[] = { 0x01, 0x06 };
    CHECK(modbus_rtu_response_len(wr, 2) == 8);
    const uint8_t wr16[] = { 0x01, 0x10 };
    CHECK(modbus_rtu_response_len(wr16, 2) == 8);
    const uint8_t ex[] = { 0x01, 0x83 };
    CHECK(modbus_rtu_response_len(ex, 2) == 5);
    const uint8_t odd[] = { 0x01, 0x2B };
    CHECK(modbus_rtu_response_len(odd, 2) == -1);
}

TEST_CASE("serial settings: description and character time")
{
    SerialSettings s;
    s.device = "/dev/ttyUSB0";
    CHECK(s.describe() == "/dev/ttyUSB0 9600 8N1");
    CHECK(s.char_time_us(1) == 1041);                                       // 10 bits at 9600 baud
    s.baud = 19200; s.data_bits = 7; s.parity = 'E';
    CHECK(s.describe() == "/dev/ttyUSB0 19200 7E1");
    CHECK(s.char_time_us(3.5) == 1822);
}

// ---------------------------------------------------------------- drivers

static void exercise(const char* type, bool ascii)
{
    Runtime rt;
    FakeLine line(ascii);
    {
        std::lock_guard<std::mutex> lock(line.s.mu);
        line.s.holding[1][0] = 1234;
        line.s.holding[1][1] = 0xFFFE;                  // s16 -2
        line.s.holding[1][2] = 250;                     // scaled
        line.s.holding[1][3] = 0x3FC0; line.s.holding[1][4] = 0;   // float 1.5
        line.s.input[1][0] = 77;
        line.s.coils[1][2] = true;
        line.s.holding[2][0] = 2222;                    // the same address on the second unit
    }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "h", "hs", "hsc", "ir", "u2", "u9", "bad" }) rt.tag(n, TagType::Int);
    rt.tag("hf", TagType::Float);
    rt.tag("c", TagType::Bool);
    json map = json::parse(R"([
        { "tag": "h",   "area": "holding", "addr": 0 },
        { "tag": "hs",  "area": "holding", "addr": 1, "dtype": "s16" },
        { "tag": "hsc", "area": "holding", "addr": 2, "scale": 0.1 },
        { "tag": "hf",  "area": "holding", "addr": 3, "dtype": "float" },
        { "tag": "ir",  "area": "input",   "addr": 0 },
        { "tag": "c",   "area": "coil",    "addr": 2 },
        { "tag": "u2",  "area": "holding", "addr": 0, "unit_id": 2 },
        { "tag": "u9",  "area": "holding", "addr": 0, "unit_id": 9 },
        { "tag": "bad", "area": "holding", "addr": 61 }
    ])");
    REQUIRE(start(rt, line_cfg(type, line.port(), map)) == 1);

    // ---- everything that answers is read; the silent unit 9 does not stop the others
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("h") == 1234 && tagv("u2") == 2222; }));
    CHECK(tagv("hs") == -2);
    CHECK(tagv("hsc") == 25);
    CHECK(tagv("hf") == doctest::Approx(1.5));
    CHECK(tagv("ir") == 77);
    CHECK(tagv("c") == 1);
    CHECK(tagv("u9") == 0);
    CHECK(tagv("bad") == 0);                             // an exception answer: the unit is alive, the value stays

    // ---- writes: single register, two registers, coil, the other unit
    REQUIRE(rt.wait_writable());
    tags().find("h")->set_number(4321, nullptr);
    tags().find("hf")->set_number(-2.5, nullptr);
    tags().find("c")->set_number(0, nullptr);
    tags().find("u2")->set_number(99, nullptr);
    REQUIRE(wait_for([&] { std::lock_guard<std::mutex> lock(line.s.mu); return line.s.holding[1][0] == 4321 && line.s.holding[2][0] == 99 && !line.s.coils[1][2]; }));
    {
        std::lock_guard<std::mutex> lock(line.s.mu);
        CHECK(line.s.holding[1][3] == 0xC020);
        CHECK(line.s.holding[1][4] == 0x0000);
    }
    CHECK(tagv("h") == 4321);
    CHECK(tagv("online") == 1);

    // ---- damaged answers are not taken for values
    {
        std::lock_guard<std::mutex> lock(line.s.mu);
        line.s.holding[1][0] = 5;
    }
    line.s.corrupt = 3;
    REQUIRE(wait_for([] { return tagv("h") == 5; }));    // after the damaged ones, a good one arrives
    CHECK(line.s.corrupt == 0);

    // ---- nobody answers: offline, and online again when they are back
    line.s.mute = true;
    REQUIRE(wait_for([] { return tagv("online") == 0; }));
    { std::lock_guard<std::mutex> lock(line.s.mu); line.s.holding[1][0] = 6; }
    line.s.mute = false;
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("h") == 6; }, 8000));
}

TEST_CASE("modbus_rtu: polls, writes, several units, damaged frames, offline and back")
{
    exercise("modbus_rtu", false);
}

TEST_CASE("modbus_ascii: polls, writes, several units, damaged frames, offline and back")
{
    exercise("modbus_ascii", true);
}

TEST_CASE("modbus_rtu / modbus_ascii: a reconnect is a start: nothing is written until the line was read on the new connection (review 5 re-check, P3)" * doctest::test_suite("safety"))
{
    for(const bool ascii : { false, true }) {
        CAPTURE(ascii);
        Runtime rt;
        FakeLine line(ascii);
        { std::lock_guard<std::mutex> lock(line.s.mu); line.s.holding[1][10] = 5; }
        hmltest::LinkProxy proxy(static_cast<uint16_t>(line.port()));
        rt.tag("online", TagType::Bool);
        Tag* count = rt.tag("count", TagType::Int);
        rt.tag("run", TagType::Bool);
        json cfg = line_cfg(ascii ? "modbus_ascii" : "modbus_rtu", proxy.port(),
                            json::parse(R"([ { "tag": "count", "area": "holding", "addr": 10 }, { "tag": "run", "area": "coil", "addr": 1 } ])"));
        cfg["timeout_ms"] = 3000;
        // (#483: connected once the line (here the gateway's connection) is open, before the first round - looked at)
        hmltest::check_reconnect_reads_first(rt, proxy, cfg, count, [&] { std::lock_guard<std::mutex> lock(line.s.mu); return static_cast<double>(line.s.holding[1][10]); },
                                             [&](double v) { std::lock_guard<std::mutex> lock(line.s.mu); line.s.holding[1][10] = static_cast<uint16_t>(v); }, 5, true, 200);
    }
}

TEST_CASE("modbus_rtu / modbus_ascii: a unit that answers after timeout_ms - its late answer is thrown away, never taken for the next request: no value of another address shown as good (review Q5A-1)" * doctest::test_suite("safety"))
{
    for(const bool ascii : { false, true }) {
        CAPTURE(ascii);
        Runtime rt;
        FakeLine line(ascii);
        {
            std::lock_guard<std::mutex> lock(line.s.mu);
            line.s.holding[1][10] = 5;
            line.s.holding[2][10] = 7;
            line.s.holding[2][50] = 99;
        }
        line.s.late2_ms = 200;                                     // timeout_ms 150: every answer of unit 2 comes 50 ms late or more
        rt.tag("online", TagType::Bool);
        for(const char* n : { "a", "b", "d" }) rt.tag(n, TagType::Int, -1);
        json map = json::parse(R"([
            { "tag": "a", "area": "holding", "addr": 10 },
            { "tag": "b", "area": "holding", "addr": 10, "unit_id": 2 },
            { "tag": "d", "area": "holding", "addr": 50, "unit_id": 2 }
        ])");
        REQUIRE(start(rt, line_cfg(ascii ? "modbus_ascii" : "modbus_rtu", line.port(), map)) == 1);
        REQUIRE(wait_for([] { return tagv("a") == 5; }));
        bool swapped = false, a_wrong = false;
        const uint32_t t0 = millis();
        while(millis() - t0 < 2500) {
            tags().dispatch(false);
            const Tag* b = tags().find("b");
            const Tag* d = tags().find("d");
            if((b->get_number() == 99 && !b->device_refused()) || (d->get_number() == 7 && !d->device_refused())) swapped = true;
            if(tagv("a") != 5) a_wrong = true;
            sleep_ms(5);
        }
        CHECK_FALSE(swapped);                                      // (up to 0.11.0: b showed 99 and d 7, not greyed)
        CHECK_FALSE(a_wrong);
        CHECK(tagv("online") == 1);
        // the unit answers in time again: read at once
        line.s.late2_ms = 0;
        CHECK(wait_for([] { return tagv("b") == 7 && tagv("d") == 99 && !tags().find("b")->device_refused(); }, 3000));
    }
}

TEST_CASE("modbus_rtu: a silent unit is asked once per cycle, not once per item")
{
    Runtime rt;
    FakeLine line(false);
    rt.tag("online", TagType::Bool);
    for(const char* n : { "a", "b", "c", "d", "ok" }) rt.tag(n, TagType::Int);
    json map = json::parse(R"([
        { "tag": "a", "area": "holding", "addr": 0, "unit_id": 7 },
        { "tag": "b", "area": "holding", "addr": 1, "unit_id": 7 },
        { "tag": "c", "area": "holding", "addr": 2, "unit_id": 7 },
        { "tag": "d", "area": "holding", "addr": 3, "unit_id": 7 },
        { "tag": "ok", "area": "holding", "addr": 0 }
    ])");
    { std::lock_guard<std::mutex> lock(line.s.mu); line.s.holding[1][0] = 8; }
    REQUIRE(start(rt, line_cfg("modbus_rtu", line.port(), map)) == 1);
    REQUIRE(wait_for([] { return tagv("ok") == 8; }));
    sleep_ms(1000);
    std::lock_guard<std::mutex> lock(line.s.mu);
    // every cycle: one request to unit 7 (150 ms timeout, and up to 150 ms listening for its late answer: Q5A-1), one to unit 1
    CHECK(line.s.requests_to[7] >= 2);
    CHECK(line.s.requests_to[7] <= line.s.requests_to[1] + 1);
    CHECK(tagv("online") == 1);                          // unit 1 answers: the line is online
}

TEST_CASE("modbus_rtu / modbus_ascii: every item is read with a request of its own - a unit that does not answer a longer one, or is off when the line starts, is read as in 0.9.1 (review 5, Z1, Y5)" * doctest::test_suite("safety"))
{
    for(const char* type : { "modbus_rtu", "modbus_ascii" }) {
        CAPTURE(type);
        Runtime rt;
        FakeLine line(std::string(type) == "modbus_ascii");
        line.s.most = 1;
        line.s.unit2_off = true;
        rt.tag("online", TagType::Bool);
        json map = json::array();
        {
            std::lock_guard<std::mutex> lock(line.s.mu);
            for(int i = 0; i < 6; i++) { line.s.holding[1][static_cast<size_t>(i)] = static_cast<uint16_t>(60 + i); line.s.holding[2][static_cast<size_t>(i)] = static_cast<uint16_t>(80 + i); }
        }
        for(int i = 0; i < 6; i++) { rt.tag("r" + std::to_string(i), TagType::Int, -1); map.push_back({ { "tag", "r" + std::to_string(i) }, { "area", "holding" }, { "addr", i } }); }
        for(int i = 0; i < 6; i++) { rt.tag("u" + std::to_string(i), TagType::Int, -1); map.push_back({ { "tag", "u" + std::to_string(i) }, { "area", "holding" }, { "addr", i }, { "unit_id", 2 } }); }
        REQUIRE(start(rt, line_cfg(type, line.port(), map)) == 1);
        REQUIRE(wait_for([] { for(int i = 0; i < 6; i++) if(tagv(("r" + std::to_string(i)).c_str()) != 60 + i) return false; return tagv("online") == 1; }));
        int before;
        { std::lock_guard<std::mutex> lock(line.s.mu); before = line.s.requests_to[1]; line.s.holding[1][4] = 444; }
        REQUIRE(wait_for([] { return tagv("r4") == 444; }));
        sleep_ms(700);
        {
            std::lock_guard<std::mutex> lock(line.s.mu);
            CHECK(line.s.requests_to[1] - before >= 12);          // (rounds of 6 single requests and one timeout for unit 2, then up to one more listening for its late answer)
        }
        CHECK(tagv("online") == 1);
        CHECK(tagv("u0") == -1);
        // unit 2 is switched on: it is asked once a round meanwhile, and read as soon as it answers
        line.s.unit2_off = false;
        CHECK(wait_for([] { for(int i = 0; i < 6; i++) if(tagv(("u" + std::to_string(i)).c_str()) != 80 + i) return false; return true; }, 3000));
        CHECK(line.s.longest == 1);                               // never more than one register in a request
    }
}

// A line whose driver is in the registry write_tag and comm_watch ask (drivers()), with "a" on unit 1 and "b" on unit 2
// (b_only: "b" is a "wo" row - unit 2 is only written, never read; the tags get their drivers as Project::load gives them;
// with_hb: "hb" is a "wo" row on unit 2 too, written as the heartbeat writes - straight to the driver, no write_route)
struct TwoUnits {
    Runtime& rt;
    FakeLine line;
    Tag* a;
    Tag* b;
    Tag* hb = nullptr;
    bool b_only;
    bool marked;
    TwoUnits(Runtime& r, bool ascii, bool b_write_only = false, bool with_hb = false) : rt(r), line(ascii), b_only(b_write_only), marked(b_write_only || with_hb)
    {
        {
            std::lock_guard<std::mutex> lock(line.s.mu);
            line.s.holding[1][0] = 3;
            line.s.holding[2][0] = 9;
        }
        rt.tag("online", TagType::Bool);
        a = rt.tag("a", TagType::Int);
        b = rt.tag("b", TagType::Int);
        a->set_device_driver("line");
        b->set_device_driver("line");
        if(with_hb) hb = rt.tag("hb", TagType::Int);
        json cfg = line_cfg(ascii ? "modbus_ascii" : "modbus_rtu", line.port(),
                            json::parse(R"([ { "tag": "a", "area": "holding", "addr": 0 }, { "tag": "b", "area": "holding", "addr": 0, "unit_id": 2 } ])"));
        cfg["name"] = "line";
        cfg["timeout_ms"] = 500;                             // (a loaded machine: an answer late by 150 ms is no silent unit)
        if(b_only) cfg["map"][1]["access"] = "wo";
        if(with_hb) cfg["map"].push_back(json::parse(R"({ "tag": "hb", "area": "holding", "addr": 1, "unit_id": 2, "access": "wo" })"));
        json arr = json::array({ cfg });
        if(marked) mark_device_drivers(&arr);
        static const bool builtins = (drivers().register_builtins(), true);
        (void)builtins;
        REQUIRE(drivers().load(&arr) == 1);
        comm_watch_configure(nullptr);
        REQUIRE(wait_for([&] { return tagv("a") == 3 && (b_only || tagv("b") == 9); }, 8000));
        REQUIRE(rt.wait_writable());
    }
    ~TwoUnits() { drivers().stop_all(); if(marked) mark_device_drivers(nullptr); write_notices_clear(); }
    uint16_t held(int unit, int addr = 0) { std::lock_guard<std::mutex> lock(line.s.mu); return line.s.holding[static_cast<size_t>(unit)][static_cast<size_t>(addr)]; }
    hml::WriteResult write(Tag* t, double v) { return write_tag(*t, WriteInput::exact(Value::number(v)), { WriteFrom::Action }); }
    std::string badge() { comm_watch_poll(millis()); return comm_watch_text(); }
};

// (#483: a write to the unit is sent and told "Not sent (no answer)" - up to 0.11.0 it was refused before it went out)
TEST_CASE("modbus_rtu / modbus_ascii: a unit that does not answer while the others do - its tags have no value, a write to it is told \"no answer\", the badge names the unit (review of #473, Q2-2)" * doctest::test_suite("safety"))
{
    for(const bool ascii : { false, true }) {
        CAPTURE(ascii);
        Runtime rt;
        TwoUnits t(rt, ascii);
        CHECK(t.write(t.b, 5).ok());
        REQUIRE(wait_for([&] { return t.held(2) == 5; }));

        // unit 2 is switched off: its tag has no value - greyed, "No value", alarms on it not checked - the other's has
        t.line.s.unit2_off = true;
        REQUIRE(wait_for([&] { return t.b->device_refused(); }));
        CHECK_FALSE(t.a->device_refused());
        const std::string text = t.badge();
        CHECK(tag_no_value(*t.b));
        CHECK_FALSE(tag_no_value(*t.a));
        CHECK(text.find("line unit 2: no answer") != std::string::npos);
        CHECK(text.find("No value: b") != std::string::npos);
        CHECK(tagv("online") == 1);                          // (the line is there: unit 1 answers)

        // a write to it goes out, gets no answer and is told so; the tag does not show it; the other unit is written
        write_notices_clear();
        CHECK(t.write(t.b, 10).ok());
        auto no_answer = [&] {
            for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == "b" && n.why == WriteProblem::NoAnswer) return true;
            return false;
        };
        REQUIRE(wait_for(no_answer, 4000));                  // "Not sent: b (no answer)"
        CHECK(tagv("b") != 10);
        CHECK(t.b->device_refused());
        CHECK(tagv("online") == 1);                          // (the line stays: unit 1 answers)
        CHECK(t.write(t.a, 4).ok());
        REQUIRE(wait_for([&] { return t.held(1) == 4; }));
        CHECK(t.held(2) == 5);

        // it answers again (another station changed it meanwhile): its value is read, and it is written again
        { std::lock_guard<std::mutex> lock(t.line.s.mu); t.line.s.holding[2][0] = 1; }
        t.line.s.unit2_off = false;
        REQUIRE(wait_for([&] { return !t.b->device_refused() && tagv("b") == 1; }));
        const std::string after = t.badge();
        CHECK_FALSE(tag_no_value(*t.b));
        CHECK(after.find("unit 2") == std::string::npos);
        CHECK(after.find("No value") == std::string::npos);
        CHECK(t.write(t.b, 10).ok());
        CHECK(wait_for([&] { return t.held(2) == 10; }));
    }
}

TEST_CASE("modbus_rtu: a write that got no answer does not leave the tag showing the value - no value until the unit answers a read (review of #473, Q2-2)" * doctest::test_suite("safety"))
{
    Runtime rt;
    TwoUnits t(rt, false);
    t.line.s.unit2_off_at_write = true;                     // the unit goes off as the write comes: it never answers it
    CHECK(t.write(t.b, 10).ok());                           // (it answered until now: the write goes out)
    REQUIRE(wait_for([&] { return t.b->device_refused(); }));
    CHECK(t.held(2) == 9);
    // (the next read gets no answer either: that marks the unit - a write alone does not, review of #475 Q3-1)
    CHECK(wait_for([&] { return t.badge().find("line unit 2: no answer") != std::string::npos; }));
    CHECK(tag_no_value(*t.b));                              // (10 is not shown as the unit's value)
    t.line.s.unit2_off = false;
    REQUIRE(wait_for([&] { return !t.b->device_refused() && tagv("b") == 9; }));    // what the unit holds
    t.badge();
    CHECK_FALSE(tag_no_value(*t.b));
}

// A unit with only "wo" rows is never read: a write it did not answer marked it "not answering" and nothing brought it
// back - every later write was refused until a restart, the OFF of a held jog among them (review of #475, Q3-1). And the
// tag it only writes stayed "No value" for good, its alarms not checked (Q3-2). Only a read marks a unit; an answer to a
// write is the unit answering.
TEST_CASE("modbus_rtu / modbus_ascii: a unit that is only written - a write it does not answer is said for itself; the unit is written again as soon as it answers (review of #475, Q3-1, Q3-2)" * doctest::test_suite("safety"))
{
    for(const bool ascii : { false, true }) {
        CAPTURE(ascii);
        Runtime rt;
        TwoUnits t(rt, ascii, true);
        CHECK_FALSE(t.b->read_by("line"));
        CHECK(t.a->read_by("line"));
        CHECK(t.write(t.b, 5).ok());
        REQUIRE(wait_for([&] { return t.held(2) == 5; }));

        t.line.s.unit2_off_at_write = true;                 // the unit goes off as the write comes: it never answers it
        CHECK(t.write(t.b, 10).ok());
        auto no_answer = [&] {
            for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == "b" && n.why == WriteProblem::NoAnswer) return true;
            return false;
        };
        REQUIRE(wait_for(no_answer, 4000));                 // "Not sent: b (no answer)"
        CHECK(t.held(2) == 5);
        CHECK_FALSE(t.b->device_refused());                 // (nothing reads it: it keeps what it was given, not "No value")
        CHECK_FALSE(tag_no_value(*t.b));
        CHECK(t.badge().find("unit 2") == std::string::npos);
        CHECK(tagv("b") == 10);

        // still off: the next write goes out (as in 0.10.0) and gets no answer again - it is not refused before
        t.line.s.unit2_off = true;
        CHECK(t.write(t.b, 11).ok());
        // on again: written
        t.line.s.unit2_off = false;
        const hml::WriteResult r = t.write(t.b, 12);
        MESSAGE(r.why);
        CHECK(r.ok());
        CHECK(wait_for([&] { return t.held(2) == 12; }, 4000));
        CHECK(t.write(t.b, 13).ok());
        CHECK(wait_for([&] { return t.held(2) == 13; }, 4000));
        CHECK_FALSE(t.b->device_refused());
    }
}

// A unit that answers writes but not reads (a read block it does not have, a gateway answering 0x0B to reads) and is
// written all the time - the heartbeat, a script: an answered write said "answers again" and the next read "does not
// answer", every cycle - two lines of the system log a cycle that the repeat folding could not fold, the badge never named
// the unit and writes to it passed again (review of #478, Q4-1). A unit is marked and cleared by its reads only: said
// once, stays marked; the heartbeat goes on. (#483: a write to it is sent - and arrives here, the unit answers writes;
// up to 0.11.0 it was refused while the unit was marked.)
namespace {
std::mutex g_unit_said_mu;
int g_unit_silent_said = 0, g_unit_again_said = 0;
}

TEST_CASE("modbus_rtu / modbus_ascii: a unit that answers writes but not reads stays \"not answering\" - said once, the badge names it (review of #478, Q4-1)" * doctest::test_suite("safety"))
{
    for(const bool ascii : { false, true }) {
        CAPTURE(ascii);
        Runtime rt;
        TwoUnits t(rt, ascii, false, true);
        { std::lock_guard<std::mutex> l(g_unit_said_mu); g_unit_silent_said = g_unit_again_said = 0; }
        set_log_sink([](LogLevel, const std::string& m) {
            std::lock_guard<std::mutex> l(g_unit_said_mu);
            if(m.find(": unit 2 does not answer") != std::string::npos) g_unit_silent_said++;     // (FlowDriver's line)
            if(m.find(": unit 2 answers again") != std::string::npos) g_unit_again_said++;
        });
        struct NoSink { ~NoSink() { set_log_sink(nullptr); } } no_sink;
        auto said = [](const int& n) { std::lock_guard<std::mutex> l(g_unit_said_mu); return n; };

        // the heartbeat: a new number every 50 ms, straight to the driver as the driver heartbeat writes it
        int beat = 0;
        uint32_t last_beat = 0;
        auto beat_on = [&] { if(millis() - last_beat >= 50) { last_beat = millis(); t.hb->set_number(++beat, nullptr); } };
        t.line.s.unit2_reads_off = true;
        REQUIRE(wait_for([&] { beat_on(); return t.b->device_refused(); }));
        // several cycles (a read of unit 2 waits 500 ms) with the heartbeat answered all the time
        const uint32_t t0 = millis();
        wait_for([&] { beat_on(); return millis() - t0 > 2500; }, 4000);
        CHECK(t.held(2, 1) > 0);                              // (the heartbeat arrived: writes are answered)
        CHECK(said(g_unit_silent_said) == 1);                 // (said once - it said it every cycle)
        CHECK(said(g_unit_again_said) == 0);
        CHECK(t.b->device_refused());
        CHECK(t.badge().find("line unit 2: no answer") != std::string::npos);
        CHECK(tag_no_value(*t.b));
        CHECK(t.write(t.b, 10).ok());                         // (#483: sent - it arrives, the unit answers writes)
        CHECK(wait_for([&] { return t.held(2) == 10; }));
        CHECK(t.b->device_refused());                         // (still marked: only a read clears it)

        // it answers reads again: said once, its value is read, it is written again
        t.line.s.unit2_reads_off = false;
        // (the read un-greys the tag in read(); "answers again" is said just after it, when read() returned: wait for both)
        REQUIRE(wait_for([&] { beat_on(); return !t.b->device_refused() && said(g_unit_again_said) >= 1; }));
        CHECK(said(g_unit_again_said) == 1);
        CHECK(said(g_unit_silent_said) == 1);
        CHECK(tagv("b") == 10);                               // (what it holds: the write above)
        CHECK(t.write(t.b, 11).ok());
        CHECK(wait_for([&] { return t.held(2) == 11; }));
    }
}

namespace {
// A PLC driver that only reports what became of a write (Driver::write_done), as every driver's thread does
class AnswerPlc final : public Driver {
public:
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    void done(Tag& t, double v, WriteResult r) { write_done(t, Value::number(v), r); }
};
} // namespace

TEST_CASE("drivers: a write without an answer marks no tag \"No value\" - a tag the driver reads never showed the value written (#483; it did up to 0.11.0, review of #473 Q2-2)" * doctest::test_suite("safety"))
{
    Runtime rt;
    AnswerPlc plc;
    plc.set_name("plc");
    Tag* fed = rt.tag("fed", TagType::Int);
    Tag* only = rt.tag("only", TagType::Int);
    fed->set_device_driver("plc");
    only->set_device({ "plc", true, false });               // (a "wo" row: nothing reads it back)
    fed->set_number(10, nullptr);
    only->set_number(10, nullptr);
    tags().dispatch(false);                                 // (handed to the drivers: a value read now is taken)
    plc.done(*fed, 10, Driver::WriteResult::Sent);
    CHECK_FALSE(fed->device_refused());
    plc.done(*fed, 10, Driver::WriteResult::Refused);       // (the device answered: its next read shows what it holds)
    CHECK_FALSE(fed->device_refused());
    plc.done(*fed, 10, Driver::WriteResult::NoAnswer);
    plc.done(*only, 10, Driver::WriteResult::NoAnswer);
    CHECK_FALSE(fed->device_refused());                     // (#483: the tag shows what was read - nothing to take back)
    CHECK_FALSE(only->device_refused());
    CHECK(only->get_number() == 10);
    fed->set_number_from_device(7, &plc);                   // read again
    CHECK_FALSE(fed->device_refused());
    CHECK(fed->get_number() == 7);
    write_notices_clear();
}

// The tags' devices as Project::load gives them: a "wo" tag's device is the PLC that writes it (it is greyed while that PLC
// is away) - yet that PLC does not READ it: a write it got no answer to left it "No value" for good (review of #475, Q3-2)
TEST_CASE("drivers: a write without an answer marks no tag - not one the driver reads, not one it only writes (\"wo\"), not one of another driver (#483; review of #475, Q3-2)" * doctest::test_suite("safety"))
{
    Runtime rt;
    AnswerPlc plc;
    plc.set_name("plc");
    Tag* fed = rt.tag("fed", TagType::Int);
    Tag* only = rt.tag("only", TagType::Int);
    Tag* theirs = rt.tag("theirs", TagType::Int);
    const json arr = json::parse(R"([
        { "type": "modbus_tcp", "name": "plc", "map": [ { "tag": "fed", "addr": 1 }, { "tag": "only", "addr": 2, "access": "wo" } ] },
        { "type": "modbus_tcp", "name": "other", "map": [ { "tag": "theirs", "addr": 3, "access": "ro" } ] } ])");
    struct Clean { ~Clean() { mark_device_drivers(nullptr); write_notices_clear(); } } clean;
    mark_device_drivers(&arr);
    CHECK(only->device_driver() == "plc");                  // (greyed while plc is away - as before)
    CHECK(only->write_driver() == "plc");
    CHECK(theirs->device_driver() == "other");
    CHECK(fed->read_by("plc"));
    CHECK_FALSE(only->read_by("plc"));
    CHECK_FALSE(theirs->read_by("plc"));
    CHECK(theirs->read_by("other"));
    for(Tag* t : { fed, only, theirs }) t->set_number(10, nullptr);
    tags().dispatch(false);
    for(Tag* t : { fed, only, theirs }) plc.done(*t, 10, Driver::WriteResult::NoAnswer);
    CHECK_FALSE(fed->device_refused());                     // (#483: no "No value" mark after a write)
    CHECK_FALSE(only->device_refused());
    CHECK_FALSE(theirs->device_refused());
    CHECK(only->get_number() == 10);
    bool said = false;
    for(const WriteNotice& n : write_notices(millis(), 60000)) said = said || (n.tag == "only" && n.why == WriteProblem::NoAnswer);
    CHECK(said);                                            // (its sign: "Not sent: only (no answer)")
}

namespace {
std::mutex g_cls_mu;
std::vector<std::string> g_cls_log;
int cls_count(const std::string& part)
{
    std::lock_guard<std::mutex> l(g_cls_mu);
    return static_cast<int>(std::count_if(g_cls_log.begin(), g_cls_log.end(), [&](const std::string& m) { return m.find(part) != std::string::npos; }));
}
} // namespace

// #483: what each answer on a serial line is to the common connection flow (FlowDriver, shared_line), through the real
// codec (RTU and ASCII frames through the fake gateway): no answer, a damaged frame, an answer from another unit or to
// another function are the unit's NoAnswer - its rows greyed, the badge names it, the others read on, the line stays;
// an exception refuses the item, 0x0B the unit (no re-init); a round in which no unit answers is a timeout of the whole
// line - it is opened again; the stream failing is a broken line - opened again too.
TEST_CASE("modbus_rtu / modbus_ascii: the flow's classification - a unit's timeout, a bad checksum, another unit, another function, an exception, a quiet line, a stream error (#483)" * doctest::test_suite("safety"))
{
    for(const bool ascii : { false, true }) {
        CAPTURE(ascii);
        Runtime rt;
        FakeLine line(ascii);
        { std::lock_guard<std::mutex> l(g_cls_mu); g_cls_log.clear(); }
        set_log_sink([](LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(g_cls_mu); g_cls_log.push_back(m); });
        struct NoSink { ~NoSink() { set_log_sink(nullptr); } } no_sink;
        { std::lock_guard<std::mutex> lock(line.s.mu); line.s.holding[1][0] = 3; line.s.holding[2][0] = 9; line.s.holding[2][1] = 10; }
        rt.tag("online", TagType::Bool);
        Tag* a = rt.tag("a", TagType::Int);
        Tag* b = rt.tag("b", TagType::Int);
        Tag* b2 = rt.tag("b2", TagType::Int);
        json cfg = line_cfg(ascii ? "modbus_ascii" : "modbus_rtu", line.port(),
                            json::parse(R"([ { "tag": "a", "area": "holding", "addr": 0 }, { "tag": "b", "area": "holding", "addr": 0, "unit_id": 2 },
                                             { "tag": "b2", "area": "holding", "addr": 1, "unit_id": 2 } ])"));
        cfg["reconnect_ms"] = 100;
        REQUIRE(start(rt, cfg) == 1);
        Driver* d = rt.drivers.all().at(0);
        REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("a") == 3 && tagv("b") == 9 && tagv("b2") == 10; }));
        CHECK(line.s.connections == 1);

        // the unit's NoAnswer: a timeout, a bad checksum, an answer from unit 3, an answer to another function
        int silent_said = 0;
        for(int how = 0; how < 4; how++) {
            CAPTURE(how);
            if(how == 0) line.s.unit2_off = true;
            else line.s.spoil2 = how;
            REQUIRE(wait_for([&] { return b->device_refused() && b2->device_refused(); }));
            CHECK(d->not_answering() == std::vector<std::string>{ "unit 2" });
            CHECK(cls_count("unit 2 does not answer") == silent_said + 1);
            silent_said = cls_count("unit 2 does not answer");
            int before;
            { std::lock_guard<std::mutex> lock(line.s.mu); line.s.holding[1][0] = static_cast<uint16_t>(30 + how); before = line.s.requests_to[2]; }
            REQUIRE(wait_for([&] { return tagv("a") == 30 + how; }));     // (unit 1 is read on)
            sleep_ms(200);
            {
                std::lock_guard<std::mutex> lock(line.s.mu);
                CHECK(line.s.requests_to[2] - before <= line.s.requests_to[1]);    // (asked once a round, not once a row)
            }
            CHECK(tagv("online") == 1);
            CHECK_FALSE(a->device_refused());
            line.s.unit2_off = false;
            line.s.spoil2 = 0;
            REQUIRE(wait_for([&] { return !b->device_refused() && !b2->device_refused(); }));
            CHECK(d->not_answering().empty());
        }
        CHECK(cls_count("unit 2 answers again") == 4);
        CHECK(line.s.connections == 1);
        CHECK(cls_count("communication error") == 0);

        // an exception: the item refused, not the unit; 0x0B: the unit (the line stays)
        line.s.unit2_exception = 2;
        REQUIRE(wait_for([&] { return b->device_refused() && b2->device_refused(); }));
        CHECK(d->not_answering().empty());
        CHECK(cls_count("the unit refuses: illegal data address (2)") == 2);
        line.s.unit2_exception = 0x0B;
        REQUIRE(wait_for([&] { return d->not_answering() == std::vector<std::string>{ "unit 2" }; }));
        CHECK(cls_count("unit 2 does not answer") == silent_said + 1);
        CHECK(tagv("online") == 1);
        line.s.unit2_exception = 0;
        REQUIRE(wait_for([&] { return !b->device_refused() && !b2->device_refused() && d->not_answering().empty(); }));
        CHECK(line.s.connections == 1);
        CHECK(cls_count("communication error") == 0);

        // a quiet line: a round in which no unit answers is a timeout of the line - opened again (a new connection here)
        line.s.mute = true;
        REQUIRE(wait_for([&] { return cls_count("communication error (reading: no unit answers), reconnecting") == 1; }));
        REQUIRE(wait_for([&] { return tagv("online") == 0; }));
        REQUIRE(wait_for([&] { return line.s.connections >= 2; }));
        { std::lock_guard<std::mutex> lock(line.s.mu); line.s.holding[1][0] = 77; }
        line.s.mute = false;
        REQUIRE(wait_for([&] { return tagv("online") == 1 && tagv("a") == 77; }));
        REQUIRE(wait_for([&] { return d->not_answering().empty(); }));

        // the stream fails: a broken line - opened again
        const int conns = line.s.connections;
        const int errors = cls_count("communication error");
        { std::lock_guard<std::mutex> lock(line.s.mu); line.s.holding[1][0] = 78; }
        line.s.kick = true;
        REQUIRE(wait_for([&] { return cls_count("communication error") == errors + 1; }));
        REQUIRE(wait_for([&] { return line.s.connections > conns && tagv("online") == 1 && tagv("a") == 78; }));
        rt.drivers.stop_all();
    }
}

TEST_CASE("modbus_rtu / modbus_ascii: configuration")
{
    Runtime rt;
    rt.tag("x", TagType::Int);
    json map = json::parse(R"([{ "tag": "x", "area": "holding", "addr": 0 }])");
    // neither a serial device nor a host
    json none = json{ { "type", "modbus_rtu" }, { "map", map } };
    CHECK(start(rt, none) == 0);
    json no_map = json{ { "type", "modbus_ascii" }, { "device", "/dev/null" } };
    CHECK(start(rt, no_map) == 0);
    // a device that is not there: the driver starts, stays offline and stops promptly
    rt.tag("online", TagType::Bool, 1);
    json gone = json{ { "type", "modbus_rtu" }, { "device", "/dev/hml-no-such-port" }, { "status_tag", "online" }, { "map", map } };
    REQUIRE(start(rt, gone) == 1);
    CHECK(wait_for([] { return tagv("online") == 0; }));
    uint32_t t0 = millis();
    rt.drivers.stop_all();
    CHECK(millis() - t0 < 1500);
}

#ifndef _WIN32
// The serial port code itself, on a pseudo terminal: the test plays the slave on the master side.
TEST_CASE("modbus_rtu over a (pseudo) serial port")
{
    Runtime rt;
    int master = -1, slave = -1;
    char name[128] = {};
    REQUIRE(openpty(&master, &slave, name, nullptr, nullptr) == 0);
    fcntl(master, F_SETFL, fcntl(master, F_GETFL, 0) | O_NONBLOCK);

    Slaves s;
    s.holding[1][0] = 321;
    std::atomic<bool> running{ true };
    std::thread line([&] {
        std::string buf;
        while(running) {
            fd_set rd;
            FD_ZERO(&rd);
            FD_SET(master, &rd);
            timeval tv{ 0, 20000 };
            if(select(master + 1, &rd, nullptr, nullptr, &tv) <= 0) continue;
            char in[256];
            ssize_t n = read(master, in, sizeof(in));
            if(n <= 0) continue;
            std::string out = s.feed(false, buf, in, static_cast<int>(n));
            if(!out.empty()) { ssize_t w = write(master, out.data(), out.size()); (void)w; }
        }
    });

    rt.tag("online", TagType::Bool);
    rt.tag("v", TagType::Int);
    json cfg = json{ { "type", "modbus_rtu" }, { "device", name }, { "baud", 19200 }, { "parity", "even" }, { "poll_ms", 20 }, { "timeout_ms", 200 },
                     { "status_tag", "online" }, { "map", json::parse(R"([{ "tag": "v", "area": "holding", "addr": 0 }])") } };
    REQUIRE(start(rt, cfg) == 1);
    CHECK(wait_for([] { return tagv("online") == 1 && tagv("v") == 321; }));
    REQUIRE(rt.wait_writable());
    tags().find("v")->set_number(654, nullptr);
    CHECK(wait_for([&] { std::lock_guard<std::mutex> lock(s.mu); return s.holding[1][0] == 654; }));

    rt.drivers.stop_all();
    running = false;
    line.join();
    close(master);
    close(slave);
}
#endif
