// FINS client driver (OMRON CS / CJ / CP / NJ / NX), FINS/TCP or FINS/UDP.
//
// {
//   "type": "fins",
//   "host": "192.168.250.1", "port": 9600,
//   "poll_ms": 200, "timeout_ms": 1000, "status_tag": "plc_online",
//   "reconnect_ms": 500,                          // the first wait before connecting again (doubles up to 5 s)
//   "dest_network": 0, "dest_node": 0, "dest_unit": 0,    // route (0 / 0 / 0: the CPU the connection goes to)
//   "node": 0,                                    // our own node address (0: the PLC gives us one)
//   "transport": "tcp",                           // "tcp" (default) | "udp" (#626: FINS frames as datagrams, no handshake;
//                                                 //  node 0 / dest_node 0: the last byte of our / the PLC's IP address)
//   "write_ranges": ["D0-D999", "W0-W99"],        // optional: only these may be written
//   "allow_system_write": false,                  // the Auxiliary Area (A) is never written unless true
//   "map": [
//     { "tag": "speed", "addr": "D100" },                        // dtype s16 (default)
//     { "tag": "total", "addr": "D102", "dtype": "s32" },        // D102 = low word, D103 = high word
//     { "tag": "temp",  "addr": "D110", "dtype": "float" },
//     { "tag": "count", "addr": "D120", "dtype": "bcd16" },      // 0x1234 in the PLC = 1234
//     { "tag": "run",   "addr": "W0.00" },                       // a bit: bool, read and written
//     { "tag": "in3",   "addr": "CIO1.03", "access": "ro" },
//     { "tag": "name",  "addr": "D200", "dtype": "string", "length": 16 }
//   ]
// }
//
// dtype: bool | u16 | s16 | u32 | s32 | float | bcd16 | bcd32 | string ("length" = characters, 2 per
// word, the first in the high byte as OMRON stores them). 32-bit values: low word first unless
// "swap_words". Reads are collected into as few "memory area read" commands as possible (same
// area, at most 990 words, gaps of up to 32 words are read through); a bit is taken out of the
// word that was read. Writes: "memory area write", words as words, a bit as one bit (the PLC
// changes only that bit).
#include "driver_flow.hpp"
#include "fins.hpp"
#include "modbus_link.hpp"
#include "tag.hpp"
#include "util.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hml {
namespace {

constexpr int    kGapWords = 32;

enum class DType { Bool, U16, S16, U32, S32, Float, Bcd16, Bcd32, String };

struct Item {
    Tag*        tag = nullptr;
    FinsAddress addr;
    DType       dtype = DType::S16;
    int         length = 0;            // string: characters
    double      scale = 1, offset = 0;
    bool        readable = true, writable = false, swap_words = false;
    bool        blocked = false;       // it would be written, but "write_ranges" does not let it (write_route)
    int         block = -1, word = 0;  // where the value is in the blocks read
    bool        bad_bcd = false;       // (logged once)

    int words() const
    {
        switch(dtype) {
            case DType::U32: case DType::S32: case DType::Float: case DType::Bcd32: return 2;
            case DType::String: return (length + 1) / 2;
            default: return 1;
        }
    }
};

struct Block {                         // one memory area read
    uint8_t  code = 0;                 // word area code
    std::string area;
    uint32_t start = 0;                // word number as on the wire
    int      words = 0;
};

struct Range { uint8_t code; uint32_t from, to; };

// The connection, the rounds, the write queue and the back-off are FlowDriver's (driver_flow.hpp, #483); this is the
// FINS part: the TCP stream with its node address handshake, the memory area reads, the frames and what each answer was.
//   an end code != 0 (relay / CPU error flags masked off), also the routing
//   errors 0101 0102 0103 0201 0202 0204 0205 0501             Refused: the block's tags greyed, the connection stays
//   a value that is not BCD                                    Refused for that tag only (greyed), the block is read
//   not FINS/TCP / a FINS/TCP error / not command 2 / the
//   answer to another request (SID, MRC, SRC) / not a FINS
//   response / another length than asked / the socket failed  Broken: a new connection
//   no full answer within timeout_ms                           NoAnswer: a new connection
//   the handshake: refused (0x20 .. 0x25), not FINS/TCP        Broken at the connect (tried again after the back-off)
class FinsDriver final : public FlowDriver {
public:
    explicit FinsDriver(const json& cfg);
    ~FinsDriver() override { stop(); }      // (the thread calls this class's functions: ended while they are still its own)
    bool ok() const { return ok_; }
    bool writes_tag(const Tag& t) const override { for(const auto& it : items_) if(it.tag == &t && it.writable) return true; return false; }
    // (write_tag, step 4: driver.hpp) - the fit is encode's, as the send's
    std::optional<WriteProblem> write_route(const Tag& t, const Value& v, std::string* why) const override
    {
        bool blocked = false, written = false;
        for(const auto& it : items_) {
            if(it.tag != &t) continue;
            blocked = blocked || it.blocked;
            if(!it.writable) continue;
            written = true;
            if(std::string misfit = encode(it, v, nullptr); !misfit.empty()) {
                if(why) *why = std::move(misfit);
                return WriteProblem::DoesNotFit;
            }
        }
        if(written) return std::nullopt;
        return blocked ? WriteProblem::NotAllowed : WriteProblem::NotWritable;
    }
    bool writes_tag_as_bit(const Tag& t) const override { for(const auto& it : items_) if(it.tag == &t && it.writable && (it.dtype == DType::Bool || it.addr.bit >= 0)) return true; return false; }
    const char* type() const override { return "fins"; }
    bool device_access() const override { return true; }
    std::string device_help() const override { return "D100  CIO10  W5  H3  A440  E0_100  T5  C5,  a bit: CIO10.03"; }

private:
    // ---- FlowDriver
    std::string describe() const override { return stream_->describe(); }
    Answer open() override;
    void   close() override { stream_->close(); }
    size_t read_requests() const override { return blocks_.size(); }
    Answer read(size_t b) override;
    size_t write_rows() const override { return written_.size(); }
    Tag&   write_row_tag(size_t row) const override { return *items_[written_[row]].tag; }
    std::string misfit(size_t row, const Value& v) const override { return encode(items_[written_[row]], v, nullptr); }
    Answer write(size_t row, const Value& v) override { return write_item(items_[written_[row]], v); }
    Answer read_row(size_t row, double& value) override;
    Answer device(const DeviceRequest& rq, DeviceResult& rs) override;

