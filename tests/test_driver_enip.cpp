// EtherNet/IP (CIP, Logix / Omron NJ tags by name) client: messages and tag names byte by byte
// (enip.hpp), and the driver end to end against an in-process fake PLC. Grouped by ISO/IEC 25010
// characteristic. The fake PLC is written from the same descriptions as the driver:
// tools/enip_check.py checks the driver against another implementation (the Logix simulator of cpppo).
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
#include "enip.hpp"
#include "lvgl_fixture.hpp"
#include "write_tag.hpp"
#include "reconnect_read_first.hpp"
#include "refused_release.hpp"
#include "util.hpp"
#include "write_watch.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace hml;
using hmltest::Runtime;

namespace {

using Bytes = std::vector<uint8_t>;

int64_t now_us()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
void put16(Bytes& b, uint32_t v) { b.push_back(static_cast<uint8_t>(v)); b.push_back(static_cast<uint8_t>(v >> 8)); }
void put32(Bytes& b, uint32_t v) { put16(b, v & 0xFFFF); put16(b, v >> 16); }
uint16_t get16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t get32(const uint8_t* p) { return static_cast<uint32_t>(get16(p)) | (static_cast<uint32_t>(get16(p + 2)) << 16); }
Bytes le(uint64_t v, int n) { Bytes b; for(int k = 0; k < n; k++) b.push_back(static_cast<uint8_t>(v >> (8 * k))); return b; }
Bytes f32(float f) { uint32_t u; std::memcpy(&u, &f, 4); return le(u, 4); }
Bytes f64(double d) { uint64_t u; std::memcpy(&u, &d, 8); return le(u, 8); }
Bytes logix_string(const std::string& s)
{
    Bytes b(88, 0);
    const Bytes n = le(s.size(), 4);
    std::copy(n.begin(), n.end(), b.begin());
    std::memcpy(b.data() + 4, s.data(), std::min<size_t>(s.size(), 82));
    return b;
}
std::string lower(std::string s) { for(char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }

// ---------------------------------------------------------------- fake PLC

struct FTag {
    uint16_t type = kCipDint, handle = 0;
    int size = 4;                        // bytes of an element; 0 = a CIP STRING (its bytes as they are)
    std::vector<uint32_t> dims;          // empty: not an array
    Bytes data;
    uint8_t refuse = 0;                  // answer every access with this status
    uint32_t elements() const { uint32_t n = 1; for(uint32_t d : dims) n *= d; return n; }
};

// A Logix controller behind a backplane (or an Omron NJ without one): EtherNet/IP encapsulation,
// sessions, the UCMM with Unconnected Send, the Message Router with the Multiple Service Packet,
// Read Tag, Write Tag and Read Modify Write on tags by name.
class FakeEnipPlc {
public:
    FakeEnipPlc()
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
    ~FakeEnipPlc()
    {
        running_ = false;
        if(thread_.joinable()) thread_.join();
        close_sock(listen_);
    }
    uint16_t port() const { return port_; }

    // ---- the tags (guarded by mutex): the name in lower case ("line.speed", "program:main.count")
    std::mutex mutex;
    std::map<std::string, FTag> tags;
    FTag& add(const std::string& name, uint16_t type, std::vector<uint32_t> dims = {}, uint16_t handle = 0)
    {
        FTag t;
        t.type = type; t.handle = handle; t.dims = std::move(dims);
        t.size = enip_type_size(EnipType{ type, handle });
        t.data.assign(static_cast<size_t>(t.size) * t.elements(), 0);
        return tags[lower(name)] = t;
    }
    FTag& tag(const std::string& name) { return tags.at(lower(name)); }
    void set(const std::string& name, const Bytes& b, uint32_t element = 0) { FTag& t = tag(name); std::copy(b.begin(), b.end(), t.data.begin() + static_cast<std::ptrdiff_t>(element * static_cast<uint32_t>(t.size))); }
    Bytes get(const std::string& name, uint32_t element = 0) { FTag& t = tag(name); return Bytes(t.data.begin() + static_cast<std::ptrdiff_t>(element * static_cast<uint32_t>(t.size)), t.data.begin() + static_cast<std::ptrdiff_t>((element + 1) * static_cast<uint32_t>(t.size))); }

    // ---- what it does
    Bytes route{ 0x01, 0x00 };                      // the route it is reached through (empty: messages come straight)
    std::atomic<bool> direct_ok{ true };            // takes a message without an Unconnected Send
    std::atomic<bool> multiple{ true };             // knows the Multiple Service Packet
    std::atomic<bool> rmw{ true };                  // knows Read Modify Write
    std::atomic<bool> deaf{ false };                // says nothing to RegisterSession
    std::atomic<uint32_t> refuse_register{ 0 };     // answer RegisterSession with this encapsulation status
    std::atomic<uint8_t> refuse_all{ 0 };           // answer every message with this CIP status (in the reply of the Message Router)
    std::atomic<uint32_t> encap_status{ 0 };        // answer every SendRRData with this encapsulation status
    // replace the answer to a SendRRData (to send something broken); empty = normal answer.
    // { 0xEE }: close the connection, { 0xAA }: say nothing, else the bytes as they are
    std::function<Bytes(const Bytes& request, const Bytes& cip)> override_answer;

    std::atomic<int> connections{ 0 }, sessions{ 0 }, messages{ 0 }, reads{ 0 }, writes{ 0 }, rmws{ 0 }, multiples{ 0 }, routed{ 0 };
    std::vector<std::string> wrote;                 // the tags of the Write Tags in the order they came (guarded by mutex)
    std::atomic<int> too_long{ 0 };                 // CIP messages or replies above 504 bytes
    std::atomic<int64_t> cycle_start_us{ 0 };       // when the first read came in since this was 0
    std::vector<Bytes> frames;                      // every CIP message seen (unwrapped), guarded by mutex
    std::vector<Bytes> routes;                      // the route of every Unconnected Send (guarded by mutex)
    std::map<std::string, int> read_count;          // Read Tags per tag (guarded by mutex)

    // the reply to a SendRRData: header, CPF with the CIP reply
    static Bytes rr_reply(uint32_t session, const Bytes& ctx, const Bytes& cip, uint32_t status = 0)
    {
        Bytes b;
        put16(b, 0x6F); put16(b, 16 + static_cast<uint32_t>(cip.size())); put32(b, session); put32(b, status);
        b.insert(b.end(), ctx.begin(), ctx.end());
        put32(b, 0);
        put32(b, 0); put16(b, 0); put16(b, 2); put16(b, 0); put16(b, 0); put16(b, 0xB2); put16(b, static_cast<uint32_t>(cip.size()));
        b.insert(b.end(), cip.begin(), cip.end());
        return b;
    }
    static Bytes reply(uint8_t service, uint8_t status, const Bytes& data = {}, std::vector<uint16_t> ext = {})
    {
        Bytes b{ static_cast<uint8_t>(service | 0x80), 0x00, status, static_cast<uint8_t>(ext.size()) };
        for(uint16_t e : ext) put16(b, e);
        b.insert(b.end(), data.begin(), data.end());
        return b;
    }
    uint32_t session() const { return session_; }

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
    static bool send_raw(sock_t c, const Bytes& b)
    {
#ifdef MSG_NOSIGNAL
        const int flags = MSG_NOSIGNAL;                // (a closed client is an error here, not a SIGPIPE)
#else
        const int flags = 0;
#endif
        return send(c, reinterpret_cast<const char*>(b.data()), static_cast<int>(b.size()), flags) == static_cast<int>(b.size());
    }
    void run()
    {
        while(running_) {
            if(!wait_readable(listen_, 20)) continue;
            sock_t c = accept(listen_, nullptr, nullptr);
            if(c == kBadSock) continue;
            connections++;
            session_ = 0;
            serve(c);
            close_sock(c);
        }
    }
    void serve(sock_t c)
    {
        while(running_) {
            if(!wait_readable(c, 20)) continue;
            uint8_t h[24];
            if(!recv_all(c, h, 24)) return;
            const uint16_t command = get16(h), len = get16(h + 2);
            if(len > 2000) return;
            Bytes body(len);
            if(len && !recv_all(c, body.data(), len)) return;
            const Bytes ctx(h + 12, h + 20);
            if(command == 0x65) {                               // RegisterSession
                if(deaf) continue;
                Bytes b;
                const uint32_t st = refuse_register;
                session_ = st ? 0 : 0x10000000u + static_cast<uint32_t>(connections.load());
                if(!st) sessions++;
                put16(b, 0x65); put16(b, 4); put32(b, session_); put32(b, st);
                b.insert(b.end(), ctx.begin(), ctx.end());
                put32(b, 0); put16(b, 1); put16(b, 0);
                if(!send_raw(c, b)) return;
                continue;
            }
            if(command == 0x66) return;                         // UnRegisterSession
            if(command != 0x6F || get32(h + 4) != session_ || session_ == 0) {
                Bytes b(h, h + 24);
                b[8] = 0x64; b[2] = b[3] = 0;                   // invalid session handle
                send_raw(c, b);
                return;
            }
            // the CPF: interface, timeout, count, null address, unconnected data
            if(len < 16 || get16(body.data() + 6) != 2 || get16(body.data() + 12) != 0xB2) return;
            const Bytes msg(body.begin() + 16, body.begin() + 16 + get16(body.data() + 14));
            messages++;
            Bytes cip, ans;
            bool route_ok = true;
            if(msg.size() >= 2 && msg[0] == 0x52 && msg.size() >= 12) {               // Unconnected Send
                routed++;
                const size_t n = get16(msg.data() + 8);
                if(10 + n + (n % 2) + 2 > msg.size()) return;
                cip.assign(msg.begin() + 10, msg.begin() + 10 + static_cast<std::ptrdiff_t>(n));
                const size_t at = 10 + n + (n % 2);
                const size_t words = msg[at];
                const Bytes r(msg.begin() + static_cast<std::ptrdiff_t>(at + 2), msg.end());
                if(r.size() != words * 2) return;
                { std::lock_guard<std::mutex> g(mutex); routes.push_back(r); route_ok = r == route; }
            }
            else { cip = msg; route_ok = route.empty() || direct_ok; }
            if(cip.size() > 504) too_long++;
            {
                std::lock_guard<std::mutex> g(mutex);
                frames.push_back(cip);
                if(override_answer) ans = override_answer(Bytes(h, h + 24), cip);
            }
            if(ans.size() == 1 && ans[0] == 0xEE) return;
            if(ans.size() == 1 && ans[0] == 0xAA) continue;
            if(!ans.empty()) { if(!send_raw(c, ans)) return; continue; }
            if(encap_status) { Bytes b(h, h + 24); b[2] = b[3] = 0; const Bytes st = le(encap_status, 4); std::copy(st.begin(), st.end(), b.begin() + 8); if(!send_raw(c, b)) return; continue; }
            Bytes rep;
            if(!route_ok) rep = reply(0x52, 0x01, { 0x00 }, { 0x0312 });              // nothing at that slot
            else { std::lock_guard<std::mutex> g(mutex); rep = answer(cip); }
            if(rep.size() > 504) too_long++;
            if(!send_raw(c, rr_reply(session_, ctx, rep))) return;
        }
    }
    // the tag a request path names: its key and the element (the indices at the end)
    bool resolve(const uint8_t* p, size_t words_bytes, FTag*& tag, uint32_t& element, std::string& key)
    {
        key.clear();
        std::vector<uint32_t> idx;
        size_t i = 0;
        while(i < words_bytes) {
            if(p[i] == 0x91) {
                if(i + 2 > words_bytes) return false;
                const size_t n = p[i + 1];
                if(i + 2 + n > words_bytes) return false;
                if(!idx.empty()) {                              // indices before a member belong to the key
                    key += "[";
                    for(size_t k = 0; k < idx.size(); k++) key += (k ? "," : "") + std::to_string(idx[k]);
                    key += "]";
                    idx.clear();
                }
                if(!key.empty()) key += ".";
                key += lower(std::string(p + i + 2, p + i + 2 + n));
                i += 2 + n + (n % 2);
            }
            else if(p[i] == 0x28 && i + 2 <= words_bytes) { idx.push_back(p[i + 1]); i += 2; }
            else if(p[i] == 0x29 && i + 4 <= words_bytes) { idx.push_back(get16(p + i + 2)); i += 4; }
            else if(p[i] == 0x2A && i + 6 <= words_bytes) { idx.push_back(get32(p + i + 2)); i += 6; }
            else return false;
        }
        auto it = tags.find(key);
        if(it == tags.end()) return false;
        tag = &it->second;
        element = 0;
        if(idx.empty()) return true;
        if(idx.size() != tag->dims.size()) return false;
        for(size_t k = 0; k < idx.size(); k++) {
            if(idx[k] >= tag->dims[k]) { element = 0xFFFFFFFF; return true; }
            element = element * tag->dims[k] + idx[k];
        }
        return true;
    }
    Bytes answer(const Bytes& cip)
    {
        if(cip.size() < 2) return reply(0, 0x08);
        const uint8_t service = cip[0];
        const size_t path = static_cast<size_t>(cip[1]) * 2;
        if(2 + path > cip.size()) return reply(service, 0x04);
        if(service == 0x0A) {
            if(!multiple) return reply(service, 0x08);
            multiples++;
            if(path != 4 || cip[2] != 0x20 || cip[3] != 0x02) return reply(service, 0x05);
            const uint8_t* d = cip.data() + 6;
            const size_t dl = cip.size() - 6;
            if(dl < 2) return reply(service, 0x13);
            const size_t n = get16(d);
            if(2 + 2 * n > dl) return reply(service, 0x13);
            std::vector<Bytes> replies;
            bool failed = false;
            for(size_t k = 0; k < n; k++) {
                const size_t from = get16(d + 2 + 2 * k), to = k + 1 < n ? get16(d + 2 + 2 * (k + 1)) : dl;
                if(from > to || to > dl) return reply(service, 0x13);
                replies.push_back(answer(Bytes(d + from, d + to)));
                if(replies.back()[2] != 0) failed = true;
            }
            Bytes data;
            put16(data, static_cast<uint32_t>(n));
            size_t off = 2 + 2 * n;
            for(const Bytes& r : replies) { put16(data, static_cast<uint32_t>(off)); off += r.size(); }
            for(const Bytes& r : replies) data.insert(data.end(), r.begin(), r.end());
            return reply(service, failed ? 0x1E : 0x00, data);
        }
        if(refuse_all) return reply(service, refuse_all);
        FTag* t = nullptr;
        uint32_t element = 0;
        std::string key;
        const uint8_t* d = cip.data() + 2 + path;
        const size_t dl = cip.size() - 2 - path;
        if(service != 0x4C && service != 0x4D && service != 0x4E) return reply(service, 0x08);
        if(service == 0x4E && !rmw) return reply(service, 0x08);
        if(!resolve(cip.data() + 2, path, t, element, key)) return reply(service, 0x04, {}, { 0x0000 });
        if(t->refuse) return reply(service, t->refuse);
        if(element == 0xFFFFFFFF) return reply(service, 0xFF, {}, { 0x2105 });
        if(service == 0x4C) {
            reads++;
            read_count[key]++;
            if(cycle_start_us == 0) cycle_start_us = now_us();
            if(dl != 2) return reply(service, 0x13);
            const uint32_t count = get16(d);
            Bytes data;
            put16(data, t->type);
            if(t->type == kCipStruct) put16(data, t->handle);
            if(t->size == 0) { data.insert(data.end(), t->data.begin(), t->data.end()); return reply(service, 0, data); }
            if(count == 0 || element + count > t->elements()) return reply(service, 0xFF, {}, { 0x2105 });
            const size_t from = element * static_cast<size_t>(t->size);
            data.insert(data.end(), t->data.begin() + static_cast<std::ptrdiff_t>(from), t->data.begin() + static_cast<std::ptrdiff_t>(from + count * static_cast<size_t>(t->size)));
            return reply(service, 0, data);
        }
        if(service == 0x4D) {
            writes++;
            wrote.push_back(key);
            if(dl < 4) return reply(service, 0x13);
            const uint16_t type = get16(d);
            size_t at = 2;
            uint16_t handle = 0;
            if(type == kCipStruct) { if(dl < 6) return reply(service, 0x13); handle = get16(d + 2); at = 4; }
            if(type != t->type || (type == kCipStruct && handle != t->handle) || t->size == 0) return reply(service, 0xFF, {}, { 0x2107 });
            const uint32_t count = get16(d + at);
            at += 2;
            if(element + count > t->elements()) return reply(service, 0xFF, {}, { 0x2105 });
            const size_t want = count * static_cast<size_t>(t->size);
            if(dl - at < want) return reply(service, 0x13);
            if(dl - at > want) return reply(service, 0x15);
            std::copy(d + at, d + at + want, t->data.begin() + static_cast<std::ptrdiff_t>(element * static_cast<uint32_t>(t->size)));
            return reply(service, 0);
        }
        // Read Modify Write: mask size | OR | AND
        rmws++;
        if(dl < 2) return reply(service, 0x13);
        const size_t n = get16(d);
        if(n != static_cast<size_t>(t->size) || !enip_type_integer(EnipType{ t->type, 0 })) return reply(service, 0xFF, {}, { 0x2107 });
        if(dl != 2 + 2 * n) return reply(service, 0x13);
        uint8_t* v = t->data.data() + element * static_cast<uint32_t>(t->size);
        for(size_t k = 0; k < n; k++) v[k] = static_cast<uint8_t>((v[k] | d[2 + k]) & d[2 + n + k]);
        return reply(service, 0);
    }

    sock_t listen_ = kBadSock;
    uint16_t port_ = 0;
    std::atomic<bool> running_{ false };
    std::atomic<uint32_t> session_{ 0 };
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
std::string tags_str(const char* n) { return tags().find(n)->get().format(); }

json enip_cfg(const FakeEnipPlc& srv, const json& map)
{
    return json{ { "type", "enip" }, { "host", "127.0.0.1" }, { "port", srv.port() }, { "poll_ms", 20 }, { "timeout_ms", 400 },
                 { "status_tag", "online" }, { "map", map } };
}
int start(Runtime& rt, const json& cfg) { json arr = json::array({ cfg }); return rt.drivers.load(&arr); }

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

// what the runtime logs while this lives
std::mutex g_log_mutex;
std::vector<std::string> g_log;
void capture(LogLevel level, const std::string& msg)
{
    if(level == LogLevel::Info) return;
    std::lock_guard<std::mutex> l(g_log_mutex);
    g_log.push_back(msg);
}
struct LogCapture {
    LogCapture() { { std::lock_guard<std::mutex> l(g_log_mutex); g_log.clear(); } set_log_sink(capture); }
    ~LogCapture() { set_log_sink(nullptr); }
    int count(const std::string& part) const
    {
        std::lock_guard<std::mutex> l(g_log_mutex);
        int n = 0;
        for(const std::string& m : g_log) if(m.find(part) != std::string::npos) n++;
        return n;
    }
    bool has(const std::string& part) const { return count(part) > 0; }
    std::string all() const { std::lock_guard<std::mutex> l(g_log_mutex); std::string s; for(const auto& m : g_log) s += m + "\n"; return s; }
};

Bytes path_of(const char* text) { return enip_tag_path(*enip_parse_address(text)); }
Bytes cat(std::initializer_list<Bytes> parts) { Bytes b; for(const Bytes& p : parts) b.insert(b.end(), p.begin(), p.end()); return b; }
Bytes str(const char* s) { return Bytes(s, s + std::strlen(s)); }

} // namespace

// ================================================================ functional suitability: messages

TEST_CASE("enip: tag names as Studio 5000 and Sysmac Studio write them")
{
    auto a = enip_parse_address("Tank_Level");
    REQUIRE(a);
    REQUIRE(a->segments.size() == 1);
    CHECK(a->segments[0].name == "Tank_Level");
    CHECK(a->segments[0].index.empty());
    CHECK(a->bit == -1);
    a = enip_parse_address(" Program:Main.Count ");
    REQUIRE(a);
    REQUIRE(a->segments.size() == 2);
    CHECK(a->segments[0].name == "Program:Main");
    CHECK(a->segments[1].name == "Count");
    a = enip_parse_address("Line.Speed");
    REQUIRE(a);
    CHECK(a->segments.size() == 2);
    a = enip_parse_address("Values[3]");
    REQUIRE(a);
    CHECK(a->segments[0].index == std::vector<uint32_t>{ 3 });
    a = enip_parse_address("Grid[1,2]");
    REQUIRE(a);
    CHECK(a->segments[0].index == std::vector<uint32_t>{ 1, 2 });
    CHECK(enip_parse_address("Cube[1,2,3]"));
    a = enip_parse_address("Flags.5");
    REQUIRE(a);
    CHECK(a->segments.size() == 1);
    CHECK(a->bit == 5);
    CHECK(enip_parse_address("Big.63")->bit == 63);
    a = enip_parse_address("Lines[2].Motor.Speed");
    REQUIRE(a);
    CHECK(a->segments.size() == 3);
    CHECK(a->segments[0].index == std::vector<uint32_t>{ 2 });
    CHECK(enip_parse_address("Local:1:I.Data[0].3"));                    // an I/O tag, a bit of an element
    CHECK(enip_parse_address("_hidden"));
    CHECK(enip_parse_address("Values[4294967295]"));
    CHECK(enip_parse_address(std::string(kEnipMaxName, 'A')));

    CHECK(enip_format_address(*enip_parse_address(" Program:Main . Count ")) == "Program:Main.Count");
    CHECK(enip_format_address(*enip_parse_address("Grid[ 01 , 2 ]")) == "Grid[1,2]");
    CHECK(enip_format_address(*enip_parse_address("Flags.05")) == "Flags.5");
    // the same tag whatever the case; a bit is a part of its tag
    CHECK(enip_base_key(*enip_parse_address("TANK_level")) == "tank_level");
    CHECK(enip_base_key(*enip_parse_address("Flags.5")) == enip_base_key(*enip_parse_address("flags")));

    std::string err;
    for(const char* bad : { "", " ", "1abc", "Tank Level!", ".Speed", "Line.", "Line..Speed", "Values[", "Values[]", "Values[3", "Values[a]",
                            "Values[-1]", "Values[4294967296]", "Values[1,2,3,4]", "Flags.64", "Flags.100", "Flags.5.Speed", "Flags.5[1]", "5",
                            "Program::Main.X", "Program:.X", ":Main", "Main:", "Line.Program:Main", "A$B", "%MW10", "Values]3[" }) {
        CAPTURE(bad);
        CHECK_FALSE(enip_parse_address(bad, &err));
        CHECK(!err.empty());
        CHECK(err.size() < 200);
    }
    CHECK_FALSE(enip_parse_address("Flags.64", &err));
    CHECK(err.find("0..63") != std::string::npos);
    CHECK_FALSE(enip_parse_address(std::string(kEnipMaxName + 1, 'A'), &err));
    CHECK(err.find("at most") != std::string::npos);
    CHECK_FALSE(enip_parse_address(std::string(5000, 'A'), &err));
    CHECK(err.size() < 200);                                            // (what was typed is not quoted whole)
}

TEST_CASE("enip: paths, the route, the session, Read Tag, Write Tag, Read Modify Write, Multiple Service Packet byte by byte")
{
    // tag paths: symbolic segments (filled up to an even length), array indices of 1, 2 and 4 bytes
    CHECK(path_of("Tank_Level") == cat({ { 0x91, 0x0A }, str("Tank_Level") }));
    CHECK(path_of("Program:Main.Count") == cat({ { 0x91, 0x0C }, str("Program:Main"), { 0x91, 0x05 }, str("Count"), { 0x00 } }));
    CHECK(path_of("Values[3]") == cat({ { 0x91, 0x06 }, str("Values"), { 0x28, 0x03 } }));
    CHECK(path_of("Values[300]") == cat({ { 0x91, 0x06 }, str("Values"), { 0x29, 0x00, 0x2C, 0x01 } }));
    CHECK(path_of("Values[70000]") == cat({ { 0x91, 0x06 }, str("Values"), { 0x2A, 0x00, 0x70, 0x11, 0x01, 0x00 } }));
    CHECK(path_of("Grid[1,2]") == cat({ { 0x91, 0x04 }, str("Grid"), { 0x28, 0x01, 0x28, 0x02 } }));
    CHECK(path_of("Lines[2].Speed") == cat({ { 0x91, 0x05 }, str("Lines"), { 0x00, 0x28, 0x02, 0x91, 0x05 }, str("Speed"), { 0x00 } }));
    CHECK(path_of("Flags.5") == path_of("Flags"));                      // (the bit is the driver's)

    // the route: port / link pairs, an IP address as an extended link
    Bytes route;
    std::string err;
    REQUIRE(enip_parse_route("1,0", route));
    CHECK(route == Bytes{ 0x01, 0x00 });
    REQUIRE(enip_parse_route(" 1, 3 ", route));
    CHECK(route == Bytes{ 0x01, 0x03 });
    REQUIRE(enip_parse_route("", route));
    CHECK(route.empty());
    REQUIRE(enip_parse_route("1,2,2,192.168.1.10,1,0", route));
    CHECK(route == cat({ { 0x01, 0x02, 0x12, 0x0C }, str("192.168.1.10"), { 0x01, 0x00 } }));
    REQUIRE(enip_parse_route("2,10.0.0.1", route));
    CHECK(route == cat({ { 0x12, 0x08 }, str("10.0.0.1") }));
    REQUIRE(enip_parse_route("2,10.0.0.12", route));
    CHECK(route == cat({ { 0x12, 0x09 }, str("10.0.0.12"), { 0x00 } }));    // (filled up to even)
    for(const char* bad : { "1", "1,0,1", "0,0", "15,0", "1,256", "x,0", "1,a", "2,1.2.3", "2,1.2.3.4.5", "2,1.2.3.256", "2,1..2.3", ",", "1,", "1,0,,0",
                            "1,1111111111111", "2,99999999999999999999.1.1.1" }) {      // (digits that overflowed an int: #798)
        CAPTURE(bad);
        CHECK_FALSE(enip_parse_route(bad, route, &err));
        CHECK(err.find("route") != std::string::npos);
        CHECK(route.empty());
    }

    // the session
    CHECK(enip_register_session(0x0102030405060708ull) == Bytes{ 0x65, 0x00, 0x04, 0x00, 0, 0, 0, 0, 0, 0, 0, 0,
                                                               0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0, 0, 0, 0, 0x01, 0x00, 0x00, 0x00 });
    CHECK(enip_unregister_session(0x11223344, 9) == Bytes{ 0x66, 0x00, 0x00, 0x00, 0x44, 0x33, 0x22, 0x11, 0, 0, 0, 0, 9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 });
    EnipHeader h;
    const Bytes reg{ 0x65, 0x00, 0x04, 0x00, 0x78, 0x56, 0x34, 0x12, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x01, 0x00, 0x00, 0x00 };
    REQUIRE(enip_parse_header(reg.data(), 24, h));
    CHECK(h.command == 0x65);
    CHECK(h.length == 4);
    CHECK(h.session == 0x12345678);
    CHECK(h.context == 1);
    CHECK(enip_parse_register_reply(h, reg.data() + 24, 4));

    // Read Tag of one element; Write Tag of a DINT and of a STRING; one bit with Read Modify Write
    const Bytes a = path_of("A");
    CHECK(a == Bytes{ 0x91, 0x01, 0x41, 0x00 });
    const Bytes read = enip_read_tag(a, 1);
    CHECK(read == Bytes{ 0x4C, 0x02, 0x91, 0x01, 0x41, 0x00, 0x01, 0x00 });
    const Bytes v = le(static_cast<uint32_t>(-100000), 4);
    CHECK(enip_write_tag(a, EnipType{ kCipDint, 0 }, 1, v.data(), v.size()) == Bytes{ 0x4D, 0x02, 0x91, 0x01, 0x41, 0x00, 0xC4, 0x00, 0x01, 0x00, 0x60, 0x79, 0xFE, 0xFF });
    const Bytes s = logix_string("HI");
    const Bytes ws = enip_write_tag(a, EnipType{ kCipStruct, kLogixStringHandle }, 1, s.data(), s.size());
    CHECK(Bytes(ws.begin(), ws.begin() + 12) == Bytes{ 0x4D, 0x02, 0x91, 0x01, 0x41, 0x00, 0xA0, 0x02, 0xCE, 0x0F, 0x01, 0x00 });
    CHECK(ws.size() == 12 + 88);
    CHECK(enip_write_bit(a, 4, 5, true) == Bytes{ 0x4E, 0x02, 0x91, 0x01, 0x41, 0x00, 0x04, 0x00, 0x20, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF });
    CHECK(enip_write_bit(a, 4, 9, false) == Bytes{ 0x4E, 0x02, 0x91, 0x01, 0x41, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFD, 0xFF, 0xFF });
    CHECK(enip_write_bit(a, 1, 7, true) == Bytes{ 0x4E, 0x02, 0x91, 0x01, 0x41, 0x00, 0x01, 0x00, 0x80, 0xFF });
    CHECK(enip_write_bit(a, 8, 63, false) == Bytes{ 0x4E, 0x02, 0x91, 0x01, 0x41, 0x00, 0x08, 0x00, 0, 0, 0, 0, 0, 0, 0, 0,
                                                    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F });

    // two Read Tags in one Multiple Service Packet: the offsets count from the number of services
    CHECK(enip_multiple({ read, read }) == cat({ { 0x0A, 0x02, 0x20, 0x02, 0x24, 0x01, 0x02, 0x00, 0x06, 0x00, 0x0E, 0x00 }, read, read }));
    CHECK(enip_multiple({ read }).size() == static_cast<size_t>(kEnipMultipleRequestHead + kEnipMultipleEach) + read.size());

    // SendRRData: straight to the Message Router, or in an Unconnected Send with the route
    const Bytes direct = enip_send_rr_data(0xAABBCCDD, 7, read, {}, 1000);
    CHECK(direct == cat({ { 0x6F, 0x00, 0x18, 0x00, 0xDD, 0xCC, 0xBB, 0xAA, 0, 0, 0, 0, 7, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                            0, 0, 0, 0, 0, 0, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0xB2, 0x00, 0x08, 0x00 }, read }));
    const Bytes routed = enip_send_rr_data(1, 2, read, { 0x01, 0x00 }, 1000);
    // 0x52 to the Connection Manager | time tick 5 (32 ms) | 23 ticks (3/4 of 1000 ms) | size | message | route size | 0 | route
    const Bytes us = cat({ { 0x52, 0x02, 0x20, 0x06, 0x24, 0x01, 0x05, 0x17, 0x08, 0x00 }, read, { 0x01, 0x00, 0x01, 0x00 } });
    CHECK(Bytes(routed.begin() + 40, routed.end()) == us);
    CHECK(get16(routed.data() + 2) == 16 + us.size());
    CHECK(get16(routed.data() + 38) == us.size());
    const Bytes odd = enip_read_tag(path_of("Program:Main.Count"), 1);
    const Bytes routed_odd = enip_send_rr_data(1, 2, cat({ odd, { 0x00 } }), { 0x01, 0x00 }, 100000);
    CHECK(routed_odd[40 + 7] == 0xFF);                                  // (ticks: at most 255)
    CHECK(routed_odd[routed_odd.size() - 4] == 0x01);                   // a message of an odd length is filled up
    CHECK(routed_odd[routed_odd.size() - 5] == 0x00);
    CHECK(enip_send_rr_data(1, 2, read, { 0x01, 0x00 }, 10)[40 + 7] == 0x01);

    // the answer to SendRRData, a CIP reply, a Read Tag reply
    Bytes cip;
    const Bytes rr = cat({ { 0, 0, 0, 0, 0, 0, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0xB2, 0x00, 0x0A, 0x00 },
                           { 0xCC, 0x00, 0x00, 0x00, 0xC4, 0x00, 0x60, 0x79, 0xFE, 0xFF } });
    REQUIRE(enip_parse_rr_data(rr.data(), static_cast<int>(rr.size()), cip));
    CipReply r;
    REQUIRE(enip_parse_reply(cip.data(), static_cast<int>(cip.size()), r));
    CHECK(r.service == 0xCC);
    CHECK(r.status == 0);
    CHECK(r.ext.empty());
    EnipType type;
    Bytes values;
    REQUIRE(enip_parse_read_data(r.data, 1, type, values));
    CHECK(type.code == kCipDint);
    CHECK(values == le(static_cast<uint32_t>(-100000), 4));
    // an extended status
    const Bytes refused{ 0xCC, 0x00, 0xFF, 0x01, 0x05, 0x21 };
    REQUIRE(enip_parse_reply(refused.data(), 6, r));
    CHECK(r.status == 0xFF);
    CHECK(r.ext == std::vector<uint16_t>{ 0x2105 });
    CHECK(r.data.empty());
    // a STRING (the structure handle after the type), three INTs
    Bytes sd = cat({ { 0xA0, 0x02, 0xCE, 0x0F }, logix_string("HELLO") });
    REQUIRE(enip_parse_read_data(sd, 1, type, values));
    CHECK(type == EnipType{ kCipStruct, kLogixStringHandle });
    CHECK(enip_string_value(type, values.data(), values.size()) == "HELLO");
    sd.resize(sd.size() - 2);                                           // (86 bytes: without the 2 that fill it up)
    REQUIRE(enip_parse_read_data(sd, 1, type, values));
    CHECK(enip_string_value(type, values.data(), values.size()) == "HELLO");
    REQUIRE(enip_parse_read_data({ 0xC3, 0x00, 0x01, 0x00, 0x02, 0x00, 0xFF, 0xFF }, 3, type, values));
    CHECK(values.size() == 6);
    // a CIP STRING and a SHORT_STRING (Omron NJ, and others)
    REQUIRE(enip_parse_read_data({ 0xD0, 0x00, 0x03, 0x00, 'A', 'B', 'C' }, 1, type, values));
    CHECK(enip_string_value(type, values.data(), values.size()) == "ABC");
    REQUIRE(enip_parse_read_data({ 0xDA, 0x00, 0x02, 'O', 'K' }, 1, type, values));
    CHECK(enip_string_value(type, values.data(), values.size()) == "OK");
    // the reply to a Multiple Service Packet
    const Bytes ok_dint{ 0xCC, 0x00, 0x00, 0x00, 0xC4, 0x00, 0x01, 0x00, 0x00, 0x00 };
    const Bytes no_tag{ 0xCC, 0x00, 0x04, 0x01, 0x00, 0x00 };
    const Bytes msp = cat({ { 0x02, 0x00, 0x06, 0x00, 0x10, 0x00 }, ok_dint, no_tag });
    std::vector<CipReply> replies;
    REQUIRE(enip_parse_multiple(msp, 2, replies));
    CHECK(replies[0].status == 0);
    CHECK(replies[0].data.size() == 6);
    CHECK(replies[1].status == 0x04);
    CHECK(replies[1].ext == std::vector<uint16_t>{ 0 });
    CHECK_FALSE(enip_parse_multiple(msp, 3, replies));                  // not the number asked for

    // a string as it is written: 82 characters at most, the rest 0
    Bytes out;
    REQUIRE(enip_string_bytes(EnipType{ kCipStruct, kLogixStringHandle }, "BYE", 0, out));
    CHECK(out == logix_string("BYE"));
    REQUIRE(enip_string_bytes(EnipType{ kCipStruct, kLogixStringHandle }, std::string(100, 'x'), 0, out));
    CHECK(out == logix_string(std::string(82, 'x')));
    REQUIRE(enip_string_bytes(EnipType{ kCipStruct, kLogixStringHandle }, "BYE", 86, out));
    CHECK(out.size() == 86);
    CHECK_FALSE(enip_string_bytes(EnipType{ kCipString, 0 }, "BYE", 0, out, &err));
    CHECK(err.find("not supported") != std::string::npos);
    CHECK_FALSE(enip_string_bytes(EnipType{ kCipDint, 0 }, "BYE", 0, out, &err));

    // the types: sizes, names, what a map row may call them
    CHECK(enip_type_size(EnipType{ kCipBool, 0 }) == 1);
    CHECK(enip_type_size(EnipType{ kCipInt, 0 }) == 2);
    CHECK(enip_type_size(EnipType{ kCipReal, 0 }) == 4);
    CHECK(enip_type_size(EnipType{ kCipLreal, 0 }) == 8);
    CHECK(enip_type_size(EnipType{ kCipUlint, 0 }) == 8);
    CHECK(enip_type_size(EnipType{ kCipStruct, kLogixStringHandle }) == 88);
    CHECK(enip_type_size(EnipType{ kCipStruct, 0x1234 }) == 0);
    CHECK(enip_type_size(EnipType{ kCipString, 0 }) == 0);
    CHECK(enip_type_name(EnipType{ kCipDint, 0 }) == "DINT");
    CHECK(enip_type_name(EnipType{ kCipStruct, kLogixStringHandle }) == "STRING");
    CHECK(enip_type_name(EnipType{ kCipStruct, 0x1234 }) == "a structure (handle 0x1234)");
    CHECK(enip_type_name(EnipType{ 0x77, 0 }) == "type 0x0077");
    CHECK(enip_type_integer(EnipType{ kCipUsint, 0 }));
    CHECK_FALSE(enip_type_integer(EnipType{ kCipReal, 0 }));
    CHECK_FALSE(enip_type_integer(EnipType{ kCipBool, 0 }));
    CHECK(enip_type_from_name("DINT")->code == kCipDint);
    CHECK(enip_type_from_name("int16")->code == kCipInt);
    CHECK(enip_type_from_name("float")->code == kCipReal);
    CHECK(enip_type_from_name("lreal")->code == kCipLreal);
    CHECK(enip_type_from_name("uint64")->code == kCipUlint);
    CHECK(*enip_type_from_name("string") == EnipType{ kCipStruct, kLogixStringHandle });
    CHECK_FALSE(enip_type_from_name("double word"));

    // the statuses in words
    CHECK(enip_status_text(0x04, { 0 }).find("no tag of that name") != std::string::npos);
    CHECK(enip_status_text(0x04, { 0 }).find("(status 0x04, extended 0x0000)") != std::string::npos);
    CHECK(enip_status_text(0x05, {}).find("(status 0x05)") != std::string::npos);
    CHECK(enip_status_text(0x08, {}).find("service not supported") == 0);
    CHECK(enip_status_text(0x0F, {}).find("External Access") != std::string::npos);
    CHECK(enip_status_text(0x13, {}).find("data size") != std::string::npos);
    CHECK(enip_status_text(0x15, {}).find("data size") != std::string::npos);
    CHECK(enip_status_text(0x1E, {}).find("embedded service") != std::string::npos);
    CHECK(enip_status_text(0xFF, { 0x2105 }).find("beyond the end of the tag") != std::string::npos);
    CHECK(enip_status_text(0xFF, { 0x2107 }).find("not the type of the tag") != std::string::npos);
    CHECK(enip_status_text(0x01, { 0x0312 }).find("nothing at that link address") != std::string::npos);
    CHECK(enip_status_text(0x01, { 0x0204 }).find("route path") != std::string::npos);
    CHECK(enip_status_text(0x77, {}).find("(status 0x77)") != std::string::npos);
    CHECK(enip_encap_status_text(0x64).find("invalid session handle") == 0);
    CHECK(enip_encap_status_text(0x69).find("version") != std::string::npos);
    CHECK(enip_encap_status_text(0x08).find("does not define (encapsulation status 0x0008)") != std::string::npos);
}

// ================================================================ security: what comes back

TEST_CASE("enip: broken, foreign and oversized answers are refused")
{
    std::string err;
    EnipHeader h;
    const Bytes hd(24, 0);
    CHECK_FALSE(enip_parse_header(hd.data(), 23, h));
    // RegisterSession: another command, a refusal, a length, a version, no handle
    h = EnipHeader{};
    h.command = 0x65; h.length = 4; h.session = 5;
    const uint8_t v1[] = { 1, 0, 0, 0 }, v2[] = { 2, 0, 0, 0 };
    CHECK(enip_parse_register_reply(h, v1, 4, &err));
    CHECK_FALSE(enip_parse_register_reply(h, v2, 4, &err));
    CHECK(err.find("version") != std::string::npos);
    CHECK_FALSE(enip_parse_register_reply(h, v1, 3, &err));
    h.status = 0x69;
    CHECK_FALSE(enip_parse_register_reply(h, v1, 4, &err));
    CHECK(err.find("refused the session") != std::string::npos);
    h.status = 0; h.session = 0;
    CHECK_FALSE(enip_parse_register_reply(h, v1, 4, &err));
    h.session = 5; h.command = 0x6F;
    CHECK_FALSE(enip_parse_register_reply(h, v1, 4, &err));

    // the CPF of SendRRData
    Bytes cip;
    const Bytes good = { 0, 0, 0, 0, 0, 0, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0xB2, 0x00, 0x04, 0x00, 0xCC, 0x00, 0x00, 0x00 };
    REQUIRE(enip_parse_rr_data(good.data(), static_cast<int>(good.size()), cip));
    for(int n = 0; n < static_cast<int>(good.size()); n++) CHECK_FALSE(enip_parse_rr_data(good.data(), n, cip, &err));      // cut off anywhere
    Bytes b = good;
    b[14] = 0xFF; b[15] = 0xFF;                                         // an item of 65535 bytes
    CHECK_FALSE(enip_parse_rr_data(b.data(), static_cast<int>(b.size()), cip, &err));
    b = good; b[6] = 9;                                                 // 9 items
    CHECK_FALSE(enip_parse_rr_data(b.data(), static_cast<int>(b.size()), cip, &err));
    b = good; b[6] = 1;
    CHECK_FALSE(enip_parse_rr_data(b.data(), static_cast<int>(b.size()), cip, &err));
    b = good; b[12] = 0xB1;                                             // connected data, not unconnected
    CHECK_FALSE(enip_parse_rr_data(b.data(), static_cast<int>(b.size()), cip, &err));
    b = good; b[8] = 0xA1; b[10] = 0x04;                                // a connected address, no null address
    CHECK_FALSE(enip_parse_rr_data(b.data(), static_cast<int>(b.size()), cip, &err));
    b = good; b.push_back(0);                                           // more than its items
    CHECK_FALSE(enip_parse_rr_data(b.data(), static_cast<int>(b.size()), cip, &err));
    b = good; b[6] = 3; b.insert(b.end(), { 0xB2, 0x00, 0x00, 0x00 });  // two data items
    CHECK_FALSE(enip_parse_rr_data(b.data(), static_cast<int>(b.size()), cip, &err));

    // CIP replies
    CipReply r;
    const Bytes rep{ 0xCC, 0x00, 0x00, 0x01, 0x00, 0x00 };
    CHECK(enip_parse_reply(rep.data(), 6, r));
    CHECK_FALSE(enip_parse_reply(rep.data(), 5, r, &err));              // the extended status cut off
    CHECK_FALSE(enip_parse_reply(rep.data(), 3, r, &err));
    const Bytes request{ 0x4C, 0x02, 0x91, 0x01 };
    CHECK_FALSE(enip_parse_reply(request.data(), 4, r, &err));          // a request, not a reply
    const Bytes ext{ 0xCC, 0x00, 0xFF, 0xFF, 0x00, 0x00 };              // 255 words of extended status announced
    CHECK_FALSE(enip_parse_reply(ext.data(), 6, r, &err));

    // the Multiple Service Packet
    std::vector<CipReply> replies;
    const Bytes ok{ 0xCC, 0x00, 0x00, 0x00, 0xC1, 0x00, 0x01 };
    const Bytes msp = cat({ { 0x02, 0x00, 0x06, 0x00, 0x0D, 0x00 }, ok, ok });
    REQUIRE(enip_parse_multiple(msp, 2, replies));
    // cut off anywhere: refused - or, inside the data of the last reply (whose end only the end of the
    // message tells), taken, and then the data of that Read Tag is refused for its size
    for(size_t n = 0; n < msp.size(); n++) {
        CAPTURE(n);
        const bool taken = enip_parse_multiple(Bytes(msp.begin(), msp.begin() + static_cast<std::ptrdiff_t>(n)), 2, replies, &err);
        CHECK(taken == (n >= 6 + 7 + 4));
        if(taken) { EnipType t; Bytes v; CHECK_FALSE(enip_parse_read_data(replies[1].data, 1, t, v, &err)); }
    }
    b = msp; b[4] = 0xFF;                                               // an offset beyond the end
    CHECK_FALSE(enip_parse_multiple(b, 2, replies, &err));
    b = msp; b[2] = 0x02;                                               // an offset inside the offsets
    CHECK_FALSE(enip_parse_multiple(b, 2, replies, &err));
    b = msp; b[4] = 0x05;                                               // the second before the first
    CHECK_FALSE(enip_parse_multiple(b, 2, replies, &err));
    b = msp; b[0] = 0xFF; b[1] = 0xFF;                                  // 65535 replies announced
    CHECK_FALSE(enip_parse_multiple(b, 65535, replies, &err));
    CHECK_FALSE(enip_parse_multiple({}, 0, replies, &err));

    // Read Tag replies that say more, or less, than is there
    EnipType type;
    Bytes values;
    CHECK_FALSE(enip_parse_read_data({}, 1, type, values, &err));
    CHECK_FALSE(enip_parse_read_data({ 0xC4 }, 1, type, values, &err));
    CHECK_FALSE(enip_parse_read_data({ 0xC4, 0x00, 1, 2, 3 }, 1, type, values, &err));           // a DINT of 3 bytes
    CHECK(err.find("3 bytes of DINT instead of 4") != std::string::npos);
    CHECK_FALSE(enip_parse_read_data({ 0xC4, 0x00, 1, 2, 3, 4, 5 }, 1, type, values, &err));
    CHECK_FALSE(enip_parse_read_data({ 0xC4, 0x00, 1, 2, 3, 4 }, 2, type, values, &err));        // two asked for, one there
    CHECK_FALSE(enip_parse_read_data({ 0xA0, 0x02 }, 1, type, values, &err));                    // no handle
    CHECK_FALSE(enip_parse_read_data(cat({ { 0xA0, 0x02, 0xCE, 0x0F }, Bytes(80, 0) }), 1, type, values, &err));
    CHECK_FALSE(enip_parse_read_data(cat({ { 0xA0, 0x02, 0xCE, 0x0F }, Bytes(86, 0) }), 2, type, values, &err));
    CHECK_FALSE(enip_parse_read_data({ 0xD0, 0x00, 0x09, 0x00, 'A' }, 1, type, values, &err));   // 9 characters announced, 1 there
    CHECK_FALSE(enip_parse_read_data({ 0xD0, 0x00, 0x01 }, 1, type, values, &err));
    CHECK_FALSE(enip_parse_read_data({ 0xDA, 0x00, 0xFF, 'A' }, 1, type, values, &err));
    CHECK_FALSE(enip_parse_read_data({ 0xDA, 0x00 }, 1, type, values, &err));
    CHECK_FALSE(enip_parse_read_data({ 0xDA, 0x00, 0x01, 'A' }, 2, type, values, &err));
    // a structure of another kind: its bytes are passed on, the driver says what it is
    REQUIRE(enip_parse_read_data({ 0xA0, 0x02, 0x34, 0x12, 1, 2, 3 }, 1, type, values));
    CHECK(enip_type_size(type) == 0);

    // a string whose length says more than its characters: never more than is there
    const EnipType ls{ kCipStruct, kLogixStringHandle };
    Bytes s = logix_string("ABC");
    s[0] = 200;
    CHECK(enip_string_value(ls, s.data(), s.size()) == "ABC");          // (82 at most, up to the first 0)
    for(size_t k = 4; k < 88; k++) s[k] = 'Z';
    CHECK(enip_string_value(ls, s.data(), s.size()).size() == 82);
    s[0] = 0xFF; s[1] = 0xFF; s[2] = 0xFF; s[3] = 0xFF;                 // a negative length
    CHECK(enip_string_value(ls, s.data(), s.size()).empty());
    CHECK(enip_string_value(ls, s.data(), 3).empty());
    const Bytes cs{ 0x10, 0x00, 'A', 'B' };
    CHECK(enip_string_value(EnipType{ kCipString, 0 }, cs.data(), cs.size()) == "AB");
    CHECK(enip_string_value(EnipType{ kCipShortString, 0 }, cs.data(), 0).empty());
    CHECK(enip_string_value(EnipType{ kCipDint, 0 }, cs.data(), cs.size()).empty());
}

TEST_CASE("enip: random and cut-off bytes into every parser: nothing is read outside them")
{
    // (each buffer is a block of its own size on the heap: a read past its end is one a checker sees)
    std::mt19937 rng(17);
    int rr = 0, replies = 0, multiples = 0, reads = 0, addresses = 0, routes = 0, registers = 0;
    const Bytes good_rr = { 0, 0, 0, 0, 0, 0, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0xB2, 0x00, 0x0A, 0x00,
                            0xCC, 0x00, 0x00, 0x00, 0xC4, 0x00, 0x01, 0x00, 0x00, 0x00 };
    const Bytes ok{ 0xCC, 0x00, 0x00, 0x00, 0xC3, 0x00, 0x05, 0x00 };
    const Bytes good_msp = cat({ { 0x02, 0x00, 0x06, 0x00, 0x0E, 0x00 }, ok, ok });
    const std::string letters = "AZaz_09.:[],:Program5 ";
    for(int i = 0; i < 40000; i++) {
        Bytes b;
        switch(rng() % 6) {
            case 0: b.resize(rng() % 64); for(auto& x : b) x = static_cast<uint8_t>(rng()); break;          // noise
            case 1: b = good_rr; for(int k = 0; k < 3; k++) b[rng() % b.size()] = static_cast<uint8_t>(rng()); break;
            case 2: b = good_msp; for(int k = 0; k < 2; k++) b[rng() % b.size()] = static_cast<uint8_t>(rng()); break;
            case 3: b.assign(good_msp.begin(), good_msp.begin() + static_cast<std::ptrdiff_t>(rng() % (good_msp.size() + 1))); break;
            case 4: {                                                   // a Read Tag reply of some type, changed or cut off
                b = { static_cast<uint8_t>(0xC1 + rng() % 0x1A), 0x00 };
                if(rng() % 4 == 0) b = { 0xA0, 0x02, static_cast<uint8_t>(rng() % 2 ? 0xCE : rng()), 0x0F };
                const size_t n = rng() % 100;
                for(size_t k = 0; k < n; k++) b.push_back(static_cast<uint8_t>(rng() % 3 ? rng() % 8 : rng()));
                break;
            }
            default:                                                    // something like a tag name or a route
                b.resize(1 + rng() % 24);
                for(auto& x : b) x = static_cast<uint8_t>(letters[rng() % letters.size()]);
                break;
        }
        const int n = static_cast<int>(b.size());
        const std::unique_ptr<uint8_t[]> exact(new uint8_t[b.size() + 1]);      // (+1: new[0] is not a place to point at)
        std::memcpy(exact.get(), b.data(), b.size());
        const uint8_t* p = exact.get();

        EnipHeader h;
        if(enip_parse_header(p, n, h)) {
            if(n >= 28 && enip_parse_register_reply(h, p + 24, n - 24)) registers++;
        }
        Bytes cip;
        if(enip_parse_rr_data(p, n, cip)) { rr++; CHECK(cip.size() + 16 <= b.size()); }
        CipReply r;
        if(enip_parse_reply(p, n, r)) { replies++; CHECK(r.data.size() + 4 + 2 * r.ext.size() == b.size()); }
        std::vector<CipReply> list;
        const size_t want = 1 + rng() % 3;
        if(enip_parse_multiple(b, want, list)) {
            multiples++;
            CHECK(list.size() == want);
            size_t total = 0;
            for(const CipReply& x : list) total += x.data.size();
            CHECK(total <= b.size());
        }
        EnipType type;
        Bytes values;
        const uint16_t elements = static_cast<uint16_t>(1 + rng() % 3);
        if(enip_parse_read_data(b, elements, type, values)) {
            reads++;
            CHECK(values.size() <= b.size());
            const int size = enip_type_size(type);
            if(size > 0) CHECK((values.size() == static_cast<size_t>(size) * elements || (elements == 1 && values.size() == 86)));
            if(enip_type_string(type)) {
                const std::string s = enip_string_value(type, values.data(), values.size());
                CHECK(s.size() <= values.size());
            }
        }
        const std::string text(b.begin(), b.end());
        std::string err;
        if(auto a = enip_parse_address(text, &err)) {
            addresses++;
            CHECK(!a->segments.empty());
            CHECK(a->bit <= 63);
            CHECK(enip_parse_address(enip_format_address(*a)));
            const Bytes path = enip_tag_path(*a);
            CHECK(path.size() % 2 == 0);
        }
        else CHECK(err.size() < 200);
        Bytes route;
        if(enip_parse_route(text, route)) { routes++; CHECK(route.size() % 2 == 0); }
    }
    for(int n : { rr, replies, multiples, reads, addresses, routes }) CHECK(n > 0);     // (every parser also met something it takes)
    MESSAGE("random bytes taken as well-formed: " << rr << " SendRRData answers, " << replies << " CIP replies, " << multiples
            << " Multiple Service Packet replies, " << reads << " Read Tag replies, " << addresses << " tag names, " << routes << " routes, "
            << registers << " sessions");
}

// ================================================================ functional suitability: the driver

TEST_CASE("enip: reads every data type, members, program tags, array elements and bits, in one request")
{
    Runtime rt;
    FakeEnipPlc srv;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.add("B", kCipBool); srv.set("B", { 0x01 });
        srv.add("S8", kCipSint); srv.set("S8", { 0xC8 });
        srv.add("I16", kCipInt); srv.set("I16", le(static_cast<uint16_t>(-1234), 2));
        srv.add("D32", kCipDint); srv.set("D32", le(static_cast<uint32_t>(-100000), 4));
        srv.add("L64", kCipLint); srv.set("L64", le(static_cast<uint64_t>(-5000000000LL), 8));
        srv.add("U8", kCipUsint); srv.set("U8", { 200 });
        srv.add("U16", kCipUint); srv.set("U16", le(40000, 2));
        srv.add("U32", kCipUdint); srv.set("U32", le(3000000000u, 4));
        srv.add("U64", kCipUlint); srv.set("U64", le(12345678901234ull, 8));
        srv.add("R", kCipReal); srv.set("R", f32(12.5f));
        srv.add("LR", kCipLreal); srv.set("LR", f64(0.1));
        srv.add("Scaled", kCipInt); srv.set("Scaled", le(250, 2));
        srv.add("Name", kCipStruct, {}, kLogixStringHandle); srv.set("Name", logix_string("HELLO"));
        FTag& cs = srv.add("OmronText", kCipString); cs.size = 0; cs.data = cat({ le(5, 2), str("NJ501") });
        srv.add("Line.Speed", kCipReal); srv.set("Line.Speed", f32(2.5f));
        srv.add("Program:Main.Count", kCipDint); srv.set("Program:Main.Count", le(42, 4));
        srv.add("Values", kCipDint, { 10 }); srv.set("Values", le(33, 4), 3);
        srv.add("Grid", kCipInt, { 3, 4 }); srv.set("Grid", le(12, 2), 1 * 4 + 2);
        srv.add("Lines[2].Speed", kCipReal); srv.set("Lines[2].Speed", f32(7.5f));
        srv.add("Flags", kCipDint); srv.set("Flags", le(0x80000028u, 4));
        srv.add("Small", kCipSint); srv.set("Small", { 0x80 });
        srv.add("Big", kCipLint); srv.set("Big", le(1ull << 63, 8));
    }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "b", "f3", "f4", "f5", "f31", "s7", "big63" }) rt.tag(n, TagType::Bool);
    for(const char* n : { "s8", "i16", "d32", "l64", "u8", "u16", "u32", "u64", "count", "v3", "g12", "d32too" }) rt.tag(n, TagType::Int);
    for(const char* n : { "r", "lr", "scaled", "speed", "speed2" }) rt.tag(n, TagType::Float);
    rt.tag("name", std::string(""));
    rt.tag("text", std::string(""));
    json map = json::parse(R"([
        { "tag": "b", "addr": "B" }, { "tag": "s8", "addr": "S8" }, { "tag": "i16", "addr": "I16" }, { "tag": "d32", "addr": "D32" },
        { "tag": "l64", "addr": "L64" }, { "tag": "u8", "addr": "U8" }, { "tag": "u16", "addr": "U16" }, { "tag": "u32", "addr": "U32" },
        { "tag": "u64", "addr": "U64" }, { "tag": "r", "addr": "R" }, { "tag": "lr", "addr": "LR" },
        { "tag": "scaled", "addr": "Scaled", "scale": 0.1, "offset": -5 },
        { "tag": "name", "addr": "Name" }, { "tag": "text", "addr": "OmronText" },
        { "tag": "speed", "addr": "Line.Speed" }, { "tag": "count", "addr": "Program:Main.Count" },
        { "tag": "v3", "addr": "Values[3]" }, { "tag": "g12", "addr": "Grid[1,2]" }, { "tag": "speed2", "addr": "lines[2].SPEED" },
        { "tag": "f3", "addr": "Flags.3" }, { "tag": "f4", "addr": "Flags.4" }, { "tag": "f5", "addr": "flags.5" }, { "tag": "f31", "addr": "Flags.31" },
        { "tag": "s7", "addr": "Small.7" }, { "tag": "big63", "addr": "Big.63" },
        { "tag": "d32too", "addr": "d32" }
    ])");
    REQUIRE(start(rt, enip_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1 && tags_str("name") == "HELLO" && tagv("big63") == 1; }));
    CHECK(tagv("b") == 1);
    CHECK(tagv("s8") == -56);
    CHECK(tagv("i16") == -1234);
    CHECK(tagv("d32") == -100000);
    CHECK(tagv("l64") == -5000000000.0);
    CHECK(tagv("u8") == 200);
    CHECK(tagv("u16") == 40000);
    CHECK(tagv("u32") == 3000000000.0);
    CHECK(tagv("u64") == 12345678901234.0);
    CHECK(tagv("r") == doctest::Approx(12.5));
    CHECK(tagv("lr") == 0.1);
    CHECK(tagv("scaled") == doctest::Approx(20));
    CHECK(tags_str("text") == "NJ501");
    CHECK(tagv("speed") == doctest::Approx(2.5));
    CHECK(tagv("count") == 42);
    CHECK(tagv("v3") == 33);
    CHECK(tagv("g12") == 12);
    CHECK(tagv("speed2") == doctest::Approx(7.5));
    CHECK(tagv("f3") == 1);
    CHECK(tagv("f4") == 0);
    CHECK(tagv("f5") == 1);
    CHECK(tagv("f31") == 1);
    CHECK(tagv("s7") == 1);
    CHECK(tagv("d32too") == -100000);
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        CHECK(srv.routes.front() == Bytes{ 0x01, 0x00 });              // the default route: the backplane, slot 0
        CHECK(srv.read_count["flags"] > 0);
        // (the four bits of Flags are one read of Flags; "D32" and "d32" one read of D32)
        int flag_reads = srv.read_count["flags"], d32_reads = srv.read_count["d32"], b_reads = srv.read_count["b"];
        CHECK(flag_reads == b_reads);
        CHECK(d32_reads == b_reads);
    }
    // once the types are known every round is one Multiple Service Packet of 22 Read Tags
    // (both counters are taken under the lock the fake PLC answers a whole message under: read apart,
    // they could fall in the middle of a message - a Multiple Service Packet counted, its reads not yet)
    auto counts = [&] { std::lock_guard<std::mutex> g(srv.mutex); return std::make_pair(srv.multiples.load(), srv.reads.load()); };
    const auto c0 = counts();
    const int msg0 = srv.messages;
    REQUIRE(wait_for([&] { return counts().first >= c0.first + 5; }));
    const auto c1 = counts();
    const int rounds = c1.first - c0.first;
    CHECK(srv.messages - msg0 == doctest::Approx(rounds).epsilon(0.25));
    CHECK(c1.second - c0.second == rounds * 22);
    CHECK(srv.too_long == 0);

    // a value the PLC changes is followed; the length in a string is the PLC's word, never more than 82
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        Bytes s = logix_string(std::string(82, 'Q'));
        s[0] = 90;
        srv.set("Name", s);
        srv.set("Values", le(static_cast<uint32_t>(-1), 4), 3);
    }
    REQUIRE(wait_for([] { return tagv("v3") == -1; }));
    CHECK(tags_str("name") == std::string(82, 'Q'));
}