    // One command and its answer. Ok: `out` is the data; Refused: an end code (`end_code`); else the connection is lost.
    Answer transact(uint8_t mrc, uint8_t src, const std::vector<uint8_t>& data, std::vector<uint8_t>& out, uint16_t* end_code = nullptr);
    Answer udp_answer(uint8_t sid, uint8_t mrc, uint8_t src, std::vector<uint8_t>& out, uint16_t* end_code);
    // 1: all there, 0: not in time (or stopped), -1: the stream failed
    int    read_exact(uint8_t* buf, int n, std::chrono::steady_clock::time_point deadline);
    Answer write_item(const Item& it, const Value& v);
    // The words of the tag's value `v` for the row (scale / offset applied here), or why the address does not hold it: a
    // number outside the PLC word wrapped around, a text longer than "length" was cut, a BCD row holds 0 .. 9999 (0 .. 99999999). ONE function for the question
    // before the tag changes (write_route), the queue (misfit) and the send (write_item): they cannot disagree.
    // w: nullptr - only the question. (A bit: nothing to say, no words.)
    static std::string encode(const Item& it, const Value& v, std::vector<uint16_t>* w);
    void   apply(Item& it, const uint16_t* w);
    // (not a string: the tag's value, scale / offset applied; false: a BCD row holds no BCD - said, the tag greyed)
    bool   number(Item& it, const uint16_t* w, double& v);
    void   plan_blocks();
    bool   write_allowed(const FinsAddress& a, int words, std::string& why) const;
    std::string block_name(const Block& b) const;

    std::unique_ptr<ModbusStream> stream_;
    FinsNode    dst_, src_;
    uint8_t     want_node_ = 0;
    bool        dest_node_auto_ = true;
    bool        udp_ = false;                 // FINS/UDP: no FINS/TCP header, no node address handshake
    uint32_t    timeout_ms_ = 1000;
    bool        allow_system_ = false;
    std::vector<Range> write_ranges_;
    bool               write_limited_ = false;   // "write_ranges" is there: only what it lists is written (nothing, if it lists nothing valid)
    std::vector<Item>  items_;
    std::vector<size_t> written_;             // the rows of FlowDriver's write queue: the items that are written
    std::vector<Block> blocks_;
    std::vector<std::vector<size_t>> block_items_;
    std::vector<uint16_t> last_end_;          // per block: the end code last logged (0 = fine)
    uint8_t           sid_ = 0;
    bool              ok_ = false;
};

// One entry of "write_ranges": "D0-D999", "W5" (words; not a bit).
struct FinsWriteRange { uint8_t code = 0; uint32_t from = 0, to = 0; };
static bool fins_write_range(const std::string& s, FinsWriteRange& out, std::string& err)
{
    const size_t dash = s.find('-');
    auto a = fins_parse_address(s.substr(0, dash), &err);
    auto b = dash == std::string::npos ? a : fins_parse_address(s.substr(dash + 1), &err);
    if(!a || !b || a->word_code != b->word_code || a->bit >= 0 || b->bit >= 0 || b->number < a->number) return false;
    out = { a->word_code, a->number, b->number };
    return true;
}
// ---------------------------------------------------------------- construction

FinsDriver::FinsDriver(const json& cfg)
{
    const json* map = jget(cfg, "map");
    if(!map || !map->is_array()) { HML_WARN("fins: \"map\" array missing"); return; }
    if(!jhas(cfg, "host")) { HML_ERROR("fins: \"host\" is needed"); return; }
    dst_.network = static_cast<uint8_t>(jnum(cfg, "dest_network", 0));
    dst_.node = static_cast<uint8_t>(jnum(cfg, "dest_node", 0));
    dst_.unit = static_cast<uint8_t>(jnum(cfg, "dest_unit", 0));
    dest_node_auto_ = dst_.node == 0;
    want_node_ = static_cast<uint8_t>(std::clamp(jnum(cfg, "node", 0), 0.0, 254.0));
    FlowConfig fc;
    fc.poll_ms = static_cast<uint32_t>(driver_number(cfg, "fins", "poll_ms", 200));
    fc.timeout_ms = timeout_ms_ = static_cast<uint32_t>(driver_number(cfg, "fins", "timeout_ms", 1000));
    fc.reconnect_ms = static_cast<uint32_t>(driver_number(cfg, "fins", "reconnect_ms", 500));       // (doubled up to 5 s)
    fc.send_wait_ms = static_cast<uint32_t>(driver_number(cfg, "fins", "send_wait_ms", 0));         // (#579: 0 = none)
    fc.reconnect_max_ms = 5000;
    flow_config(fc);
    if(auto st = jstr_opt(cfg, "status_tag"); st && !st->empty()) {
        Tag* status = tags().find(*st);
        if(!status) HML_WARN("fins: unknown status_tag '%s'", st->c_str());
        flow_status_tag(status);
    }
    allow_system_ = jbool(cfg, "allow_system_write", false);
    // "write_ranges" limits what may be written. A list that is there but names no valid range
    // (a typing mistake, an empty list, not a list at all) allows NOTHING: a protection that
    // somebody wrote down must not turn into "everything" by a mistake in it (one reading for all drivers: driver.hpp).
    write_limited_ = read_write_ranges(cfg, kFinsWriteRange, [this](const std::string& s, std::string& err) {
        FinsWriteRange r;
        if(!fins_write_range(s, r, err)) return false;
        write_ranges_.push_back({ r.code, r.from, r.to });
        return true;
    }, "fins").limited;
    const std::string host = jstr(cfg, "host", "127.0.0.1"), transport = jstr(cfg, "transport", "tcp");
    const uint16_t port = static_cast<uint16_t>(driver_number(cfg, "fins", "port", 9600));
    if(!iequals(transport, "tcp") && !iequals(transport, "udp")) HML_WARN("fins: \"transport\": \"%s\" is not tcp or udp: tcp is used", transport.c_str());
    udp_ = iequals(transport, "udp");
    // this side's UDP port (#715): for a PLC that answers one port only - a new socket keeps it (a late answer: its
    // service ID is an older one, let go)
    const uint16_t local_port = static_cast<uint16_t>(driver_number(cfg, "fins", "local_port", 0));
    if(local_port && !udp_) HML_WARN("fins: \"local_port\" is for \"transport\": \"udp\" only: not used");
    stream_ = udp_ ? make_udp_stream(host, port, local_port) : make_tcp_stream(host, port, timeout_ms_);

    // "default_swap_words" of the driver: the word order of every 32-bit value of this device; a row may say its own
    // ("swap_words"). The driver's own "swap_words" is not read, as it never was - and said (driver.hpp; review 5, Q2)
    const bool swap_words = driver_default_swap_words(cfg, "fins");
    for(const json& m : *map) {
        std::string tagname = jstr(m, "tag", "");
        Tag* tag = tags().find(tagname);
        if(!tag) { HML_WARN("fins: unknown tag '%s'", tagname.c_str()); continue; }
        std::string err;
        auto addr = fins_parse_address(jstr(m, "addr", ""), &err);
        if(!addr) { HML_WARN("fins: tag '%s': %s", tagname.c_str(), err.c_str()); continue; }
        Item it;
        it.tag = tag;
        it.addr = *addr;
        const std::string name = fins_format_address(*addr);
        auto dt = jstr_opt(m, "dtype");
        if(addr->bit >= 0) {
            if(dt && !iequals(*dt, "bool")) HML_WARN("fins: tag '%s': %s is a bit, dtype '%s' ignored", tagname.c_str(), name.c_str(), dt->c_str());
            it.dtype = DType::Bool;
        }
        else if(!dt || iequals(*dt, "s16") || iequals(*dt, "int16")) it.dtype = DType::S16;
        else if(iequals(*dt, "u16") || iequals(*dt, "uint16")) it.dtype = DType::U16;
        else if(iequals(*dt, "s32") || iequals(*dt, "int32")) it.dtype = DType::S32;
        else if(iequals(*dt, "u32") || iequals(*dt, "uint32")) it.dtype = DType::U32;
        else if(iequals(*dt, "float") || iequals(*dt, "real") || iequals(*dt, "f32")) it.dtype = DType::Float;
        else if(iequals(*dt, "bcd16") || iequals(*dt, "bcd")) it.dtype = DType::Bcd16;
        else if(iequals(*dt, "bcd32")) it.dtype = DType::Bcd32;
        else if(iequals(*dt, "string")) {
            it.dtype = DType::String;
            it.length = std::clamp(static_cast<int>(jnum(m, "length", 16)), 1, 2 * kFinsMaxWords);
        }
        else { HML_WARN("fins: tag '%s': unknown dtype '%s', using s16", tagname.c_str(), dt->c_str()); it.dtype = DType::S16; }
        const uint32_t area_end = addr->area == "T" ? 0x7FFF : 0xFFFF;
        if(static_cast<uint32_t>(addr->number) + static_cast<uint32_t>(it.words()) - 1 > area_end) {
            HML_WARN("fins: tag '%s': %s does not fit below the end of the area", tagname.c_str(), name.c_str());
            continue;
        }
        it.scale = jnum(m, "scale", 1);
        it.offset = jnum(m, "offset", 0);
        it.swap_words = jbool(m, "swap_words", swap_words);       // (the driver's "default_swap_words" unless the row says its own)
        const std::string access = map_access(m, "rw", type(), tagname);       // (one it does not know: read only)
        it.readable = access != "wo";
        it.writable = access != "ro";
        std::string why;
        if(it.writable && !write_allowed(*addr, it.dtype == DType::Bool ? 1 : it.words(), why)) {
            if(jhas(m, "access") || !addr->system) HML_WARN("fins: tag '%s': %s is not written (%s)", tagname.c_str(), name.c_str(), why.c_str());
            it.writable = false;
            it.blocked = true;
        }
        if(!it.readable && !it.writable) continue;
        if(it.writable) written_.push_back(items_.size());
        items_.push_back(it);
    }
    plan_blocks();
    ok_ = true;
}

bool FinsDriver::write_allowed(const FinsAddress& a, int words, std::string& why) const
{
    if(a.system && !allow_system_) { why = "the Auxiliary Area is written only with \"allow_system_write\""; return false; }
    if(!write_limited_) return true;
    const uint32_t last = a.number + static_cast<uint32_t>(words - 1);
    for(const Range& r : write_ranges_) if(r.code == a.word_code && a.number >= r.from && last <= r.to) return true;
    why = "outside \"write_ranges\"";
    return false;
}

std::string FinsDriver::block_name(const Block& b) const
{
    FinsAddress a;
    a.area = b.area; a.number = static_cast<uint16_t>(b.start);
    return fins_format_address(a);
}

// Group what is read into memory area reads: per area, sorted, neighbours merged.
void FinsDriver::plan_blocks()
{
    // (timers and counters share an area code: the counters start at 0x8000, far from the timers)
    std::map<uint8_t, std::vector<size_t>> by_area;
    for(size_t i = 0; i < items_.size(); i++) if(items_[i].readable) by_area[items_[i].addr.word_code].push_back(i);
    for(auto& [code, list] : by_area) {
        auto span = [&](size_t i) {
            const Item& it = items_[i];
            const uint32_t first = it.addr.number;
            return std::make_pair(first, first + static_cast<uint32_t>(it.dtype == DType::Bool ? 1 : it.words()));
        };
        std::sort(list.begin(), list.end(), [&](size_t a, size_t b) { return span(a).first < span(b).first; });
        bool first_of_area = true;
        for(size_t i : list) {
            auto [from, to] = span(i);
            Block* cur = first_of_area ? nullptr : &blocks_.back();
            const uint32_t cur_end = cur ? cur->start + static_cast<uint32_t>(cur->words) : 0;
            const bool counter_after_timer = cur && code == 0x89 && cur->start < 0x8000 && from >= 0x8000;
            if(!cur || counter_after_timer || from > cur_end + kGapWords || std::max(cur_end, to) - cur->start > static_cast<uint32_t>(kFinsMaxWords)) {
                blocks_.push_back({ code, items_[i].addr.area, from, 0 });
                block_items_.emplace_back();
                cur = &blocks_.back();
                first_of_area = false;
            }
            cur->words = static_cast<int>(std::max(cur->start + static_cast<uint32_t>(cur->words), to) - cur->start);
            items_[i].block = static_cast<int>(blocks_.size() - 1);
            items_[i].word = static_cast<int>(from - cur->start);
            block_items_.back().push_back(i);
        }
    }
    last_end_.assign(blocks_.size(), 0);
}

// ---------------------------------------------------------------- frames

int FinsDriver::read_exact(uint8_t* buf, int n, std::chrono::steady_clock::time_point deadline)
{
    int have = 0;
    while(have < n) {
        auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if(left <= 0 || !running()) return 0;
        int r = stream_->read(buf + have, n - have, static_cast<uint32_t>(left > 50 ? 50 : left));
        if(r < 0) return -1;
        have += r;
    }
    return 1;
}

// The TCP connection, then the node address handshake: ask for a node address and learn the PLC's.
Answer FinsDriver::open()
{
    if(!stream_->open()) return Answer::broken(stream_->last_error());
    auto failed = [this] { return Answer::broken(stream_->last_error().empty() ? "connection closed" : stream_->last_error()); };
    if(udp_) {
        // No handshake: the node addresses are set, or are the last bytes of the IP addresses (OMRON's automatic
        // conversion: the PLC answers to the node whose number is the last byte of the sender's address)
        uint8_t own = 0, plc = 0;
        const bool known = stream_->ipv4_last_bytes(own, plc);
        src_.node = want_node_ ? want_node_ : known ? own : 0;
        if(dest_node_auto_) dst_.node = known ? plc : 0;
        return Answer::ok();
    }
    const std::vector<uint8_t> req = fins_tcp_handshake(want_node_);
    if(!stream_->write(req.data(), static_cast<int>(req.size()))) return failed();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    uint8_t h[kFinsTcpHeader], body[16];
    auto receive = [&](uint8_t* at, int n) -> std::optional<Answer> {
        const int r = read_exact(at, n, deadline);
        if(r == 1) return std::nullopt;
        if(r == 0) return Answer::no_answer("no answer to the node address request");
        return failed();
    };
    if(auto a = receive(h, kFinsTcpHeader)) return *a;
    uint32_t command = 0, error = 0;
    const int len = fins_tcp_body_len(h, static_cast<int>(sizeof(body)), &command, &error);
    if(len < 0) return Answer::broken("not a FINS/TCP answer");
    if(len > 0) if(auto a = receive(body, len)) return *a;
    if(error != 0) return Answer::broken("the PLC refused the connection: " + fins_tcp_error_text(error));
    uint8_t client = 0, server = 0;
    if(command != 1 || !fins_tcp_parse_handshake(body, len, &client, &server)) return Answer::broken("unexpected answer to the node address request");
    src_.node = client;
    if(dest_node_auto_) dst_.node = server;
    return Answer::ok();
}

Answer FinsDriver::transact(uint8_t mrc, uint8_t src, const std::vector<uint8_t>& data, std::vector<uint8_t>& out, uint16_t* end_code)
{
    const uint8_t sid = ++sid_;
    const std::vector<uint8_t> frame = fins_frame(dst_, src_, sid, mrc, src, data);
    const std::vector<uint8_t> req = udp_ ? frame : fins_tcp_wrap(frame);
    auto failed = [this] { return Answer::broken(stream_->last_error().empty() ? "connection closed" : stream_->last_error()); };
    if(!stream_->write(req.data(), static_cast<int>(req.size()))) return failed();
    if(udp_) return udp_answer(sid, mrc, src, out, end_code);

    // every failure on the connection (also a timeout or a frame we do not understand) means:
    // start over with a new connection, so that a late answer cannot be taken for the next one
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    uint8_t buf[kFinsTcpHeader + 14 + kFinsMaxWords * 2 + 16];
    auto receive = [&](uint8_t* at, int n) -> std::optional<Answer> {
        const int r = read_exact(at, n, deadline);
        if(r == 1) return std::nullopt;
        if(r == 0) return Answer::no_answer("timeout");
        return failed();
    };
    if(auto a = receive(buf, kFinsTcpHeader)) return *a;
    uint32_t command = 0, error = 0;
    const int body = fins_tcp_body_len(buf, static_cast<int>(sizeof(buf)) - kFinsTcpHeader, &command, &error);
    if(body < 0) return Answer::broken("not a FINS/TCP answer");
    if(auto a = receive(buf + kFinsTcpHeader, body)) return *a;
    if(error != 0) return Answer::broken("FINS/TCP error " + fins_tcp_error_text(error));
    if(command != 2) return Answer::broken(vformat("FINS/TCP command %u, not a FINS frame", static_cast<unsigned>(command)));
    FinsResponse r;
    std::string err;
    if(!fins_parse_response(buf + kFinsTcpHeader, body, r, &err)) return Answer::broken(err.empty() ? "not a FINS response" : err);
    if(r.sid != sid || r.mrc != mrc || r.src != src) return Answer::broken("answer to another request");
    out = std::move(r.data);
    if(end_code) *end_code = r.end_code;
    // (an end code - also a routing error of a gateway, 0101 .. 0501: the PLC behind it does not answer - is a refusal:
    // the connection to the unit we talk to is fine, decided in #483)
    if(r.end_code != 0) return Answer::refused(fins_end_code_text(r.end_code));
    return Answer::ok();
}

// FINS/UDP: the answer is one datagram, the FINS frame alone. One that answers another request (a late one: the same
// socket, its SID is an older one) is let go and the right one waited for.
Answer FinsDriver::udp_answer(uint8_t sid, uint8_t mrc, uint8_t src, std::vector<uint8_t>& out, uint16_t* end_code)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    std::vector<uint8_t> buf(65536);                     // (any datagram whole: what is read is one answer, never a part)
    for(;;) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if(left <= 0 || !running()) return Answer::no_answer("timeout");
        const int n = stream_->read(buf.data(), static_cast<int>(buf.size()), static_cast<uint32_t>(left > 50 ? 50 : left));
        if(n < 0) return Answer::broken(stream_->last_error().empty() ? "receive failed" : stream_->last_error());
        if(n == 0) continue;
        FinsResponse r;
        std::string err;
        if(!fins_parse_response(buf.data(), n, r, &err)) return Answer::broken(err.empty() ? "not a FINS response" : err);
        if(r.sid != sid) continue;                       // (late: an earlier request's)
        if(r.mrc != mrc || r.src != src) return Answer::broken("answer to another request");
        out = std::move(r.data);
        if(end_code) *end_code = r.end_code;
        if(r.end_code != 0) return Answer::refused(fins_end_code_text(r.end_code));
        return Answer::ok();
    }
}