TEST_CASE("enip: the type the PLC answers is how a value is read; a dtype that does not match is said once")
{
    Runtime rt;
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("Level", kCipReal); srv.set("Level", f32(3.25f)); srv.add("Count", kCipDint); srv.set("Count", le(7, 4)); }
    rt.tag("online", TagType::Bool);
    rt.tag("level", TagType::Float);
    rt.tag("count", TagType::Int);
    LogCapture log;
    REQUIRE(start(rt, enip_cfg(srv, json::parse(R"([{ "tag": "level", "addr": "Level", "dtype": "dint" }, { "tag": "count", "addr": "Count", "dtype": "dint" }])"))) == 1);
    REQUIRE(wait_for([] { return tagv("level") == 3.25 && tagv("count") == 7; }));
    { std::lock_guard<std::mutex> g(srv.mutex); srv.set("Level", f32(4.5f)); }
    REQUIRE(wait_for([] { return tagv("level") == 4.5; }));
    CHECK(log.count("tag 'level': Level is REAL in the PLC, not DINT (\"dtype\"): read as REAL") == 1);
    CHECK(log.count("Count is") == 0);

    // a structure, a bit of a REAL, a bit beyond the integer: said with the tag, once; the rest goes on
    rt.drivers.stop_all();
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.add("Motor", kCipStruct, {}, 0x1234).data = Bytes(12, 0);
        srv.tag("Motor").size = 0;
    }
    rt.tag("motor", TagType::Int);
    rt.tag("rbit", TagType::Bool);
    rt.tag("far", TagType::Bool);
    REQUIRE(start(rt, enip_cfg(srv, json::parse(R"([{ "tag": "motor", "addr": "Motor" }, { "tag": "rbit", "addr": "Level.1" },
                                                   { "tag": "far", "addr": "Count.40" }, { "tag": "count", "addr": "Count" }])"))) == 1);
    { std::lock_guard<std::mutex> g(srv.mutex); srv.set("Count", le(8, 4)); }
    REQUIRE(wait_for([] { return tagv("count") == 8; }));
    sleep_ms(100);
    CHECK(log.count("tag 'motor' (Motor): Motor is a structure (handle 0x1234): map one of its members (Motor.Member)") == 1);
    CHECK(log.count("tag 'rbit' (Level.1): a bit is a bit of an integer (Level: REAL)") == 1);
    CHECK(log.count("tag 'far' (Count.40): DINT has bits 0..31") == 1);
}

TEST_CASE("enip: the route: \"path\", \"slot\", none; a route that leads nowhere is said, and its tags are greyed")
{
    for(int k = 0; k < 5; k++) {
        CAPTURE(k);
        Runtime rt;
        FakeEnipPlc srv;
        { std::lock_guard<std::mutex> g(srv.mutex); srv.add("V", kCipInt); srv.set("V", le(5, 2)); }
        rt.tag("online", TagType::Bool);
        rt.tag("v", TagType::Int);
        json cfg = enip_cfg(srv, json::parse(R"([{ "tag": "v", "addr": "V" }])"));
        Bytes want;
        switch(k) {
            case 0: cfg["slot"] = 3; want = { 0x01, 0x03 }; break;
            case 1: cfg["path"] = "1,2,2,10.0.0.12"; want = cat({ { 0x01, 0x02, 0x12, 0x09 }, str("10.0.0.12"), { 0x00 } }); break;
            case 2: cfg["path"] = ""; cfg["slot"] = 5; break;          // ("path" wins: no route)
            case 3: cfg["path"] = " None "; break;                     // (as the designer writes "no route")
            default: cfg["path"] = "1,0"; want = { 0x01, 0x00 }; break;
        }
        { std::lock_guard<std::mutex> g(srv.mutex); srv.route = want; }
        srv.direct_ok = want.empty();
        REQUIRE(start(rt, cfg) == 1);
        REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("v") == 5; }));
        std::lock_guard<std::mutex> g(srv.mutex);
        if(want.empty()) CHECK(srv.routed == 0);
        else CHECK(srv.routes.back() == want);
    }

    // the controller is not in that slot: the module on the way answers the Unconnected Send
    Runtime rt;
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("V", kCipInt); srv.set("V", le(5, 2)); }
    rt.tag("online", TagType::Bool, 1);
    rt.tag("v", TagType::Int);
    json cfg = enip_cfg(srv, json::parse(R"([{ "tag": "v", "addr": "V" }])"));
    cfg["slot"] = 4;
    LogCapture log;
    REQUIRE(start(rt, cfg) == 1);
    // a refusal (decided in #483; it was a new connection every time): the tag greyed, the connection kept, said once
    REQUIRE(wait_for([&] { return tags().find("v")->device_refused() && srv.messages >= 10; }, 8000));
    CHECK(tagv("v") == 0);
    CHECK(tagv("online") == 1);
    CHECK(srv.connections == 1);
    CHECK(log.count("the route \"1,4\" to the controller failed: connection failure (status 0x01, extended 0x0312): nothing at that link address (slot)") == 1);
    CHECK(log.count("communication error") == 0);
    // the controller is put into slot 4
    { std::lock_guard<std::mutex> g(srv.mutex); srv.route = { 0x01, 0x04 }; }
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("v") == 5 && !tags().find("v")->device_refused(); }, 12000));
    CHECK(srv.connections == 1);

    // a CompactLogix 5380 / Omron NJ without a route, asked with one: the same
    rt.drivers.stop_all();
    { std::lock_guard<std::mutex> g(srv.mutex); srv.route.clear(); }
    srv.direct_ok = true;
    cfg.erase("slot");
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([&] { return log.has("the route \"1,0\" to the controller failed"); }, 5000));
}