// ---------------------------------------------------------------- read / write

bool FinsDriver::number(Item& it, const uint16_t* w, double& v)
{
    v = 0;
    const uint32_t u32 = it.swap_words ? (static_cast<uint32_t>(w[0]) << 16) | w[1] : (static_cast<uint32_t>(w[1]) << 16) | w[0];
    switch(it.dtype) {
        case DType::Bool: v = (w[0] >> it.addr.bit) & 1; return true;
        case DType::U16: v = w[0]; break;
        case DType::S16: v = static_cast<int16_t>(w[0]); break;
        case DType::U32: v = u32; break;
        case DType::S32: v = static_cast<int32_t>(u32); break;
        case DType::Float: { float f; std::memcpy(&f, &u32, 4); v = float32_number(f); break; }
        case DType::Bcd16: case DType::Bcd32: {
            bool good = true;
            v = fins_from_bcd(it.dtype == DType::Bcd16 ? w[0] : u32, &good);
            if(!good) {          // not BCD (A..F in a digit): leave the tag as it is
                if(!it.bad_bcd) HML_WARN("fins: tag '%s' (%s): the value in the PLC is not BCD", it.tag->name().c_str(), fins_format_address(it.addr).c_str());
                it.bad_bcd = true;
                it.tag->set_device_refused(true);                // (what it shows is not what the PLC holds: greyed, comm_watch.hpp)
                return false;
            }
            it.bad_bcd = false;
            break;
        }
        case DType::String: return false;
    }
    v = v * it.scale + it.offset;
    return true;
}

void FinsDriver::apply(Item& it, const uint16_t* w)
{
    switch(it.dtype) {
        case DType::String: {
            std::string s;
            for(int i = 0; i < it.length; i++) {
                char c = static_cast<char>(i % 2 == 0 ? (w[i / 2] >> 8) : (w[i / 2] & 0xFF));
                if(c == '\0') break;
                s.push_back(c);
            }
            it.tag->set_from_device(Value::string(s), this);
            return;
        }
        default: {
            double v = 0;
            if(number(it, w, v)) it.tag->set_number_from_device(v, this);
            return;
        }
    }
}

// inc / dec / toggle (FlowDriver::read_modify): the row's words alone (a bit: the word that holds it)
Answer FinsDriver::read_row(size_t row, double& value)
{
    Item& it = items_[written_[row]];
    if(it.dtype == DType::String) return Answer::refused("a text is not a number");
    const int words = it.dtype == DType::Bool ? 1 : it.words();
    std::vector<uint8_t> out;
    const Answer a = transact(0x01, 0x01, fins_area_data(it.addr.word_code, it.addr.number, 0, static_cast<uint16_t>(words)), out);
    if(a.kind != Outcome::Ok) return a;
    if(static_cast<int>(out.size()) != words * 2)
        return Answer::broken("reading " + fins_format_address(it.addr) + ": " + std::to_string(out.size()) + " bytes instead of " + std::to_string(words * 2));
    uint16_t w[2] = {};
    for(int i = 0; i < words; i++) w[i] = static_cast<uint16_t>((out[static_cast<size_t>(i) * 2] << 8) | out[static_cast<size_t>(i) * 2 + 1]);
    if(!number(it, w, value)) return Answer::refused("the value in the PLC is not BCD");
    return a;
}