TEST_CASE("enip: writes every data type byte for byte, a bit alone with Read Modify Write; write protection")
{
    Runtime rt;
    FakeEnipPlc srv;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        for(auto& [n, t] : std::vector<std::pair<const char*, uint16_t>>{ { "WB", kCipBool }, { "WS8", kCipSint }, { "WI16", kCipInt }, { "WD32", kCipDint },
                { "WL64", kCipLint }, { "WU8", kCipUsint }, { "WU16", kCipUint }, { "WU32", kCipUdint }, { "WU64", kCipUlint }, { "WR", kCipReal },
                { "WLR", kCipLreal }, { "WScaled", kCipInt }, { "Line.Speed", kCipReal }, { "Recipe.Speed", kCipDint }, { "RecipeX", kCipDint },
                { "HMI_Start", kCipBool }, { "Other", kCipDint }, { "ReadOnly", kCipDint }, { "Clamp", kCipSint }, { "ClampU", kCipUint } })
            srv.add(n, t);
        srv.add("Values", kCipInt, { 10 });
        srv.add("WName", kCipStruct, {}, kLogixStringHandle); srv.set("WName", logix_string("OLD TEXT"));
        srv.add("Flags", kCipDint); srv.set("Flags", le(0x00000201u, 4));
        srv.add("Small", kCipSint); srv.set("Small", { 0x01 });
        srv.add("WOnly", kCipInt);
        FTag& cs = srv.add("OmronText", kCipString); cs.size = 0; cs.data = cat({ le(2, 2), str("NJ") });
    }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "wb", "f5", "f9", "s7", "start" }) rt.tag(n, TagType::Bool);
    for(const char* n : { "ws8", "wi16", "wd32", "wl64", "wu8", "wu16", "wu32", "wu64", "v2", "v3", "rspeed", "recx", "other", "ro", "wonly", "clamp", "clampu" }) rt.tag(n, TagType::Int);
    for(const char* n : { "wr", "wlr", "scaled", "speed" }) rt.tag(n, TagType::Float);
    rt.tag("name", std::string(""));
    rt.tag("text", std::string(""));
    json map = json::parse(R"([
        { "tag": "wb", "addr": "WB" }, { "tag": "ws8", "addr": "WS8" }, { "tag": "wi16", "addr": "WI16" }, { "tag": "wd32", "addr": "WD32" },
        { "tag": "wl64", "addr": "WL64" }, { "tag": "wu8", "addr": "WU8" }, { "tag": "wu16", "addr": "WU16" }, { "tag": "wu32", "addr": "WU32" },
        { "tag": "wu64", "addr": "WU64" }, { "tag": "wr", "addr": "WR" }, { "tag": "wlr", "addr": "WLR" },
        { "tag": "scaled", "addr": "WScaled", "scale": 0.1 },
        { "tag": "name", "addr": "WName" }, { "tag": "text", "addr": "OmronText" },
        { "tag": "speed", "addr": "Line.Speed" }, { "tag": "v2", "addr": "Values[2]" }, { "tag": "v3", "addr": "Values[3]" },
        { "tag": "f5", "addr": "Flags.5" }, { "tag": "f9", "addr": "Flags.9" }, { "tag": "s7", "addr": "Small.7" },
        { "tag": "rspeed", "addr": "Recipe.Speed" }, { "tag": "recx", "addr": "RecipeX" }, { "tag": "start", "addr": "HMI_Start" },
        { "tag": "other", "addr": "Other" }, { "tag": "ro", "addr": "ReadOnly", "access": "ro" },
        { "tag": "wonly", "addr": "WOnly", "access": "wo" }, { "tag": "clamp", "addr": "Clamp" }, { "tag": "clampu", "addr": "ClampU" }
    ])");
    json cfg = enip_cfg(srv, map);
    cfg["write_ranges"] = json::array({ "W*", "Line", "values[3]", "Flags", "Small", "OmronText", "recipe", "HMI_*", "ReadOnly", "Clamp*" });
    LogCapture log;
    REQUIRE(start(rt, cfg) == 1);
    CHECK(log.has("tag 'v2': Values[2] is not written (outside \"write_ranges\")"));
    CHECK(log.has("tag 'recx': RecipeX is not written"));               // ("recipe" is a tag and what is in it, not every name that begins so)
    CHECK(log.has("tag 'other': Other is not written"));
    REQUIRE(wait_for([] { return tagv("online") == 1 && tags_str("name") == "OLD TEXT" && tagv("f9") == 1; }));
    const int reads_before = srv.reads;

    REQUIRE(rt.wait_writable());
    tags().find("wb")->set_number(1, nullptr);
    tags().find("ws8")->set_number(-2, nullptr);
    tags().find("wi16")->set_number(-1234, nullptr);
    tags().find("wd32")->set_number(-70000, nullptr);
    tags().find("wl64")->set_number(-5000000000.0, nullptr);
    tags().find("wu8")->set_number(200, nullptr);
    tags().find("wu16")->set_number(40000, nullptr);
    tags().find("wu32")->set_number(3000000000.0, nullptr);
    tags().find("wu64")->set_number(12345678901234.0, nullptr);
    tags().find("wr")->set_number(1.5, nullptr);
    tags().find("wlr")->set_number(0.1, nullptr);
    tags().find("scaled")->set_number(12.5, nullptr);
    tags().find("name")->set_string("BYE", nullptr);
    tags().find("speed")->set_number(2.25, nullptr);
    tags().find("v3")->set_number(77, nullptr);
    tags().find("f5")->set_number(1, nullptr);
    tags().find("f9")->set_number(0, nullptr);
    tags().find("s7")->set_number(1, nullptr);
    tags().find("rspeed")->set_number(9, nullptr);
    tags().find("start")->set_number(1, nullptr);
    tags().find("clamp")->set_number(1000, nullptr);                    // beyond a SINT: not written (it was limited to 127 without a word)
    tags().find("clampu")->set_number(-5, nullptr);
    tags().find("v2")->set_number(5, nullptr);                          // not in write_ranges
    tags().find("recx")->set_number(5, nullptr);
    tags().find("other")->set_number(5, nullptr);
    tags().find("ro")->set_number(5, nullptr);                          // "ro"
    tags().find("text")->set_string("XX", nullptr);                     // a CIP STRING: not written (said)
    REQUIRE(wait_for([&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.get("HMI_Start") == Bytes{ 1 }; }));
    // (a writer that does not ask write_route first - write_tag does: test_write_pipeline.cpp - gets the same answer from
    // the same encode, where the write is queued)
    REQUIRE(wait_for([&] { return log.has("writing 'clamp': 1000 does not fit SINT (-128 .. 127) - not written")
                               && log.has("writing 'clampu': -5 does not fit UINT (0 .. 65535) - not written"); }));
    REQUIRE(wait_for([] { return tagv("clamp") == 0 && tagv("clampu") == 0; }));            // the tags show what the PLC holds again
    REQUIRE(wait_for([&] { return log.has("writing 'text': writing a STRING (CIP) is not supported (only the STRING of Logix) - not written"); }));
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        CHECK(srv.get("WB") == Bytes{ 0x01 });
        CHECK(srv.get("WS8") == Bytes{ 0xFE });
        CHECK(srv.get("WI16") == le(static_cast<uint16_t>(-1234), 2));
        CHECK(srv.get("WD32") == le(static_cast<uint32_t>(-70000), 4));
        CHECK(srv.get("WL64") == le(static_cast<uint64_t>(-5000000000LL), 8));
        CHECK(srv.get("WU8") == Bytes{ 200 });
        CHECK(srv.get("WU16") == le(40000, 2));
        CHECK(srv.get("WU32") == le(3000000000u, 4));
        CHECK(srv.get("WU64") == le(12345678901234ull, 8));
        CHECK(srv.get("WR") == f32(1.5f));
        CHECK(srv.get("WLR") == f64(0.1));
        CHECK(srv.get("WScaled") == le(125, 2));                       // 12.5 / 0.1
        CHECK(srv.get("WName") == logix_string("BYE"));                 // the whole STRING: LEN 3, the rest 0
        CHECK(srv.get("Line.Speed") == f32(2.25f));
        CHECK(srv.get("Values", 3) == le(77, 2));
        CHECK(srv.get("Values", 2) == le(0, 2));
        CHECK(srv.get("Flags") == le(0x00000021u, 4));                  // bit 5 set, bit 9 cleared, bit 0 as it was
        CHECK(srv.get("Small") == Bytes{ 0x81 });
        CHECK(srv.get("Recipe.Speed") == le(9, 4));
        CHECK(srv.get("RecipeX") == le(0, 4));
        CHECK(srv.get("Other") == le(0, 4));
        CHECK(srv.get("ReadOnly") == le(0, 4));
        CHECK(srv.get("Clamp") == Bytes{ 0 });
        CHECK(srv.get("ClampU") == Bytes{ 0, 0 });
        CHECK(srv.tag("OmronText").data == cat({ le(2, 2), str("NJ") }));
    }
    CHECK(srv.rmws == 3);                                               // the bits went alone, not as their integers
    CHECK(srv.writes == 17);
    CHECK(srv.reads >= reads_before);

    // A value that does not fit the type of the PLC's tag is not written, for every type (review 4 SAF6: it was limited
    // to the range without a word - 70000 for an INT arrived as 32767): said, with a note for the screen; the edges fit.
    {
        write_notices_clear();
        auto not_sent = [](const char* tag) { for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == tag && n.why == WriteProblem::DoesNotFit) return true; return false; };
        struct Bad { const char* tag; double v; const char* says; };
        const Bad bad[] = {
            { "ws8", 128, "128 does not fit SINT (-128 .. 127)" }, { "ws8", -129, "-129 does not fit SINT" },
            { "wi16", 40000, "40000 does not fit INT (-32768 .. 32767)" }, { "wi16", -32769, "-32769 does not fit INT" },
            { "wd32", 3e9, "3000000000 does not fit DINT" }, { "wd32", -3e9, "-3000000000 does not fit DINT" },
            { "wu8", 256, "256 does not fit USINT (0 .. 255)" }, { "wu8", -1, "-1 does not fit USINT" },
            { "wu16", 65536, "65536 does not fit UINT" }, { "wu16", -1, "-1 does not fit UINT" },
            { "wu32", 4294967296.0, "does not fit UDINT" }, { "wu32", -1, "-1 does not fit UDINT" },
            { "wu64", -1, "-1 does not fit ULINT" },             // (beyond 64 bits: the int tag itself does not take it, test_values_display)
            { "wr", 1e39, "1e+39 does not fit a float" }, { "wr", std::nan(""), "not a finite number" },
            { "wlr", std::numeric_limits<double>::infinity(), "not a finite number" },
            { "scaled", 4000, "40000 does not fit INT" },                    // 4000 / 0.1
        };
        const int writes_before = srv.writes;
        for(const Bad& b : bad) {
            CAPTURE(b.tag); CAPTURE(b.v);
            const int said = log.count(std::string("writing '") + b.tag + "'");
            tags().find(b.tag)->set_number(b.v, nullptr);
            REQUIRE(wait_for([&] { return log.count(std::string("writing '") + b.tag + "'") > said; }));
            CHECK(log.has(b.says));
        }
        tags().find("name")->set_string(std::string(83, 'x'), nullptr);     // a STRING of Logix holds 82: it was cut
        REQUIRE(wait_for([&] { return log.has("writing 'name': the text has 83 characters, the address holds 82 - not written"); }));
        REQUIRE(wait_for([&] { return not_sent("name"); }));                 // (the badge on the screen)
        CHECK(not_sent("ws8"));
        CHECK(not_sent("scaled"));
        // the edges fit
        tags().find("ws8")->set_number(-128, nullptr);
        tags().find("wu16")->set_number(65535, nullptr);
        tags().find("name")->set_string(std::string(82, 'y'), nullptr);
        REQUIRE(wait_for([&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.get("WS8") == Bytes{ 0x80 } && srv.get("WU16") == le(65535, 2) && srv.get("WName") == logix_string(std::string(82, 'y')); }));
        CHECK(srv.writes == writes_before + 3);
        std::lock_guard<std::mutex> g(srv.mutex);
        CHECK(srv.get("WI16") == le(static_cast<uint16_t>(-1234), 2));      // as they were
        CHECK(srv.get("WL64") == le(static_cast<uint64_t>(-5000000000LL), 8));
        CHECK(srv.get("WU64") == le(12345678901234ull, 8));
        CHECK(srv.get("WR") == f32(1.5f));
        CHECK(srv.get("WScaled") == le(125, 2));
    }

    // "wo" without a dtype: the type is read once, then written; with a wrong dtype the PLC refuses, said with the tag
    int wonly_reads = 0;
    { std::lock_guard<std::mutex> g(srv.mutex); wonly_reads = srv.read_count["wonly"]; }
    CHECK(wonly_reads == 0);
    tags().find("wonly")->set_number(-3, nullptr);
    REQUIRE(wait_for([&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.get("WOnly") == le(static_cast<uint16_t>(-3), 2); }));
    tags().find("wonly")->set_number(4, nullptr);
    REQUIRE(wait_for([&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.get("WOnly") == le(4, 2); }));
    { std::lock_guard<std::mutex> g(srv.mutex); CHECK(srv.read_count["wonly"] == 1); }
    rt.drivers.stop_all();

    rt.tag("wrong", TagType::Int);
    cfg = enip_cfg(srv, json::parse(R"([{ "tag": "wrong", "addr": "WOnly", "access": "wo", "dtype": "dint" }])"));
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    REQUIRE(rt.wait_writable());
    tags().find("wrong")->set_number(5, nullptr);
    REQUIRE(wait_for([&] { return log.has("writing 'wrong' (WOnly): the PLC refused: general error (status 0xFF, extended 0x2107): the type in the request is not the type of the tag"); }));
    // ... the type is learned from the PLC for the next write
    tags().find("wrong")->set_number(6, nullptr);
    REQUIRE(wait_for([&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.get("WOnly") == le(6, 2); }));
    CHECK(srv.connections == 2);

    // Read Modify Write that the PLC does not know: said, the integer is not written whole instead
    rt.drivers.stop_all();
    srv.rmw = false;
    rt.tag("bit", TagType::Bool);
    REQUIRE(start(rt, enip_cfg(srv, json::parse(R"([{ "tag": "bit", "addr": "Flags.1" }])"))) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    const int w0 = srv.writes;
    REQUIRE(rt.wait_writable());
    tags().find("bit")->set_number(1, nullptr);
    REQUIRE(wait_for([&] { return log.has("writing 'bit' (Flags.1): the PLC refused: service not supported (status 0x08)"); }));
    CHECK(srv.writes == w0);
    std::lock_guard<std::mutex> g(srv.mutex);
    CHECK(srv.get("Flags") == le(0x00000021u, 4));
}