Answer FinsDriver::read(size_t b)
{
    const Block& bl = blocks_[b];
    std::vector<uint8_t> out;
    uint16_t code = 0;
    const Answer a = transact(0x01, 0x01, fins_area_data(bl.code, static_cast<uint16_t>(bl.start), 0, static_cast<uint16_t>(bl.words)), out, &code);
    if(a.lost()) return a;
    if(a.kind == Outcome::Refused) {
        if(last_end_[b] != code) {
            HML_WARN("fins: reading %s (%d words): %s", block_name(bl).c_str(), bl.words, a.why.c_str());
            last_end_[b] = code;
        }
        // the tags of this read do not hold the machine's values any more: shown greyed, their alarms "not checked"
        // (they kept the last value, shown as good - review 4, SAF11; taken back by the next value)
        for(size_t i : block_items_[b]) items_[i].tag->set_device_refused(true);
        return a;
    }
    if(static_cast<int>(out.size()) != bl.words * 2)
        return Answer::broken("reading " + block_name(bl) + ": " + std::to_string(out.size()) + " bytes instead of " + std::to_string(bl.words * 2));
    if(last_end_[b]) { HML_INFO("fins: %s can be read again", block_name(bl).c_str()); last_end_[b] = 0; }
    std::vector<uint16_t> words(static_cast<size_t>(bl.words));
    for(int i = 0; i < bl.words; i++) words[static_cast<size_t>(i)] = static_cast<uint16_t>((out[static_cast<size_t>(i) * 2] << 8) | out[static_cast<size_t>(i) * 2 + 1]);
    for(size_t i : block_items_[b]) {
        Item& it = items_[i];
        // (asked after the answer is in: a write queued while the read was on the wire is newer)
        if(write_pending(*it.tag)) continue;
        uint16_t w[kFinsMaxWords] = {};
        const int n = std::min(it.dtype == DType::Bool ? 1 : it.words(), bl.words - it.word);
        for(int k = 0; k < n; k++) w[k] = words[static_cast<size_t>(it.word + k)];
        apply(it, w);            // (a value that is not BCD: that tag greyed - refused for it alone, the rest is read)
    }
    return a;
}