TEST_CASE("enip: writes go out in the order they were made, not in the order of the tags (#452 P8)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("GO", kCipDint); srv.add("SP", kCipDint); }
    rt.tag("online", TagType::Bool);
    // listed go first: the setpoint written before the start went out after it, and the PLC started on the old one
    Tag* go = rt.tag("go", TagType::Int);
    Tag* sp = rt.tag("sp", TagType::Int);
    json map = json::parse(R"([ { "tag": "go", "addr": "GO" }, { "tag": "sp", "addr": "SP" } ])");
    REQUIRE(start(rt, enip_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    REQUIRE(rt.wait_writable());
    auto wrote = [&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.wrote; };
    using W = decltype(srv.wrote);

    sp->set_number(42, nullptr);
    go->set_number(1, nullptr);
    REQUIRE(wait_for([&] { return wrote().size() >= 2; }));
    CHECK(wrote() == W{ "sp", "go" });      // (the fake keeps the names in small letters)
    // written again before the drivers are told: once, with the newest value, at the place of the newest write
    { std::lock_guard<std::mutex> g(srv.mutex); srv.wrote.clear(); }
    go->set_number(2, nullptr);
    sp->set_number(43, nullptr);
    go->set_number(3, nullptr);
    REQUIRE(wait_for([&] { return wrote().size() >= 2; }));
    wait_for([] { return false; }, 100);
    CHECK(wrote() == W{ "sp", "go" });      // (the fake keeps the names in small letters)
    rt.drivers.stop_all();
}

TEST_CASE("enip: write_ranges without a valid name lets nothing through")
{
    Runtime rt;
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("A", kCipDint); }
    rt.tag("online", TagType::Bool);
    rt.tag("a", TagType::Int);
    for(const json& ranges : { json::array({ "1abc", "", 5, "A-B" }), json::array(), json("A") }) {
        CAPTURE(ranges.dump());
        json cfg = enip_cfg(srv, json::parse(R"([{ "tag": "a", "addr": "A" }])"));
        cfg["write_ranges"] = ranges;
        LogCapture log;
        REQUIRE(start(rt, cfg) == 1);
        CHECK(log.has("nothing can be written"));
        CHECK(log.has("tag 'a': A is not written (outside \"write_ranges\")"));
        if(ranges.is_array()) CHECK(log.count("write_ranges: \"") == static_cast<int>(ranges.size()));
        REQUIRE(wait_for([] { return tagv("online") == 1; }));
        const int before = srv.writes;
        REQUIRE(rt.wait_writable());
        tags().find("a")->set_number(7, nullptr);
        Driver* d = rt.drivers.all().at(0);
        CHECK(put(d, "A", "7").error.find("write_ranges") != std::string::npos);
        sleep_ms(100);
        CHECK(srv.writes == before);
        rt.drivers.stop_all();
    }
}

// ================================================================ performance efficiency

TEST_CASE("enip: a Multiple Service Packet is kept within 500 bytes; a PLC without it gets one request per tag")
{
    Runtime rt;
    FakeEnipPlc srv;
    rt.tag("online", TagType::Bool);
    json map = json::array();
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        for(int i = 0; i < 120; i++) {
            // long names (40 characters, the most Logix takes) and strings: requests and replies fill up fast
            char name[64];
            std::snprintf(name, sizeof(name), "A_Rather_Long_Tag_Name_Of_Forty_Chars%03d", i);
            const bool text = i % 4 == 0;
            srv.add(name, text ? kCipStruct : kCipDint, {}, text ? kLogixStringHandle : 0);
            srv.set(name, text ? logix_string("T" + std::to_string(i)) : le(static_cast<uint32_t>(i), 4));
            const std::string t = "t" + std::to_string(i);
            if(text) rt.tag(t, std::string("")); else rt.tag(t, TagType::Int, -1);
            map.push_back({ { "tag", t }, { "addr", name } });
        }
    }
    REQUIRE(start(rt, enip_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("t119") == 119 && tags_str("t0") == "T0" && tags_str("t116") == "T116"; }));
    sleep_ms(100);
    CHECK(srv.too_long == 0);
    size_t longest = 0;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        for(const Bytes& f : srv.frames) longest = std::max(longest, f.size());
    }
    CHECK(longest <= 500);
    CHECK(longest > 400);                                               // (and the room is used)
    const int m0 = srv.multiples, msg0 = srv.messages;
    REQUIRE(wait_for([&] { return srv.messages >= msg0 + 40; }));
    // a request carries about 500 / 48 = 10 Read Tags of these names; a reply about 500 / 98 = 5 strings or 40 DINTs
    const double per_round = 1.0 * (srv.messages - msg0) / std::max(1, srv.multiples - m0);
    CHECK(per_round == doctest::Approx(1.0).epsilon(0.05));             // all of them are Multiple Service Packets
    rt.drivers.stop_all();

    // without the Multiple Service Packet: said once, one request per tag, all are read
    srv.multiple = false;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.frames.clear();
        for(int i = 1; i < 120; i += 2) {
            char name[64];
            std::snprintf(name, sizeof(name), "A_Rather_Long_Tag_Name_Of_Forty_Chars%03d", i);
            srv.set(name, le(static_cast<uint32_t>(i + 1000), 4));
        }
    }
    LogCapture log;
    REQUIRE(start(rt, enip_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("t119") == 1119 && tagv("t1") == 1001; }, 5000));
    const int r0 = srv.reads, msg1 = srv.messages;
    REQUIRE(wait_for([&] { return srv.reads >= r0 + 240; }, 5000));
    CHECK(srv.messages - msg1 == doctest::Approx(srv.reads - r0).epsilon(0.02));
    CHECK(log.count("Multiple Service Packet") == 0);                   // (an INFO, not a warning)
    CHECK(srv.too_long == 0);
}