Answer FinsDriver::write_item(const Item& it, const Value& v)
{
    std::vector<uint8_t> data, out;
    if(it.dtype == DType::Bool) {
        data = fins_area_data(it.addr.bit_code, it.addr.number, static_cast<uint8_t>(it.addr.bit), 1);
        data.push_back(v.as_number() != 0 ? 0x01 : 0x00);
    }
    else {
        std::vector<uint16_t> w;
        // (a BCD value outside returned "ok" here: Sent - #452 BUG-10)
        if(std::string why = encode(it, v, &w); !why.empty()) return Answer::not_sent(why);
        data = fins_area_data(it.addr.word_code, it.addr.number, 0, static_cast<uint16_t>(w.size()));
        for(uint16_t x : w) { data.push_back(static_cast<uint8_t>(x >> 8)); data.push_back(static_cast<uint8_t>(x)); }
    }
    const Answer a = transact(0x01, 0x02, data, out);
    if(a.kind == Outcome::Refused && !heartbeat_quiet(*it.tag))
        HML_WARN("fins: writing '%s' (%s): %s", it.tag->name().c_str(), fins_format_address(it.addr).c_str(), a.why.c_str());
    return a;
}

std::string FinsDriver::encode(const Item& it, const Value& v, std::vector<uint16_t>* w)
{
    if(it.dtype == DType::Bool) return "";
    if(it.dtype == DType::String) {
        const std::string s = v.is_string() ? v.str : v.format();
        if(std::string why = text_length_problem(s, it.length); !why.empty()) return why;
        if(!w) return "";
        w->assign(static_cast<size_t>(it.words()), 0);
        for(int i = 0; i < it.length && i < static_cast<int>(s.size()); i++)
            (*w)[static_cast<size_t>(i / 2)] |= static_cast<uint16_t>(static_cast<uint8_t>(s[static_cast<size_t>(i)]) << (i % 2 ? 0 : 8));
        return "";
    }
    const double raw = it.scale != 0 ? (v.as_number() - it.offset) / it.scale : v.as_number();
    if(it.dtype == DType::Bcd16 || it.dtype == DType::Bcd32) {
        const double top = it.dtype == DType::Bcd16 ? 9999.0 : 99999999.0;
        if(!std::isfinite(raw) || raw < 0 || raw > top) return number_text(raw) + vformat(" does not fit into BCD (0..%.0f)", top);
    }
    else {
        const char* t = it.dtype == DType::U16 ? "u16" : it.dtype == DType::S16 ? "s16" : it.dtype == DType::U32 ? "u32" : it.dtype == DType::S32 ? "s32" : "float";
        if(std::string why = raw_range_problem(t, raw); !why.empty()) return why;
    }
    if(!w) return "";
    uint32_t u32 = 0;
    switch(it.dtype) {
        case DType::U16: u32 = static_cast<uint16_t>(static_cast<uint32_t>(std::llround(raw))); break;
        case DType::S16: u32 = static_cast<uint16_t>(static_cast<int16_t>(std::llround(raw))); break;
        case DType::U32: u32 = static_cast<uint32_t>(std::llround(raw)); break;
        case DType::S32: u32 = static_cast<uint32_t>(static_cast<int32_t>(std::llround(raw))); break;
        case DType::Float: { float f = static_cast<float>(raw); std::memcpy(&u32, &f, 4); break; }
        case DType::Bcd16: case DType::Bcd32: u32 = fins_to_bcd(static_cast<uint32_t>(std::llround(raw))); break;
        default: break;
    }
    w->assign(static_cast<size_t>(it.words()), 0);
    (*w)[0] = static_cast<uint16_t>(u32 & 0xFFFF);
    if(w->size() > 1) (*w)[1] = static_cast<uint16_t>(u32 >> 16);
    if(w->size() > 1 && it.swap_words) std::swap((*w)[0], (*w)[1]);
    return "";
}