TEST_CASE("enip: array elements near each other are one Read Tag; a missing one does not take its neighbours")
{
    Runtime rt;
    FakeEnipPlc srv;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.add("Data", kCipDint, { 300 });
        for(uint32_t i = 0; i < 300; i++) srv.set("Data", le(i * 10, 4), i);
        srv.add("Short", kCipInt, { 5 });
        for(uint32_t i = 0; i < 5; i++) srv.set("Short", le(i + 1, 2), i);
    }
    rt.tag("online", TagType::Bool);
    json map = json::array();
    for(int i = 0; i < 300; i += 2) { const std::string n = "d" + std::to_string(i); rt.tag(n, TagType::Int); map.push_back({ { "tag", n }, { "addr", "Data[" + std::to_string(i) + "]" } }); }
    for(int i = 0; i < 8; i++) { const std::string n = "s" + std::to_string(i); rt.tag(n, TagType::Int, -1); map.push_back({ { "tag", n }, { "addr", "Short[" + std::to_string(i) + "]" } }); }
    LogCapture log;
    REQUIRE(start(rt, enip_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("d298") == 2980 && tagv("s4") == 5; }));
    // Data: 299 elements of 4 bytes, in parts of at most (500 - 16) / 4 = 121: three Read Tags of several
    // elements; Short[0..4] one more (and the three that are not there, which the fake PLC does not count)
    Driver* d = rt.drivers.all().at(0);
    int reads = 0;
    for(int k = 0; k < 5; k++) {
        uint64_t p = d->link_polls();
        while(d->link_polls() == p) std::this_thread::yield();
        p = d->link_polls();
        const int r0 = srv.reads;
        while(d->link_polls() == p) std::this_thread::yield();
        reads = srv.reads - r0;
    }
    CHECK(reads == 4);
    // Short[5] .. Short[7] are not there: the five that are, read one by one, keep their values
    CHECK(tagv("s0") == 1);
    CHECK(tagv("s4") == 5);
    CHECK(tagv("s5") == -1);
    CHECK(tagv("s7") == -1);
    CHECK(log.count("reading Short[5]: the PLC refused: general error (status 0xFF, extended 0x2105)") == 1);
    CHECK(log.count("reading Short[") == 3);
    { std::lock_guard<std::mutex> g(srv.mutex); srv.set("Data", le(5, 4), 150); }
    REQUIRE(wait_for([] { return tagv("d150") == 5; }));
    // the array gets shorter (a download): the Read Tag of Short[0..4] is refused; its elements are read
    // one by one again, those that are still there keep coming
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        FTag& t = srv.tag("Short");
        t.dims = { 3 };
        t.data.resize(6);
        srv.set("Short", le(9, 2), 0);
    }
    REQUIRE(wait_for([] { return tagv("s0") == 9; }));
    REQUIRE(wait_for([&] { return log.has("reading Short[3]: the PLC refused") && log.has("reading Short[4]: the PLC refused"); }));
    CHECK(tagv("s4") == 5);
    CHECK(srv.too_long == 0);
}