// An address no tag is mapped to: one read or one write, answered with text.
Answer FinsDriver::device(const DeviceRequest& rq, DeviceResult& rs)
{
    std::string err, why;
    const auto a = fins_parse_address(rq.address, &err);
    if(!a) { rs.error = err; return Answer::ok(); }
    std::vector<uint8_t> out;
    Answer r;
    const int count = std::clamp(rq.count, 1, kDeviceMaxCount);
    if(a->bit >= 0) {
        if(a->bit_code == 0) { rs.error = "this area has no bits"; return Answer::ok(); }
        if(rq.write) {
            bool on = false;
            if(!device_parse_bit(rq.value, on)) { rs.error = "a bit is written with 0 or 1"; return Answer::ok(); }
            if(!write_allowed(*a, 1, why)) { rs.error = "not written: " + why; return Answer::ok(); }
            std::vector<uint8_t> data = fins_area_data(a->bit_code, a->number, static_cast<uint8_t>(a->bit), 1);
            data.push_back(on ? 0x01 : 0x00);
            r = transact(0x01, 0x02, data, out);
        }
        else {
            const int n = std::min(count, 16 - a->bit);
            r = transact(0x01, 0x01, fins_area_data(a->bit_code, a->number, static_cast<uint8_t>(a->bit), static_cast<uint16_t>(n)), out);
            if(r.kind == Outcome::Ok) {
                if(static_cast<int>(out.size()) != n) { rs.error = "the answer has another length"; return Answer::broken(rs.error); }
                for(int i = 0; i < n; i++) rs.values.push_back((out[static_cast<size_t>(i)] & 1) ? "1" : "0");
            }
        }
    }
    else {
        const std::string type = rq.type.empty() ? "int16" : rq.type;
        const int words = device_type_words(type);
        if(words == 0) { rs.error = "unknown type '" + type + "'"; return Answer::ok(); }
        const int total = rq.write ? words : words * count;
        const uint32_t area_end = a->area == "T" ? 0x7FFF : 0xFFFF;
        if(static_cast<uint32_t>(a->number) + static_cast<uint32_t>(total) - 1 > area_end) { rs.error = "this goes past the end of the area"; return Answer::ok(); }
        if(rq.write) {
            uint16_t w[2] = {};
            if(!device_parse(type, rq.value, w, &err)) { rs.error = err; return Answer::ok(); }
            if(!write_allowed(*a, words, why)) { rs.error = "not written: " + why; return Answer::ok(); }
            std::vector<uint8_t> data = fins_area_data(a->word_code, a->number, 0, static_cast<uint16_t>(words));
            for(int k = 0; k < words; k++) { data.push_back(static_cast<uint8_t>(w[k] >> 8)); data.push_back(static_cast<uint8_t>(w[k])); }
            r = transact(0x01, 0x02, data, out);
        }
        else {
            r = transact(0x01, 0x01, fins_area_data(a->word_code, a->number, 0, static_cast<uint16_t>(total)), out);
            if(r.kind == Outcome::Ok) {
                if(static_cast<int>(out.size()) != total * 2) { rs.error = "the answer has another length"; return Answer::broken(rs.error); }
                for(int i = 0; i < count; i++) {
                    uint16_t w[2] = {};
                    for(int k = 0; k < words; k++) {
                        const size_t at = static_cast<size_t>(i * words + k) * 2;
                        w[k] = static_cast<uint16_t>((out[at] << 8) | out[at + 1]);
                    }
                    rs.values.push_back(device_format(type, w));
                }
            }
        }
    }
    if(r.kind == Outcome::Refused) rs.error = r.why;          // (the end code, in words)
    else if(r.kind == Outcome::Ok) rs.ok = true;
    if(rs.ok && rq.write) HML_INFO("fins: %s written with %s (System > Addresses)", fins_format_address(*a).c_str(), rq.value.c_str());
    return r;
}

} // namespace

// (driver.hpp: what one entry of this driver's "write_ranges" is - for the driver, --check and --capabilities)
const WriteRangeKind kFinsWriteRange{ "ranges", "range", "a range like \"D0-D999\"",
                                      [](const std::string& s, std::string& err) { FinsWriteRange r; return fins_write_range(s, r, err); } };

std::unique_ptr<Driver> make_fins_driver(const json& cfg)
{
    auto d = std::make_unique<FinsDriver>(cfg);
    if(!d->ok()) return nullptr;
    return d;
}

} // namespace hml