TEST_CASE("enip: 1000 tags are read in a few requests")
{
    Runtime rt;
    FakeEnipPlc srv;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.add("Data", kCipDint, { 800 });
        srv.set("Data", le(42, 4), 799);
        for(int i = 0; i < 100; i++) { char n[16]; std::snprintf(n, sizeof(n), "R_%03d", i); srv.add(n, kCipReal); srv.set(n, f32(0.5f * static_cast<float>(i))); }
        for(int i = 0; i < 4; i++) srv.add("Bits_" + std::to_string(i), kCipDint);
        srv.set("Bits_3", le(0x80000000u, 4));
    }
    rt.tag("online", TagType::Bool);
    json map = json::array();
    for(int i = 0; i < 800; i++) { std::string n = "w" + std::to_string(i); rt.tag(n, TagType::Int); map.push_back({ { "tag", n }, { "addr", "Data[" + std::to_string(i) + "]" } }); }
    for(int i = 0; i < 100; i++) { char a[16]; std::snprintf(a, sizeof(a), "R_%03d", i); std::string n = "f" + std::to_string(i); rt.tag(n, TagType::Float); map.push_back({ { "tag", n }, { "addr", a } }); }
    for(int i = 0; i < 100; i++) { std::string n = "b" + std::to_string(i); rt.tag(n, TagType::Bool); map.push_back({ { "tag", n }, { "addr", "Bits_" + std::to_string(i / 32) + "." + std::to_string(i % 32) } }); }
    json cfg = enip_cfg(srv, map);
    cfg["poll_ms"] = 60;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("w799") == 42 && tagv("f99") == doctest::Approx(49.5); }, 5000));
    Driver* d = rt.drivers.all().at(0);
    // one round: from the first request reaching the PLC to the driver having put the 1000 values into the tags
    std::vector<int64_t> cycles;
    int requests = 0;
    for(int k = 0; k < 20; k++) {
        uint64_t p = d->link_polls();
        while(d->link_polls() == p) std::this_thread::yield();          // a round ended: the driver waits for the next
        p = d->link_polls();
        const int m0 = srv.messages;
        srv.cycle_start_us = 0;
        while(d->link_polls() == p) std::this_thread::yield();
        cycles.push_back(now_us() - srv.cycle_start_us);
        requests = srv.messages - m0;
    }
    std::sort(cycles.begin(), cycles.end());
    // Data: 800 DINTs in Read Tags of 121; 100 REALs (14 bytes each way) and 4 DINTs for the 100 bits: 10 requests
    CHECK(requests <= 10);
    CHECK(cycles[cycles.size() / 2] < 200000);
    MESSAGE("1000 tags (800 array elements, 100 REALs, 100 bits): " << requests << " requests per round, a round takes "
            << cycles[cycles.size() / 2] / 1000.0 << " ms (median of 20; " << cycles.front() / 1000.0 << " .. " << cycles.back() / 1000.0 << " ms)");
    CHECK(srv.too_long == 0);
    rt.drivers.stop_all();
}

// ================================================================ reliability

TEST_CASE("enip: a tag that is not there does not stop the others; a refused request does not drop the connection")
{
    Runtime rt;
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("Good", kCipDint); srv.set("Good", le(1, 4)); srv.add("Arr", kCipInt, { 4 }); srv.add("Secret", kCipDint).refuse = 0x0F; }
    rt.tag("online", TagType::Bool);
    for(const char* n : { "good", "nope", "beyond", "secret" }) rt.tag(n, TagType::Int, -1);
    json map = json::parse(R"([
        { "tag": "good", "addr": "Good" }, { "tag": "nope", "addr": "No_Such_Tag" }, { "tag": "beyond", "addr": "Arr[9]" }, { "tag": "secret", "addr": "Secret" }
    ])");
    LogCapture log;
    REQUIRE(start(rt, enip_cfg(srv, map)) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("good") == 1; }));
    { std::lock_guard<std::mutex> g(srv.mutex); srv.set("Good", le(3, 4)); }
    REQUIRE(wait_for([] { return tagv("good") == 3; }));
    CHECK(tagv("nope") == -1);                                          // left as they were
    CHECK(tagv("beyond") == -1);
    CHECK(tagv("secret") == -1);
    CHECK(srv.connections == 1);
    // ... and they say that they do not hold the machine's value: greyed, their alarms "not checked" (review 4, SAF11)
    for(const char* n : { "nope", "beyond", "secret" }) { CAPTURE(n); CHECK(tags().find(n)->device_refused()); }
    CHECK_FALSE(tags().find("good")->device_refused());
    // said once each, with the tag and the reason in words
    CHECK(log.count("reading No_Such_Tag: the PLC refused: path segment error: no tag of that name, or a member it does not have (status 0x04, extended 0x0000)") == 1);
    CHECK(log.count("reading Arr[9]: the PLC refused: general error (status 0xFF, extended 0x2105): the elements go beyond the end of the tag") == 1);
    CHECK(log.count("reading Secret: the PLC refused: privilege violation") == 1);
    // the tag appears (a download): it is read
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("No_Such_Tag", kCipDint); srv.set("No_Such_Tag", le(9, 4)); }
    REQUIRE(wait_for([] { return tagv("nope") == 9; }));
    CHECK_FALSE(tags().find("nope")->device_refused());

    // every message refused by the Message Router: the values stay, the connection stays, said once
    srv.refuse_all = 0x02;
    srv.multiple = false;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.set("Good", le(4, 4)); }
    const int before = srv.messages;
    REQUIRE(wait_for([&] { return srv.messages > before + 20; }));
    tags().dispatch(false);
    CHECK(tagv("online") == 1);
    CHECK(tagv("good") == 3);
    CHECK(tags().find("good")->device_refused());                       // (a value read before: not the present one)
    CHECK(srv.connections == 1);
    CHECK(log.count("reading Good: the PLC refused: resource unavailable") == 1);
    // a write that is refused is told with the tag
    REQUIRE(rt.wait_writable());
    tags().find("good")->set_number(50, nullptr);
    REQUIRE(wait_for([&] { return log.has("writing 'good' (Good): the PLC refused: resource unavailable (the controller is busy) (status 0x02)"); }));
    srv.refuse_all = 0;
    REQUIRE(wait_for([] { return tagv("good") == 4; }));
    CHECK_FALSE(tags().find("good")->device_refused());

    // the encapsulation refuses a message (a status other than "invalid session"): the session goes on
    srv.encap_status = 0x0003;
    REQUIRE(wait_for([&] { return log.has("the device refused the message: badly formed data in the command (encapsulation status 0x0003)"); }));
    srv.encap_status = 0;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.set("Good", le(5, 4)); }
    REQUIRE(wait_for([] { return tagv("good") == 5; }));
    CHECK(srv.connections == 1);
    CHECK(log.count("communication error") == 0);
}

TEST_CASE("enip: silence, an answer to another request, damaged answers and a dropped connection: offline, then back")
{
    Runtime rt;
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("V", kCipDint); srv.set("V", le(1, 4)); srv.add("W", kCipDint); }
    rt.tag("online", TagType::Bool);
    rt.tag("v", TagType::Int);
    rt.tag("w", TagType::Int);
    REQUIRE(start(rt, enip_cfg(srv, json::parse(R"([{ "tag": "v", "addr": "V" }, { "tag": "w", "addr": "W" }])"))) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("v") == 1; }));

    using Answer = std::function<Bytes(const Bytes&, const Bytes&)>;
    auto ctx = [](const Bytes& h) { return Bytes(h.begin() + 12, h.begin() + 20); };
    // the reply to the Multiple Service Packet of the two Read Tags, with V = 99
    const Bytes read99{ 0xCC, 0x00, 0x00, 0x00, 0xC4, 0x00, 0x63, 0x00, 0x00, 0x00 };
    const Bytes msp99 = FakeEnipPlc::reply(0x0A, 0, cat({ { 0x02, 0x00, 0x06, 0x00, 0x10, 0x00 }, read99, read99 }));
    auto session = [&] { return srv.session(); };
    const std::vector<std::pair<const char*, Answer>> faults = {
        { "silence", [](const Bytes&, const Bytes&) { return Bytes{ 0xAA }; } },
        { "an answer to another request", [&](const Bytes& h, const Bytes&) { Bytes c = ctx(h); c[0]++; return FakeEnipPlc::rr_reply(session(), c, msp99); } },
        { "an answer in another session", [&](const Bytes& h, const Bytes&) { return FakeEnipPlc::rr_reply(session() + 1, ctx(h), msp99); } },
        { "an answer to another command", [&](const Bytes& h, const Bytes&) { Bytes a = FakeEnipPlc::rr_reply(session(), ctx(h), msp99); a[0] = 0x70; return a; } },
        { "invalid session handle", [&](const Bytes& h, const Bytes&) { Bytes a(h.begin(), h.end()); a[2] = a[3] = 0; a[8] = 0x64; return a; } },
        { "a length of 65535", [&](const Bytes& h, const Bytes&) { Bytes a = FakeEnipPlc::rr_reply(session(), ctx(h), msp99); a[2] = a[3] = 0xFF; return a; } },
        { "a CPF of one item", [&](const Bytes& h, const Bytes&) { Bytes a = FakeEnipPlc::rr_reply(session(), ctx(h), msp99); a[30] = 1; return a; } },
        { "a data item longer than the answer", [&](const Bytes& h, const Bytes&) { Bytes a = FakeEnipPlc::rr_reply(session(), ctx(h), msp99); a[38] = 0xFF; return a; } },
        { "a reply to another service", [&](const Bytes& h, const Bytes&) { return FakeEnipPlc::rr_reply(session(), ctx(h), FakeEnipPlc::reply(0x0E, 0, { 1, 2 })); } },
        { "a request instead of a reply", [&](const Bytes& h, const Bytes& cip) { return FakeEnipPlc::rr_reply(session(), ctx(h), cip); } },
        { "a reply cut off", [&](const Bytes& h, const Bytes&) { return FakeEnipPlc::rr_reply(session(), ctx(h), { 0x8A, 0x00 }); } },
        { "another number of replies", [&](const Bytes& h, const Bytes&) { return FakeEnipPlc::rr_reply(session(), ctx(h), FakeEnipPlc::reply(0x0A, 0, cat({ { 0x01, 0x00, 0x04, 0x00 }, read99 }))); } },
        { "an offset beyond the end", [&](const Bytes& h, const Bytes&) { return FakeEnipPlc::rr_reply(session(), ctx(h), FakeEnipPlc::reply(0x0A, 0, cat({ { 0x02, 0x00, 0x06, 0x00, 0x60, 0x00 }, read99, read99 }))); } },
        { "a reply in it to another service", [&](const Bytes& h, const Bytes&) { Bytes r = read99; r[0] = 0xCD; return FakeEnipPlc::rr_reply(session(), ctx(h), FakeEnipPlc::reply(0x0A, 0, cat({ { 0x02, 0x00, 0x06, 0x00, 0x10, 0x00 }, r, r }))); } },
        { "a DINT of 2 bytes", [&](const Bytes& h, const Bytes&) { const Bytes r{ 0xCC, 0x00, 0x00, 0x00, 0xC4, 0x00, 0x63, 0x00 }; return FakeEnipPlc::rr_reply(session(), ctx(h), FakeEnipPlc::reply(0x0A, 0, cat({ { 0x02, 0x00, 0x06, 0x00, 0x0E, 0x00 }, r, r }))); } },
        { "another protocol", [](const Bytes&, const Bytes&) { return str("HTTP/1.1 400 Bad Request\r\n\r\n"); } },
        { "a dropped connection", [](const Bytes&, const Bytes&) { return Bytes{ 0xEE }; } },
    };
    int value = 1;
    for(const auto& fault : faults) {
        const char* what = fault.first;
        CAPTURE(what);
        const int connections = srv.connections;
        { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = fault.second; }
        REQUIRE(wait_for([] { return tagv("online") == 0; }, 3000));
        CHECK(tagv("v") == value);                                      // nothing of the damaged answer reached the tag
        value++;
        { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = nullptr; srv.set("V", le(static_cast<uint32_t>(value), 4)); }
        REQUIRE(wait_for([&] { return tagv("online") == 1 && tagv("v") == value; }, 12000));
        CHECK(srv.connections > connections);
    }
}

TEST_CASE("enip: a device that refuses or ignores the session keeps the driver offline, and it stops promptly")
{
    Runtime rt;
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("V", kCipDint); srv.set("V", le(7, 4)); }
    srv.refuse_register = 0x69;
    rt.tag("online", TagType::Bool, 1);
    rt.tag("v", TagType::Int);
    LogCapture log;
    REQUIRE(start(rt, enip_cfg(srv, json::parse(R"([{ "tag": "v", "addr": "V" }])"))) == 1);
    REQUIRE(wait_for([&] { return srv.connections >= 2 && tagv("online") == 0; }, 5000));
    CHECK(srv.messages == 0);
    CHECK(log.count("the device refused the session: the protocol version is not supported (encapsulation status 0x0069)") == 1);     // said once, tried again and again
    uint32_t t0 = millis();
    rt.drivers.stop_all();
    CHECK(millis() - t0 < 1500);

    // no answer to RegisterSession at all
    srv.refuse_register = 0;
    srv.deaf = true;
    REQUIRE(start(rt, enip_cfg(srv, json::parse(R"([{ "tag": "v", "addr": "V" }])"))) == 1);
    const int before = srv.connections;
    REQUIRE(wait_for([&] { return srv.connections >= before + 2; }, 5000));
    CHECK(tagv("online") == 0);
    CHECK(log.has("no answer to RegisterSession (is this an EtherNet/IP device?)"));
    // it answers at last
    srv.deaf = false;
    REQUIRE(wait_for([] { return tagv("online") == 1 && tagv("v") == 7; }, 12000));
    t0 = millis();
    rt.drivers.stop_all();
    CHECK(millis() - t0 < 1500);
}

TEST_CASE("enip: the flow's classification - CIP status, encapsulation status and a failed route refused, 0x0064 / wrong context / session / command / service / damaged broken, silence no answer, re-plans no error")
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
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("V", kCipDint); srv.set("V", le(5, 4)); srv.add("W", kCipInt); srv.set("W", le(42, 2)); }
    rt.tag("online", TagType::Bool);
    Tag* v = rt.tag("v", TagType::Int);
    Tag* w = rt.tag("w", TagType::Int);
    json cfg = enip_cfg(srv, json::parse(R"([ { "tag": "v", "addr": "V" }, { "tag": "w", "addr": "W" } ])"));
    cfg["reconnect_ms"] = 100;
    cfg["timeout_ms"] = 300;
    REQUIRE(start(rt, cfg) == 1);
    Driver* d = rt.drivers.all().at(0);
    REQUIRE(wait_for([&] { return v->get_number() == 5 && w->get_number() == 42 && tagv("online") == 1; }));
    auto answer_with = [&](std::function<Bytes(const Bytes&, const Bytes&)> f) { std::lock_guard<std::mutex> g(srv.mutex); srv.override_answer = std::move(f); };
    auto ctx = [](const Bytes& h) { return Bytes(h.begin() + 12, h.begin() + 20); };
    // the reply to the Multiple Service Packet of the two Read Tags, with V = 99 and W = 99
    const Bytes msp99 = FakeEnipPlc::reply(0x0A, 0, cat({ { 0x02, 0x00, 0x06, 0x00, 0x10, 0x00 },
                                                          { 0xCC, 0x00, 0x00, 0x00, 0xC4, 0x00, 0x63, 0x00, 0x00, 0x00 },
                                                          { 0xCC, 0x00, 0x00, 0x00, 0xC3, 0x00, 0x63, 0x00 } }));
    // the connection is given up for `why` while doing `what` (one log line naming it), and a new one reads again
    auto lost_for = [&](const std::string& what, const std::string& why, std::function<void()> on, std::function<void()> off) {
        CAPTURE(why);
        const std::string line = "communication error (" + what + ": " + why + ")";
        const int c0 = srv.connections;
        const int l0 = lines_with(line);
        on();
        REQUIRE(wait_for([&] { return lines_with(line) > l0; }, 5000));
        CHECK(lines_with(line) == l0 + 1);
        CHECK(v->get_number() == 5);                         // (nothing of what came reached the tag)
        off();
        REQUIRE(wait_for([&] { return srv.connections > c0 && tagv("online") == 1 && !v->device_refused(); }, 5000));
    };
    // a refusal: greyed, said once, the same connection, no communication error
    auto refused_for = [&](std::function<void(bool)> refuse, const char* text) {
        CAPTURE(text);
        const int c0 = srv.connections;
        refuse(true);
        // (the tags are greyed and the line said one after the other, on the driver's thread: wait for both - #585)
        REQUIRE(wait_for([&] { return v->device_refused() && w->device_refused() && lines_with(text) >= 1; }));
        CHECK(lines_with(text) == 1);                        // said once, not at every read
        wait_for([] { return false; }, 200);
        CHECK(lines_with(text) == 1);
        CHECK(lines_with("communication error") == 0);
        CHECK(srv.connections == c0);
        CHECK(tagv("online") == 1);
        refuse(false);
        { std::lock_guard<std::mutex> g(srv.mutex); srv.set("V", le(6, 4)); }
        REQUIRE(wait_for([&] { return v->get_number() == 6 && !v->device_refused() && !w->device_refused(); }));
        CHECK(srv.connections == c0);
    };

    SUBCASE("a CIP general status: Refused") {
        refused_for([&](bool on) { srv.refuse_all = on ? 0x02 : 0; }, "reading V: the PLC refused: resource unavailable");
    }
    SUBCASE("an encapsulation status other than 0x0064: Refused") {
        refused_for([&](bool on) { srv.encap_status = on ? 0x0003 : 0; }, "the device refused the message: badly formed data in the command (encapsulation status 0x0003)");
    }
    SUBCASE("the route failed (the Unconnected Send's own answer): Refused (decided in #483), also a write") {
        refused_for([&](bool on) { std::lock_guard<std::mutex> g(srv.mutex); srv.route = on ? Bytes{ 0x01, 0x04 } : Bytes{ 0x01, 0x00 }; },
                    "the route \"1,0\" to the controller failed: connection failure (status 0x01, extended 0x0312)");
        REQUIRE(rt.wait_writable());
        { std::lock_guard<std::mutex> g(srv.mutex); srv.route = { 0x01, 0x04 }; }
        w->set_number(7, nullptr);
        tags().dispatch(false);
        REQUIRE(wait_for([&] { return lines_with("writing 'w' (W): the PLC refused: the route \"1,0\" to the controller failed") == 1; }));
        CHECK(lines_with("communication error") == 0);
        { std::lock_guard<std::mutex> g(srv.mutex); srv.route = { 0x01, 0x00 }; CHECK(srv.writes == 0); }
    }
    SUBCASE("0x0064 invalid session: Broken (a new connection and session)") {
        const int sessions = srv.sessions;
        lost_for("reading", "invalid session handle (encapsulation status 0x0064)", [&] { srv.encap_status = 0x0064; }, [&] { srv.encap_status = 0; });
        CHECK(srv.sessions > sessions);
    }
    SUBCASE("0x0064 to a write: Broken too") {
        REQUIRE(rt.wait_writable());
        lost_for("writing", "invalid session handle (encapsulation status 0x0064)", [&] {
            answer_with([&](const Bytes& h, const Bytes& cip) { if(cip[0] != 0x4D) return Bytes{}; Bytes a(h.begin(), h.end()); a[2] = a[3] = 0; a[8] = 0x64; return a; });
            w->set_number(7, nullptr);
            tags().dispatch(false);
        }, [&] { answer_with(nullptr); });
    }
    SUBCASE("the answer to another request (sender context): Broken, at once") {
        const uint32_t t0 = millis();
        lost_for("reading", "answer to another request", [&] {
            answer_with([&](const Bytes& h, const Bytes&) { Bytes c = ctx(h); c[0]++; return FakeEnipPlc::rr_reply(srv.session(), c, msp99); });
        }, [&] { answer_with(nullptr); });
        CHECK(millis() - t0 < 2000);
    }
    SUBCASE("an answer in another session / to another command / to another service: Broken") {
        lost_for("reading", "answer in another session", [&] {
            answer_with([&](const Bytes& h, const Bytes&) { return FakeEnipPlc::rr_reply(srv.session() + 1, ctx(h), msp99); });
        }, [&] { answer_with(nullptr); });
        lost_for("reading", "answer to another command (0x0070)", [&] {
            answer_with([&](const Bytes& h, const Bytes&) { Bytes a = FakeEnipPlc::rr_reply(srv.session(), ctx(h), msp99); a[0] = 0x70; return a; });
        }, [&] { answer_with(nullptr); });
        lost_for("reading", "answer to another service (0x8E)", [&] {
            answer_with([&](const Bytes& h, const Bytes&) { return FakeEnipPlc::rr_reply(srv.session(), ctx(h), FakeEnipPlc::reply(0x0E, 0, { 1, 2 })); });
        }, [&] { answer_with(nullptr); });
    }
    SUBCASE("an answer that cannot be parsed: Broken") {
        const int c0 = srv.connections;
        answer_with([&](const Bytes& h, const Bytes&) { return FakeEnipPlc::rr_reply(srv.session(), ctx(h), { 0x8A, 0x00 }); });
        REQUIRE(wait_for([&] { return lines_with("communication error (reading: ") > 0; }, 5000));
        answer_with(nullptr);
        REQUIRE(wait_for([&] { return srv.connections > c0 && tagv("online") == 1; }, 5000));
        CHECK(v->get_number() == 5);
    }
    SUBCASE("no answer within timeout_ms: NoAnswer") {
        const uint32_t t0 = millis();
        lost_for("reading", "timeout", [&] { answer_with([](const Bytes&, const Bytes&) { return Bytes{ 0xAA }; }); }, [&] { answer_with(nullptr); });
        CHECK(millis() - t0 >= 250);                        // (waited for timeout_ms: 300)
    }
    SUBCASE("the connection closed by the PLC: Broken") {
        lost_for("reading", "connection closed", [&] { answer_with([](const Bytes&, const Bytes&) { return Bytes{ 0xEE }; }); }, [&] { answer_with(nullptr); });
    }
    SUBCASE("no Multiple Service Packet (08) and a reply too long (11): a new plan, not an error") {
        const int c0 = srv.connections;
        const uint64_t polls = d->link_polls();
        // 11 to the Multiple Service Packet twice: smaller packets (the round is done again, nothing greyed)
        std::atomic<int> eleven{ 2 };
        answer_with([&](const Bytes& h, const Bytes& cip) {
            if(cip[0] != 0x0A || eleven <= 0) return Bytes{};
            eleven--;
            return FakeEnipPlc::rr_reply(srv.session(), ctx(h), FakeEnipPlc::reply(0x0A, 0x11));
        });
        REQUIRE(wait_for([&] { return eleven == 0; }));
        answer_with(nullptr);
        srv.multiple = false;
        { std::lock_guard<std::mutex> g(srv.mutex); srv.set("V", le(8, 4)); }
        REQUIRE(wait_for([&] { return v->get_number() == 8 && d->link_polls() > polls + 3; }));
        CHECK(lines_with("does not take the Multiple Service Packet") == 1);
        CHECK(lines_with("communication error") == 0);
        CHECK(lines_with("the PLC refused") == 0);
        CHECK_FALSE(v->device_refused());
        CHECK_FALSE(w->device_refused());
        CHECK(srv.connections == c0);
        CHECK(tagv("online") == 1);
        const int multiples = srv.multiples;
        wait_for([] { return false; }, 200);
        CHECK(srv.multiples == multiples);                  // (one request per tag from then on)
    }
    rt.drivers.stop_all();
}

TEST_CASE("enip: writes made without a connection are not sent when it comes back")
{
    Runtime rt;
    FakeEnipPlc srv;
    srv.deaf = true;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("T", kCipInt, { 3000 }); }
    rt.tag("online", TagType::Bool);
    json map = json::array();
    for(int i = 0; i < 3000; i++) { std::string n = "t" + std::to_string(i); rt.tag(n, TagType::Int); map.push_back({ { "tag", n }, { "addr", "T[" + std::to_string(i) + "]" }, { "access", "wo" }, { "dtype", "int" } }); }
    LogCapture log;
    REQUIRE(start(rt, enip_cfg(srv, map)) == 1);
    Tag* t0 = tags().find("t0");
    for(int i = 1; i <= 2000; i++) { t0->set_number(i, nullptr); tags().dispatch(false); }           // one tag, again and again
    for(int i = 1; i < 3000; i++) tags().find("t" + std::to_string(i))->set_number(i, nullptr);     // more tags than there is room for
    tags().dispatch(false);
    t0->set_number(4321, nullptr);
    tags().dispatch(false);
    // (they were kept and sent when the link came back - a button press seconds late, old setpoints in order)
    CHECK(log.count("not connected") == 1);                              // said once
    srv.deaf = false;
    REQUIRE(wait_for([] { return tagv("online") == 1; }, 20000));
    sleep_ms(600);
    CHECK(srv.writes == 0);
    tags().find("t5")->set_number(55, nullptr);                         // a write now, with the connection, goes
    tags().dispatch(false);
    REQUIRE(wait_for([&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.get("T", 5) == le(55, 2); }, 5000));
}

TEST_CASE("enip: configuration: what is wrong is said with the tag and the address")
{
    Runtime rt;
    rt.tag("a", TagType::Int);
    rt.tag("b", TagType::Bool);
    // no host, no map: no driver
    json none = json::array({ json{ { "type", "enip" }, { "map", json::array() } } });
    CHECK(rt.drivers.load(&none) == 0);
    json nomap = json::array({ json{ { "type", "ethernet_ip" }, { "host", "127.0.0.1" } } });
    CHECK(rt.drivers.load(&nomap) == 0);
    // (each is there as a driver that does not run: a lost connection with its reason - review 6, Q2-3)
    REQUIRE(rt.drivers.all().size() == 2);
    for(Driver* d : rt.drivers.all()) CHECK((d->parked() && driver_parked_text(d->parked_why()) == "Not started: its settings cannot be used"));
    rt.drivers.stop_all();

    // --check reads the settings without connecting: every wrong row is named
    json map = json::parse(R"([
        { "tag": "nope", "addr": "Tank_Level" },
        { "tag": "a", "addr": "1abc" },
        { "tag": "a", "addr": "Values[3" },
        { "tag": "b", "addr": "Flags.64" },
        { "tag": "a", "addr": "Level", "dtype": "wrong" },
        { "tag": "b", "addr": "Flags.1", "dtype": "dint" },
        { "tag": "a", "addr": "Count", "access": "rw" }
    ])");
    json cfg = json{ { "type", "enip" }, { "host", "10.0.0.1" }, { "status_tag", "ghost" }, { "path", "15,0" }, { "write_ranges", json::array({ "Setpoint" }) }, { "map", map } };
    {
        LogCapture log;
        json arr = json::array({ cfg });
        rt.drivers.check(&arr);
        CHECK(log.has("enip: unknown status_tag 'ghost'"));
        CHECK(log.has("enip: route \"15,0\": a port is 1..14"));
        CHECK(log.has("enip: unknown tag 'nope'"));
        CHECK(log.has("enip: tag 'a': \"1abc\": not a tag name"));
        CHECK(log.has("enip: tag 'a': \"Values[3\": an array index ends with \"]\""));
        CHECK(log.has("enip: tag 'b': \"Flags.64\": a bit is 0..63"));
        CHECK(log.has("enip: tag 'a': unknown dtype 'wrong' ignored"));
        CHECK(log.has("enip: tag 'b': Flags.1 is a bit, dtype 'dint' ignored"));
        CHECK(log.has("enip: tag 'a': Count is not written (outside \"write_ranges\")"));
        CHECK(rt.drivers.all().empty());
    }
    {
        LogCapture log;
        json bad = cfg;
        bad.erase("path");
        bad["slot"] = 300;
        json arr = json::array({ bad });
        rt.drivers.check(&arr);
        CHECK(log.has("enip: \"slot\" is 0..255"));
        bad.erase("slot");
        bad["path"] = 5;
        arr = json::array({ bad });
        rt.drivers.check(&arr);
        CHECK(log.has("enip: \"path\" is a text like \"1,0\""));
    }

    // at a start the wrong rows are left out, the rest works
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("Level", kCipDint); srv.set("Level", le(11, 4)); }
    cfg = enip_cfg(srv, json::parse(R"([
        { "tag": "nope", "addr": "Level" }, { "tag": "a", "addr": "1abc" }, { "tag": "b", "addr": "Flags.64" },
        { "tag": "a", "addr": "Level", "dtype": "wrong" }
    ])"));
    cfg.erase("status_tag");
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("a") == 11; }));
    std::lock_guard<std::mutex> g(srv.mutex);
    CHECK(srv.read_count.size() == 1);
}

// ================================================================ addresses without a tag (System > Addresses)

TEST_CASE("enip: a tag without a row is read and written, the PLC's refusal is told")
{
    Runtime rt;
    FakeEnipPlc srv;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.add("Values", kCipInt, { 10 });
        for(uint32_t i = 0; i < 10; i++) srv.set("Values", le(static_cast<uint16_t>(i * 100 - 200), 2), i);
        srv.add("Level", kCipReal); srv.set("Level", f32(1.5f));
        srv.add("Count", kCipDint); srv.set("Count", le(0xFFFFFFFEu, 4));
        srv.add("Flags", kCipDint); srv.set("Flags", le(0x0Au, 4));
        srv.add("Name", kCipStruct, {}, kLogixStringHandle); srv.set("Name", logix_string("ABC"));
        srv.add("Run", kCipBool);
        srv.add("Small", kCipSint);
        srv.add("U", kCipUint);
        srv.add("Big", kCipLint);
        srv.add("Motor", kCipStruct, {}, 0x1234).size = 0;
        srv.add("Tagged", kCipDint);
    }
    rt.tag("online", TagType::Bool);
    rt.tag("t", TagType::Int);
    json cfg = enip_cfg(srv, json::parse(R"([ { "tag": "t", "addr": "Tagged" } ])"));
    cfg["write_ranges"] = json::array({ "Values", "Level", "Count", "Flags", "Name", "Run", "Small", "U", "Big", "Motor", "No_Such_Tag" });
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    Driver* d = rt.drivers.all().at(0);
    REQUIRE(d->device_access());
    CHECK(d->device_help().find("Values[3]") != std::string::npos);

    // the type is the PLC's; several elements of an array one after the other
    DeviceResult r = ask(d, "Values[3]");
    CHECK(r.ok);
    CHECK(r.values == Strings{ "100" });
    CHECK(ask(d, "values[1]", "", 3).values == Strings{ "-100", "0", "100" });
    CHECK(ask(d, "Values[0]", "hex", 2).values == Strings{ "FF38", "FF9C" });
    CHECK(ask(d, "Level").values == Strings{ "1.5" });
    CHECK(ask(d, "Count").values == Strings{ "-2" });
    CHECK(ask(d, "Count", "hex").values == Strings{ "FFFFFFFE" });
    CHECK(ask(d, "Count", "uint32").values == Strings{ "-2" });         // (the PLC's type counts, not the one picked)
    CHECK(ask(d, "Name").values == Strings{ "ABC" });
    CHECK(ask(d, "Flags.1", "", 4).values == Strings{ "1", "0", "1", "0" });
    CHECK(ask(d, "Flags.30", "", 4).values == Strings{ "0", "0" });     // (as far as the integer goes)

    // writes, in the PLC's type
    CHECK(put(d, "Values[4]", "-5").ok);
    CHECK(put(d, "Values[5]", "7fff", "hex").ok);
    CHECK(put(d, "Level", "2.25").ok);
    CHECK(put(d, "Count", "0xDEADBEEF").ok);
    CHECK(put(d, "Name", "HELLO WORLD").ok);
    CHECK(put(d, "Run", "on").ok);
    CHECK(put(d, "Small", "-128").ok);
    CHECK(put(d, "U", "65535").ok);
    CHECK(put(d, "Big", "-9000000000").ok);
    CHECK(put(d, "Flags.0", "1").ok);
    CHECK(put(d, "Flags.3", "0").ok);
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        CHECK(srv.get("Values", 4) == le(static_cast<uint16_t>(-5), 2));
        CHECK(srv.get("Values", 5) == le(0x7FFF, 2));
        CHECK(srv.get("Level") == f32(2.25f));
        CHECK(srv.get("Count") == le(0xDEADBEEFu, 4));
        CHECK(srv.get("Name") == logix_string("HELLO WORLD"));
        CHECK(srv.get("Run") == Bytes{ 1 });
        CHECK(srv.get("Small") == Bytes{ 0x80 });
        CHECK(srv.get("U") == le(65535, 2));
        CHECK(srv.get("Big") == le(static_cast<uint64_t>(-9000000000LL), 8));
        CHECK(srv.get("Flags") == le(0x03u, 4));
    }

    // what is wrong with the value is said (after one read that tells the type, nothing is written)
    const int w0 = srv.writes;
    CHECK(put(d, "Values[4]", "abc").error == "not a value for INT");
    CHECK(put(d, "Values[4]", "40000").error == "INT takes -32768 .. 32767");
    CHECK(put(d, "Small", "200").error == "SINT takes -128 .. 127");
    CHECK(put(d, "U", "-1").error == "UINT takes 0 .. 65535");
    CHECK(put(d, "U", "10000", "hex").error == "in hexadecimal, UINT takes 0 .. FFFF");
    CHECK(put(d, "Level", "1e400").error == "not a value for REAL");
    CHECK(put(d, "Run", "2").error == "not a value for BOOL");
    CHECK(put(d, "Flags.0", "2").error == "a bit is written with 0 or 1");
    CHECK(put(d, "Level.1", "1").error == "a bit is a bit of an integer (Level: REAL)");
    CHECK(put(d, "Motor", "1").error == "Motor is a structure (handle 0x1234): write one of its members");
    CHECK(put(d, "Other", "1").error == "not written: outside \"write_ranges\"");
    CHECK(ask(d, "1abc").error.find("not a tag name") != std::string::npos);
    CHECK(ask(d, "Motor").error == "Motor is a structure (handle 0x1234): name one of its members");
    CHECK(srv.writes == w0);

    // what the PLC refuses is told in words; the tags go on
    r = ask(d, "No_Such_Tag");
    CHECK_FALSE(r.ok);
    CHECK(r.error == "the PLC refused: path segment error: no tag of that name, or a member it does not have (status 0x04, extended 0x0000)");
    CHECK(ask(d, "Values[8]", "", 4).error.find("the PLC refused: general error (status 0xFF, extended 0x2105)") == 0);
    CHECK(put(d, "No_Such_Tag", "1").error.find("the PLC refused: path segment error") == 0);
    srv.refuse_all = 0x0F;
    CHECK(ask(d, "Count").error.find("the PLC refused: privilege violation") == 0);
    srv.refuse_all = 0;
    CHECK(ask(d, "Values[9]").values == Strings{ "700" });
    CHECK(tagv("online") == 1);
    CHECK(srv.connections == 1);
}

TEST_CASE("enip: without a connection a question about a tag is answered at once")
{
    Runtime rt;
    rt.tag("online", TagType::Bool);
    json cfg = json{ { "type", "enip" }, { "host", "127.0.0.1" }, { "port", 1 }, { "timeout_ms", 200 }, { "status_tag", "online" }, { "map", json::array() } };
    REQUIRE(start(rt, cfg) == 1);
    Driver* d = rt.drivers.all().at(0);
    DeviceResult r = ask(d, "Tank_Level");
    CHECK_FALSE(r.ok);
    CHECK(r.error == "not connected");
}

TEST_CASE("enip: nonsense in the name and the value of System > Addresses sends nothing")
{
    Runtime rt;
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("V", kCipInt); srv.add("Run", kCipBool); }
    rt.tag("online", TagType::Bool);
    REQUIRE(start(rt, enip_cfg(srv, json::array())) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    Driver* d = rt.drivers.all().at(0);
    const int msgs = srv.messages, writes = srv.writes;
    const std::vector<std::string> nonsense = {
        "", " ", std::string(5000, 'A'), "\xff\xfe\xfd", "V[-1]", "V[99999999999999999999]", "V.99", "%s%s%n", "../../etc/passwd", "V; reboot",
        "@", ":", "V[", "V]", "V..W", "\t\r", "Program::X", "V[1,2,3,4]" };
    for(const std::string& a : nonsense) {
        CAPTURE(a);
        DeviceResult r = ask(d, a.c_str());
        CHECK_FALSE(r.ok);
        CHECK(r.error != "");
        CHECK(r.error.size() < 300);
        r = put(d, a.c_str(), "1");
        CHECK_FALSE(r.ok);
    }
    CHECK(srv.messages == msgs);
    for(const char* v : { "", " ", "1e400", "0x", "--5", "1 2", "\xff", "9999999999999999999999", "1.5", "nan", "inf" }) {
        CAPTURE(v);
        CHECK_FALSE(put(d, "V", v).ok);                                 // (one read each, to know the type)
        CHECK(put(d, "Run.0", v).error != "");
    }
    CHECK(put(d, "V", std::string(5000, '7').c_str()).ok == false);
    CHECK(ask(d, "V[0]", "int16", -5).values.size() == 0);              // (V is no array: refused, the count kept in bounds)
    CHECK(srv.writes == writes);
    CHECK(tagv("online") == 1);
}

TEST_CASE("enip: System > Addresses and the tags at the same time, hundreds of times")
{
    Runtime rt;
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("SP", kCipInt); srv.add("PV", kCipInt); srv.add("Page", kCipInt, { 4 }); }
    rt.tag("online", TagType::Bool);
    rt.tag("sp", TagType::Int);
    rt.tag("pv", TagType::Int);
    json cfg = enip_cfg(srv, json::parse(R"([ { "tag": "sp", "addr": "SP" }, { "tag": "pv", "addr": "PV", "access": "ro" } ])"));
    cfg["poll_ms"] = 5;
    REQUIRE(start(rt, cfg) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    Driver* d = rt.drivers.all().at(0);
    REQUIRE(rt.wait_writable());
    Tag* sp = tags().find("sp");
    int wrong = 0;
    for(int i = 1; i <= 300; i++) {
        sp->set_number(i, nullptr);                                        // the operator writes a tag ...
        { std::lock_guard<std::mutex> g(srv.mutex); srv.set("PV", le(static_cast<uint32_t>(i), 2)); }   // ... the PLC changes another ...
        const std::string v = std::to_string(i * 7 % 30000);
        if(!put(d, "Page[1]", v.c_str()).ok) wrong++;                      // ... and the page writes and reads a tag
        if(ask(d, "Page[1]").values != Strings{ v }) wrong++;
        if(ask(d, "Page[0]", "", 2).values.size() != 2) wrong++;
    }
    CHECK(wrong == 0);
    REQUIRE(wait_for([&] { std::lock_guard<std::mutex> g(srv.mutex); return srv.get("SP") == le(300, 2); }));
    REQUIRE(wait_for([] { return tagv("pv") == 300 && tagv("sp") == 300; }));
    CHECK(tagv("online") == 1);
    CHECK(srv.connections == 1);                                           // never a reconnect
    CHECK(srv.too_long == 0);
}

// ================================================================ a release the device refuses (issue #452, rule A)

TEST_CASE("enip: rule A: the OFF of a held button that the PLC refuses is shown and not asked again" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("Jog", kCipBool); }
    rt.tag("online", TagType::Bool);
    Tag* jog = rt.tag("jog", TagType::Bool);
    REQUIRE(start(rt, enip_cfg(srv, json::parse(R"([ { "tag": "jog", "addr": "Jog" } ])"))) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    hmltest::check_refused_release_is_shown_and_not_asked_again(rt, jog, [&]() -> bool { std::lock_guard<std::mutex> g(srv.mutex); return srv.get("Jog") == Bytes{ 1 }; },
                                                  [&](bool on) { std::lock_guard<std::mutex> g(srv.mutex); srv.tag("Jog").refuse = on ? 0x0F : 0; });
}

TEST_CASE("enip: a reconnect is a start: nothing is written until the PLC was read on the new connection (review 5 re-check, P3)" * doctest::test_suite("safety"))
{
    Runtime rt;
    FakeEnipPlc srv;
    { std::lock_guard<std::mutex> g(srv.mutex); srv.add("Count", kCipDint); srv.set("Count", le(5, 4)); srv.add("Run", kCipBool); }
    hmltest::LinkProxy proxy(srv.port());
    rt.tag("online", TagType::Bool);
    Tag* count = rt.tag("count", TagType::Int);
    rt.tag("run", TagType::Bool);
    json cfg = enip_cfg(srv, json::parse(R"([ { "tag": "count", "addr": "Count", "dtype": "dint" }, { "tag": "run", "addr": "Run" } ])"));
    cfg["port"] = proxy.port();
    cfg["timeout_ms"] = 3000;
    // (connected at the session, before its first round of reading - since #483: the moment between is looked at)
    hmltest::check_reconnect_reads_first(rt, proxy, cfg, count, [&] {
        std::lock_guard<std::mutex> g(srv.mutex);
        const Bytes b = srv.get("Count");
        return static_cast<double>(static_cast<int32_t>(b[0] | b[1] << 8 | b[2] << 16 | static_cast<uint32_t>(b[3]) << 24));
    }, [&](double v) { std::lock_guard<std::mutex> g(srv.mutex); srv.set("Count", le(static_cast<uint64_t>(v), 4)); }, 5, true);
}

// #452 BUG-3: a value the PLC's tag does not hold is not sent - it was reported as a refusal of the device, and the OFF of
// a held button kept a lasting "refused by the device" sign although nothing went out. It is asked before the tag
// changes (write_route) when the type is known - the "dtype", or read; a "wo" row without "dtype" learns its type at its
// first write, where the same encode answers: "does not fit the address", never "refused", not lasting.
TEST_CASE("enip: a value that does not fit the PLC's tag - asked before the tag changes when its type is known, else at the send; never a refusal of the device (#452 BUG-3)" * doctest::test_suite("safety"))
{
    Runtime rt;
    LogCapture log;
    FakeEnipPlc srv;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.add("Speed", kCipInt);
        srv.add("WOnly", kCipUint);
        srv.add("Name", kCipStruct, {}, kLogixStringHandle); srv.set("Name", logix_string("A"));
    }
    rt.tag("online", TagType::Bool);
    Tag* speed = rt.tag("speed", TagType::Int);
    Tag* wonly = rt.tag("wonly", TagType::Int);
    Tag* setp = rt.tag("setp", TagType::Float);
    Tag* name = rt.tag("name", std::string(""));
    REQUIRE(start(rt, enip_cfg(srv, json::parse(R"([{ "tag": "speed", "addr": "Speed" }, { "tag": "wonly", "addr": "WOnly", "access": "wo" },
                                                  { "tag": "setp", "addr": "Speed", "dtype": "int", "scale": 0.1, "access": "wo" },
                                                  { "tag": "name", "addr": "Name" }])"))) == 1);
    REQUIRE(wait_for([] { return tagv("online") == 1; }));
    REQUIRE(rt.wait_writable());
    Driver* d = rt.drivers.all().at(0);
    std::string why;
    // read: its type (INT) is known - asked before the tag changes; the "dtype" of a row, with its scale
    CHECK(d->write_route(*speed, Value::number(40000), &why) == WriteProblem::DoesNotFit);
    CHECK(why == "40000 does not fit INT (-32768 .. 32767)");
    CHECK_FALSE(d->write_route(*speed, Value::number(-32768)));
    CHECK(d->write_route(*setp, Value::number(4000), &why) == WriteProblem::DoesNotFit);       // 4000 / 0.1
    CHECK(why == "40000 does not fit INT (-32768 .. 32767)");
    CHECK(d->write_route(*name, Value::string(std::string(83, 'x')), &why) == WriteProblem::DoesNotFit);
    CHECK(why == "the text has 83 characters, the address holds 82");
    // "wo" without "dtype": not known before its first write
    CHECK_FALSE(d->write_route(*wonly, Value::number(70000)));
    write_notices_clear();
    const int writes = srv.writes;
    { HeldRelease release; wonly->set_number(70000, nullptr); }    // (a writer that does not ask first: the OFF of a held button)
    auto shown = [&](WriteProblem p) { for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == "wonly" && n.why == p) return true; return false; };
    REQUIRE(wait_for([&] { return shown(WriteProblem::DoesNotFit); }));
    CHECK_FALSE(shown(WriteProblem::Refused));
    // (nothing went out: never "refused" - but an OFF of a held button that was not sent keeps its sign: #452 Q2-5)
    for(const WriteNotice& n : write_notices(millis(), 60000)) if(n.tag == "wonly") CHECK(n.lasting);
    CHECK(srv.writes == writes);
    CHECK(log.has("enip: writing 'wonly': WOnly: 70000 does not fit UINT (0 .. 65535) - not written"));
    CHECK_FALSE(log.has("the PLC refused"));
    // ... and now that the type is known, the question is answered before the tag changes
    CHECK(d->write_route(*wonly, Value::number(70000), &why) == WriteProblem::DoesNotFit);
    CHECK_FALSE(d->write_route(*wonly, Value::number(65535)));
    write_notices_clear();
}

// inc / dec / toggle are read-modify-write (#531)
TEST_CASE("enip: inc / dec / toggle read the PLC first - three quick presses count three, a bit toggled twice is back (#531)")
{
    Runtime rt;
    FakeEnipPlc srv;
    {
        std::lock_guard<std::mutex> g(srv.mutex);
        srv.add("Count", kCipDint); srv.set("Count", le(10, 4));
        srv.add("Speed", kCipInt); srv.set("Speed", le(250, 2));
        srv.add("Flags", kCipDint); srv.set("Flags", le(0, 4));
    }
    rt.tag("online", TagType::Bool);
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 1000);
    Tag* sp = rt.tag("sp", TagType::Float, 0);
    Tag* f = rt.tag("f", TagType::Bool, 0);
    json cfg = enip_cfg(srv, json::parse(R"([ { "tag": "n", "addr": "Count" }, { "tag": "sp", "addr": "Speed", "scale": 0.1 }, { "tag": "f", "addr": "Flags.3" } ])"));
    cfg["poll_ms"] = 3000;                                   // (slow rounds: only the presses read between them)
    json arr = json::array({ cfg });
    drivers().register_builtins();
    REQUIRE(drivers().load(&arr) == 1);
    for(Tag* t : { n, sp, f }) t->set_device_driver("enip");
    REQUIRE(rt.wait_writable());
    const int writes = srv.writes.load() + srv.rmws.load();
    auto press = [&](Tag* t, const WriteInput& in) { CHECK(write_tag(*t, in, { WriteFrom::Action }).ok()); rt.pump(); };
    for(int i = 0; i < 3; i++) press(n, WriteInput::add(1));
    press(sp, WriteInput::add(1));
    press(f, WriteInput::toggle());
    REQUIRE(wait_for([&] { return srv.writes.load() + srv.rmws.load() - writes == 5; }));
    std::lock_guard<std::mutex> g(srv.mutex);
    CHECK(srv.get("Count") == le(13, 4));
    CHECK(srv.get("Speed") == le(260, 2));
    CHECK(srv.get("Flags") == le(8, 4));
}
