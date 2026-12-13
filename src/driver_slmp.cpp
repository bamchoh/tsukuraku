// SLMP client driver (Mitsubishi Electric MELSEC, MC protocol 3E / 4E binary frames over TCP or UDP).
//
// {
//   "type": "slmp",
//   "host": "192.168.0.10", "port": 5007,       // the CPU's or the Ethernet unit's SLMP port
//   "frame": "3e",                               // "3e" (default) | "4e"
//   "transport": "tcp",                          // "tcp" (default) | "udp" (#627: one request per datagram)
//   "local_port": 5010,                          // UDP: this side's port, fixed (#715; default: any) - with "4e"
//   "network": 0, "pc": 255, "io": 1023, "station": 0,    // route (defaults: the station itself)
//   "poll_ms": 200, "timeout_ms": 1000, "status_tag": "plc_online",
//   "reconnect_ms": 500,                         // the first wait before connecting again (doubles up to 5 s)
//   "allow_system_write": false,                 // SM / SD are never written unless true
//   "write_ranges": ["D0-D999", "M0-M99"],       // optional: only these may be written
//   "map": [
//     { "tag": "speed", "addr": "D100" },                        // dtype s16 (default for words)
//     { "tag": "total", "addr": "D102", "dtype": "s32" },        // D102 = low word, D103 = high word
//     { "tag": "temp",  "addr": "D110", "dtype": "float", "scale": 1 },
//     { "tag": "run",   "addr": "M0" },                          // bit devices: bool
//     { "tag": "in3",   "addr": "X1F", "access": "ro" },
//     { "tag": "ready", "addr": "D120.3" },                      // bit 3 of D120 (read only)
//     { "tag": "name",  "addr": "D200", "dtype": "string", "length": 16 }
//   ]
// }
//
// dtype: bool | u16 | s16 | u32 | s32 | float | string ("length" = characters, 2 per word, the
// first in the low byte as MELSEC stores them). 32-bit values: low word first unless "swap_words".
// Reads are collected into as few batch reads as possible (same device, at most 960 words,
// gaps of up to 32 words are read through). Bit devices are read in word units (16 points).
// Writes: words with batch write in word units, bit devices with batch write in bit units.
// A bit of a word ("D120.3") is read only: writing it would mean read-modify-write of a word
// the PLC may change at the same moment.
#include "driver_flow.hpp"
#include "modbus_link.hpp"
#include "slmp.hpp"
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
constexpr uint16_t kCmdRead = 0x0401, kCmdWrite = 0x1401;

enum class DType { Bool, U16, S16, U32, S32, Float, String };

struct Item {
    Tag*        tag = nullptr;
    SlmpAddress addr;
    DType       dtype = DType::S16;
    int         length = 0;            // string: characters
    double      scale = 1, offset = 0;
    bool        readable = true, writable = false, swap_words = false;
    bool        blocked = false;       // it would be written, but "write_ranges" does not let it (write_route)
    // where the value is in the blocks read
    int         block = -1, word = 0;  // first word inside the block

    int words() const
    {
        switch(dtype) {
            case DType::U32: case DType::S32: case DType::Float: return 2;
            case DType::String: return (length + 1) / 2;
            default: return 1;
        }
    }
};

struct Block {                         // one batch read
    const SlmpDevice* dev = nullptr;
    uint32_t start = 0;                // device number (bit devices: a multiple of 16)
    int      words = 0;
};

struct Range { const SlmpDevice* dev; uint32_t from, to; };

// The connection, the rounds, the write queue and the back-off are FlowDriver's (driver_flow.hpp, #483); this is the
// SLMP part: the TCP stream, the batch reads, the frames and what each answer was.
//   an end code != 0                                  Refused: the block's tags greyed, the connection stays
//   not SLMP / the answer to another 4E request /
//   another length than asked / the socket failed     Broken: a new connection (a late answer is not taken for the next)
//   no full answer within timeout_ms                  NoAnswer: a new connection
class SlmpDriver final : public FlowDriver {
public:
    explicit SlmpDriver(const json& cfg);
    bool device_access() const override { return true; }
    std::string device_help() const override { return "D100  W1F  R0  ZR100  M10  X1F  Y20  B0  SM400  SD0  (X Y B W: hexadecimal)"; }
    ~SlmpDriver() override { stop(); }      // (the thread calls this class's functions: ended while they are still its own)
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
    bool writes_tag_as_bit(const Tag& t) const override { for(const auto& it : items_) if(it.tag == &t && it.writable && (it.dtype == DType::Bool || it.addr.bit >= 0 || (it.addr.dev && it.addr.dev->bit))) return true; return false; }
    const char* type() const override { return "slmp"; }

    // (for the tests)
    const std::vector<Block>& blocks() const { return blocks_; }

private:
    // ---- FlowDriver
    std::string describe() const override { return stream_->describe(); }
    Answer open() override { return stream_->open() ? Answer::ok() : Answer::broken(stream_->last_error()); }
    void   close() override { stream_->close(); }
    size_t read_requests() const override { return blocks_.size(); }
    Answer read(size_t b) override;
    size_t write_rows() const override { return written_.size(); }
    Tag&   write_row_tag(size_t row) const override { return *items_[written_[row]].tag; }
    std::string misfit(size_t row, const Value& v) const override { return encode(items_[written_[row]], v, nullptr); }
    Answer write(size_t row, const Value& v) override { return write_item(items_[written_[row]], v); }
    Answer read_row(size_t row, double& value) override;
    Answer device(const DeviceRequest& rq, DeviceResult& rs) override;

    // One request and its answer. Ok: `out` is the data; Refused: an end code (`code`); else the connection is lost.
    Answer transact(uint16_t cmd, uint16_t sub, const std::vector<uint8_t>& data, std::vector<uint8_t>& out, uint16_t* code = nullptr);
    // 1: all there, 0: not in time (or stopped), -1: the stream failed
    int    read_exact(uint8_t* buf, int n, std::chrono::steady_clock::time_point deadline);
    Answer write_item(const Item& it, const Value& v);
    // The words of the tag's value `v` for the row (scale / offset applied here), or why the address does not hold it: a
    // number outside the PLC word wrapped around, a text longer than "length" was cut. ONE function for the question
    // before the tag changes (write_route), the queue (misfit) and the send (write_item): they cannot disagree.
    // w: nullptr - only the question. (A bit: nothing to say, no words.)
    static std::string encode(const Item& it, const Value& v, std::vector<uint16_t>* w);
    void   apply(Item& it, const uint16_t* w);
    static double number(const Item& it, const uint16_t* w);      // (not a string: the tag's value, scale / offset applied)
    void   plan_blocks();
    bool   write_allowed(const SlmpAddress& a, int words, std::string& why) const;

    std::unique_ptr<ModbusStream> stream_;
    bool        frame4e_ = false;
    SlmpRoute   route_;
    uint32_t    timeout_ms_ = 1000;
    bool        allow_system_ = false;
    std::vector<Range> write_ranges_;
    bool               write_limited_ = false;   // "write_ranges" is there: only what it lists is written (nothing, if it lists nothing valid)
    std::vector<Item>  items_;
    std::vector<size_t> written_;             // the rows of FlowDriver's write queue: the items that are written
    std::vector<Block> blocks_;
    std::vector<std::vector<size_t>> block_items_;
    std::vector<uint16_t> last_end_;          // per block: the end code last logged (0 = fine)
    uint16_t          serial_ = 0;
    bool              ok_ = false;
};

// One entry of "write_ranges": "D0-D999", "M100" (word or bit devices; not a bit of a word).
struct SlmpWriteRange { const SlmpDevice* dev = nullptr; uint32_t from = 0, to = 0; };
static bool slmp_write_range(const std::string& s, SlmpWriteRange& out, std::string& err)
{
    const size_t dash = s.find('-');
    auto a = slmp_parse_address(s.substr(0, dash), &err);
    auto b = dash == std::string::npos ? a : slmp_parse_address(s.substr(dash + 1), &err);
    if(!a || !b || a->dev != b->dev || a->bit >= 0 || b->bit >= 0 || b->number < a->number) return false;
    out = { a->dev, a->number, b->number };
    return true;
}
// ---------------------------------------------------------------- construction

SlmpDriver::SlmpDriver(const json& cfg)
{
    const json* map = jget(cfg, "map");
    if(!map || !map->is_array()) { HML_WARN("slmp: \"map\" array missing"); return; }
    if(!jhas(cfg, "host")) { HML_ERROR("slmp: \"host\" is needed"); return; }
    frame4e_ = iequals(jstr(cfg, "frame", "3e"), "4e");
    route_.network = static_cast<uint8_t>(jnum(cfg, "network", 0));
    route_.pc = static_cast<uint8_t>(jnum(cfg, "pc", 255));
    route_.io = static_cast<uint16_t>(jnum(cfg, "io", 0x3FF));
    route_.station = static_cast<uint8_t>(jnum(cfg, "station", 0));
    FlowConfig fc;
    fc.poll_ms = static_cast<uint32_t>(driver_number(cfg, "slmp", "poll_ms", 200));
    fc.timeout_ms = timeout_ms_ = static_cast<uint32_t>(driver_number(cfg, "slmp", "timeout_ms", 1000));
    fc.reconnect_ms = static_cast<uint32_t>(driver_number(cfg, "slmp", "reconnect_ms", 500));       // (doubled up to 5 s)
    fc.send_wait_ms = static_cast<uint32_t>(driver_number(cfg, "slmp", "send_wait_ms", 0));         // (#579: 0 = none)
    fc.reconnect_max_ms = 5000;
    flow_config(fc);
    if(auto st = jstr_opt(cfg, "status_tag"); st && !st->empty()) {
        Tag* status = tags().find(*st);
        if(!status) HML_WARN("slmp: unknown status_tag '%s'", st->c_str());
        flow_status_tag(status);
    }
    allow_system_ = jbool(cfg, "allow_system_write", false);
    // "write_ranges" limits what may be written. A list that is there but names no valid range
    // (a typing mistake, an empty list, not a list at all) allows NOTHING: a protection that
    // somebody wrote down must not turn into "everything" by a mistake in it (one reading for all drivers: driver.hpp).
    write_limited_ = read_write_ranges(cfg, kSlmpWriteRange, [this](const std::string& s, std::string& err) {
        SlmpWriteRange r;
        if(!slmp_write_range(s, r, err)) return false;
        write_ranges_.push_back({ r.dev, r.from, r.to });
        return true;
    }, "slmp").limited;
    const std::string host = jstr(cfg, "host", "127.0.0.1"), transport = jstr(cfg, "transport", "tcp");
    const uint16_t port = static_cast<uint16_t>(driver_number(cfg, "slmp", "port", 5007));
    if(!iequals(transport, "tcp") && !iequals(transport, "udp")) HML_WARN("slmp: \"transport\": \"%s\" is not tcp or udp: tcp is used", transport.c_str());
    // this side's UDP port (#715): for a PLC whose connection names the HMI's port - a new socket keeps it. With 3E a
    // late answer can then be taken for the next request (3E has no serial number): 4E is the frame for it.
    const uint16_t local_port = static_cast<uint16_t>(driver_number(cfg, "slmp", "local_port", 0));
    if(local_port && !iequals(transport, "udp")) HML_WARN("slmp: \"local_port\" is for \"transport\": \"udp\" only: not used");
    else if(local_port && !frame4e_) HML_WARN("slmp: \"local_port\" with \"frame\": \"3e\": an answer that comes late can be taken for the next request - use \"4e\"");
    stream_ = iequals(transport, "udp") ? make_udp_stream(host, port, local_port) : make_tcp_stream(host, port, timeout_ms_);

    // "default_swap_words" of the driver: the word order of every 32-bit value of this device; a row may say its own
    // ("swap_words"). The driver's own "swap_words" is not read, as it never was - and said (driver.hpp; review 5, Q2)
    const bool swap_words = driver_default_swap_words(cfg, "slmp");
    for(const json& m : *map) {
        std::string tagname = jstr(m, "tag", "");
        Tag* tag = tags().find(tagname);
        if(!tag) { HML_WARN("slmp: unknown tag '%s'", tagname.c_str()); continue; }
        std::string err;
        auto addr = slmp_parse_address(jstr(m, "addr", ""), &err);
        if(!addr) { HML_WARN("slmp: tag '%s': %s", tagname.c_str(), err.c_str()); continue; }
        Item it;
        it.tag = tag;
        it.addr = *addr;
        const bool bitwise = addr->dev->bit || addr->bit >= 0;
        auto dt = jstr_opt(m, "dtype");
        if(bitwise) {
            if(dt && !iequals(*dt, "bool")) HML_WARN("slmp: tag '%s': %s is a bit, dtype '%s' ignored", tagname.c_str(), slmp_format_address(*addr).c_str(), dt->c_str());
            it.dtype = DType::Bool;
        }
        else if(!dt || iequals(*dt, "s16") || iequals(*dt, "int16")) it.dtype = DType::S16;
        else if(iequals(*dt, "u16") || iequals(*dt, "uint16")) it.dtype = DType::U16;
        else if(iequals(*dt, "s32") || iequals(*dt, "int32")) it.dtype = DType::S32;
        else if(iequals(*dt, "u32") || iequals(*dt, "uint32")) it.dtype = DType::U32;
        else if(iequals(*dt, "float") || iequals(*dt, "real") || iequals(*dt, "f32")) it.dtype = DType::Float;
        else if(iequals(*dt, "string")) {
            it.dtype = DType::String;
            it.length = std::clamp(static_cast<int>(jnum(m, "length", 16)), 1, 2 * kSlmpMaxWords);
        }
        else { HML_WARN("slmp: tag '%s': unknown dtype '%s', using s16", tagname.c_str(), dt->c_str()); it.dtype = DType::S16; }
        if(!addr->dev->bit && static_cast<uint64_t>(addr->number) + static_cast<uint64_t>(it.words()) - 1 > kSlmpMaxNumber) {
            HML_WARN("slmp: tag '%s': %s does not fit below the last device number", tagname.c_str(), slmp_format_address(*addr).c_str());
            continue;
        }
        it.scale = jnum(m, "scale", 1);
        it.offset = jnum(m, "offset", 0);
        it.swap_words = jbool(m, "swap_words", swap_words);       // (the driver's "default_swap_words" unless the row says its own)
        const std::string access = map_access(m, "rw", type(), tagname);       // (one it does not know: read only)
        it.readable = access != "wo";
        it.writable = access != "ro";
        if(it.writable && addr->bit >= 0) {
            if(jhas(m, "access")) HML_WARN("slmp: tag '%s': a bit of a word (%s) is read only", tagname.c_str(), slmp_format_address(*addr).c_str());
            it.writable = false;
        }
        std::string why;
        if(it.writable && !write_allowed(*addr, bitwise ? 1 : it.words(), why)) {
            if(jhas(m, "access") || !addr->dev->system) HML_WARN("slmp: tag '%s': %s is not written (%s)", tagname.c_str(), slmp_format_address(*addr).c_str(), why.c_str());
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

bool SlmpDriver::write_allowed(const SlmpAddress& a, int words, std::string& why) const
{
    if(a.dev->system && !allow_system_) { why = "SM / SD are written only with \"allow_system_write\""; return false; }
    if(!write_limited_) return true;
    const uint32_t last = a.number + static_cast<uint32_t>(a.dev->bit ? 0 : words - 1);
    for(const Range& r : write_ranges_) if(r.dev == a.dev && a.number >= r.from && last <= r.to) return true;
    why = "outside \"write_ranges\"";
    return false;
}

// Group what is read into batch reads: per device, sorted, neighbours merged.
void SlmpDriver::plan_blocks()
{
    std::map<uint8_t, std::vector<size_t>> by_dev;
    for(size_t i = 0; i < items_.size(); i++) if(items_[i].readable) by_dev[items_[i].addr.dev->code].push_back(i);
    for(auto& [code, list] : by_dev) {
        (void)code;
        // word span of each item, in the device's word numbering (bit devices: bit number / 16)
        auto span = [&](size_t i) {
            const Item& it = items_[i];
            const uint32_t first = it.addr.dev->bit ? it.addr.number / 16 : it.addr.number;
            return std::make_pair(first, first + static_cast<uint32_t>(it.addr.dev->bit ? 1 : it.words()));
        };
        std::sort(list.begin(), list.end(), [&](size_t a, size_t b) { return span(a).first < span(b).first; });
        for(size_t i : list) {
            auto [from, to] = span(i);
            const SlmpDevice* dev = items_[i].addr.dev;
            Block* cur = blocks_.empty() ? nullptr : &blocks_.back();
            const uint32_t cur_first = cur ? (cur->dev->bit ? cur->start / 16 : cur->start) : 0;
            const uint32_t cur_end = cur ? cur_first + static_cast<uint32_t>(cur->words) : 0;
            if(!cur || cur->dev != dev || from > cur_end + kGapWords || std::max(cur_end, to) - cur_first > static_cast<uint32_t>(kSlmpMaxWords)) {
                blocks_.push_back({ dev, dev->bit ? from * 16 : from, 0 });
                block_items_.emplace_back();
                cur = &blocks_.back();
            }
            const uint32_t first = cur->dev->bit ? cur->start / 16 : cur->start;
            cur->words = static_cast<int>(std::max(first + static_cast<uint32_t>(cur->words), to) - first);
            items_[i].block = static_cast<int>(blocks_.size() - 1);
            items_[i].word = static_cast<int>(from - first);
            block_items_.back().push_back(i);
        }
    }
    last_end_.assign(blocks_.size(), 0);
}

// ---------------------------------------------------------------- frames

int SlmpDriver::read_exact(uint8_t* buf, int n, std::chrono::steady_clock::time_point deadline)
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

Answer SlmpDriver::transact(uint16_t cmd, uint16_t sub, const std::vector<uint8_t>& data, std::vector<uint8_t>& out, uint16_t* code)
{
    const uint16_t serial = ++serial_;
    // the monitoring timer (units of 250 ms) a little below our own timeout
    const uint16_t timer = static_cast<uint16_t>(std::max<uint32_t>(1, timeout_ms_ / 250));
    std::vector<uint8_t> req = slmp_request(frame4e_, serial, route_, timer, cmd, sub, data);
    auto failed = [this] { return Answer::broken(stream_->last_error().empty() ? "connection closed" : stream_->last_error()); };
    if(!stream_->write(req.data(), static_cast<int>(req.size()))) return failed();

    // every failure on the connection (also a timeout or a frame we do not understand) means:
    // start over with a new connection, so that a late answer cannot be taken for the next one
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    const int hl = slmp_response_header_len(frame4e_);
    uint8_t buf[13 + 2 + kSlmpMaxWords * 2];
    auto receive = [&](uint8_t* at, int n) -> std::optional<Answer> {
        const int r = read_exact(at, n, deadline);
        if(r == 1) return std::nullopt;
        if(r == 0) return Answer::no_answer("timeout");
        return failed();
    };
    if(auto a = receive(buf, hl)) return *a;
    const int body = slmp_response_body_len(buf, frame4e_, static_cast<int>(sizeof(buf)) - hl);
    if(body < 0) return Answer::broken("not an SLMP response");
    if(auto a = receive(buf + hl, body)) return *a;
    SlmpResponse r;
    std::string err;
    if(!slmp_parse_response(buf, hl + body, frame4e_, r, &err)) return Answer::broken(err.empty() ? "not an SLMP response" : err);
    if(frame4e_ && r.serial != serial) return Answer::broken("answer to another request");
    out = std::move(r.data);
    if(code) *code = r.end_code;
    if(r.end_code != 0) return Answer::refused(slmp_end_code_text(r.end_code));
    return Answer::ok();
}

// ---------------------------------------------------------------- read / write

double SlmpDriver::number(const Item& it, const uint16_t* w)
{
    double v = 0;
    uint32_t u32 = it.swap_words ? (static_cast<uint32_t>(w[0]) << 16) | w[1] : (static_cast<uint32_t>(w[1]) << 16) | w[0];
    switch(it.dtype) {
        case DType::Bool: return it.addr.dev->bit ? (w[0] >> (it.addr.number % 16)) & 1 : (w[0] >> it.addr.bit) & 1;
        case DType::U16: v = w[0]; break;
        case DType::S16: v = static_cast<int16_t>(w[0]); break;
        case DType::U32: v = u32; break;
        case DType::S32: v = static_cast<int32_t>(u32); break;
        case DType::Float: { float f; std::memcpy(&f, &u32, 4); v = float32_number(f); break; }
        case DType::String: return 0;
    }
    return v * it.scale + it.offset;
}

void SlmpDriver::apply(Item& it, const uint16_t* w)
{
    switch(it.dtype) {
        case DType::String: {
            std::string s;
            for(int i = 0; i < it.length; i++) {
                char c = static_cast<char>(i % 2 == 0 ? (w[i / 2] & 0xFF) : (w[i / 2] >> 8));
                if(c == '\0') break;
                s.push_back(c);
            }
            it.tag->set_from_device(Value::string(s), this);
            return;
        }
        default: it.tag->set_number_from_device(number(it, w), this); return;
    }
}

Answer SlmpDriver::read(size_t b)
{
    const Block& bl = blocks_[b];
    std::vector<uint8_t> out;
    uint16_t code = 0;
    const Answer a = transact(kCmdRead, 0x0000, slmp_batch_data(*bl.dev, bl.start, static_cast<uint16_t>(bl.words)), out, &code);
    if(a.lost()) return a;
    if(a.kind == Outcome::Refused) {
        if(last_end_[b] != code) {
            HML_WARN("slmp: reading %s (%d words): %s", slmp_format_address({ bl.dev, bl.start, -1 }).c_str(), bl.words, a.why.c_str());
            last_end_[b] = code;
        }
        // the tags of this read do not hold the machine's values any more: shown greyed, their alarms "not checked"
        // (they kept the last value, shown as good - review 4, SAF11; taken back by the next value)
        for(size_t i : block_items_[b]) items_[i].tag->set_device_refused(true);
        return a;
    }
    if(static_cast<int>(out.size()) != bl.words * 2)
        return Answer::broken("reading " + slmp_format_address({ bl.dev, bl.start, -1 }) + ": " + std::to_string(out.size()) + " bytes instead of " + std::to_string(bl.words * 2));
    if(last_end_[b]) { HML_INFO("slmp: %s can be read again", slmp_format_address({ bl.dev, bl.start, -1 }).c_str()); last_end_[b] = 0; }
    std::vector<uint16_t> words(static_cast<size_t>(bl.words));
    for(int i = 0; i < bl.words; i++) words[static_cast<size_t>(i)] = static_cast<uint16_t>(out[static_cast<size_t>(i) * 2] | (out[static_cast<size_t>(i) * 2 + 1] << 8));
    for(size_t i : block_items_[b]) {
        Item& it = items_[i];
        // (asked after the answer is in: a write queued while the read was on the wire is newer)
        if(write_pending(*it.tag)) continue;
        uint16_t w[kSlmpMaxWords] = {};
        const int n = std::min(it.dtype == DType::Bool ? 1 : it.words(), bl.words - it.word);
        for(int k = 0; k < n; k++) w[k] = words[static_cast<size_t>(it.word + k)];
        apply(it, w);
    }
    return a;
}

// inc / dec / toggle (FlowDriver::read_modify): the row's words alone - a bit of a bit device in the word that holds it,
// as a block reads it
Answer SlmpDriver::read_row(size_t row, double& value)
{
    const Item& it = items_[written_[row]];
    if(it.dtype == DType::String) return Answer::refused("a text is not a number");
    const uint32_t start = it.addr.dev->bit ? it.addr.number / 16 * 16 : it.addr.number;
    const int words = it.addr.dev->bit || it.dtype == DType::Bool ? 1 : it.words();
    std::vector<uint8_t> out;
    const Answer a = transact(kCmdRead, 0x0000, slmp_batch_data(*it.addr.dev, start, static_cast<uint16_t>(words)), out);
    if(a.kind != Outcome::Ok) return a;
    if(static_cast<int>(out.size()) != words * 2)
        return Answer::broken("reading " + slmp_format_address(it.addr) + ": " + std::to_string(out.size()) + " bytes instead of " + std::to_string(words * 2));
    uint16_t w[2] = {};
    for(int i = 0; i < words; i++) w[i] = static_cast<uint16_t>(out[static_cast<size_t>(i) * 2] | (out[static_cast<size_t>(i) * 2 + 1] << 8));
    value = number(it, w);
    return a;
}

Answer SlmpDriver::write_item(const Item& it, const Value& v)
{
    std::vector<uint8_t> data, out;
    Answer a;
    if(it.dtype == DType::Bool) {
        data = slmp_batch_data(*it.addr.dev, it.addr.number, 1);
        data.push_back(v.as_number() != 0 ? 0x10 : 0x00);
        a = transact(kCmdWrite, 0x0001, data, out);
    }
    else {
        std::vector<uint16_t> w;
        if(std::string why = encode(it, v, &w); !why.empty()) return Answer::not_sent(why);
        data = slmp_batch_data(*it.addr.dev, it.addr.number, static_cast<uint16_t>(w.size()));
        for(uint16_t x : w) { data.push_back(static_cast<uint8_t>(x)); data.push_back(static_cast<uint8_t>(x >> 8)); }
        a = transact(kCmdWrite, 0x0000, data, out);
    }
    if(a.kind == Outcome::Refused && !heartbeat_quiet(*it.tag))
        HML_WARN("slmp: writing '%s' (%s): %s", it.tag->name().c_str(), slmp_format_address(it.addr).c_str(), a.why.c_str());
    return a;
}

std::string SlmpDriver::encode(const Item& it, const Value& v, std::vector<uint16_t>* w)
{
    if(it.dtype == DType::Bool) return "";
    if(it.dtype == DType::String) {
        const std::string s = v.is_string() ? v.str : v.format();
        if(std::string why = text_length_problem(s, it.length); !why.empty()) return why;
        if(!w) return "";
        w->assign(static_cast<size_t>(it.words()), 0);
        for(int i = 0; i < it.length && i < static_cast<int>(s.size()); i++)
            (*w)[static_cast<size_t>(i / 2)] |= static_cast<uint16_t>(static_cast<uint8_t>(s[static_cast<size_t>(i)]) << (i % 2 ? 8 : 0));
        return "";
    }
    const double raw = it.scale != 0 ? (v.as_number() - it.offset) / it.scale : v.as_number();
    const char* t = it.dtype == DType::U16 ? "u16" : it.dtype == DType::S16 ? "s16" : it.dtype == DType::U32 ? "u32" : it.dtype == DType::S32 ? "s32" : "float";
    if(std::string why = raw_range_problem(t, raw); !why.empty()) return why;
    if(!w) return "";
    uint32_t u32 = 0;
    switch(it.dtype) {
        case DType::U16: u32 = static_cast<uint16_t>(static_cast<uint32_t>(std::llround(raw))); break;
        case DType::S16: u32 = static_cast<uint16_t>(static_cast<int16_t>(std::llround(raw))); break;
        case DType::U32: u32 = static_cast<uint32_t>(std::llround(raw)); break;
        case DType::S32: u32 = static_cast<uint32_t>(static_cast<int32_t>(std::llround(raw))); break;
        case DType::Float: { float f = static_cast<float>(raw); std::memcpy(&u32, &f, 4); break; }
        default: break;
    }
    w->assign(static_cast<size_t>(it.words()), 0);
    (*w)[0] = static_cast<uint16_t>(u32 & 0xFFFF);
    if(w->size() > 1) (*w)[1] = static_cast<uint16_t>(u32 >> 16);
    if(w->size() > 1 && it.swap_words) std::swap((*w)[0], (*w)[1]);
    return "";
}

// An address no tag is mapped to: one read or one write, answered with text.
Answer SlmpDriver::device(const DeviceRequest& rq, DeviceResult& rs)
{
    std::string err, why;
    const auto a = slmp_parse_address(rq.address, &err);
    if(!a) { rs.error = err; return Answer::ok(); }
    std::vector<uint8_t> out;
    Answer r;
    const int count = std::clamp(rq.count, 1, kDeviceMaxCount);
    if(a->dev->bit) {                                       // M, X, Y ...: in bit units
        if(static_cast<uint64_t>(a->number) + static_cast<uint64_t>(rq.write ? 1 : count) - 1 > kSlmpMaxNumber) { rs.error = "this goes past the last device number"; return Answer::ok(); }
        if(rq.write) {
            bool on = false;
            if(!device_parse_bit(rq.value, on)) { rs.error = "a bit is written with 0 or 1"; return Answer::ok(); }
            if(!write_allowed(*a, 1, why)) { rs.error = "not written: " + why; return Answer::ok(); }
            std::vector<uint8_t> data = slmp_batch_data(*a->dev, a->number, 1);
            data.push_back(on ? 0x10 : 0x00);
            r = transact(kCmdWrite, 0x0001, data, out);
        }
        else {
            r = transact(kCmdRead, 0x0001, slmp_batch_data(*a->dev, a->number, static_cast<uint16_t>(count)), out);
            if(r.kind == Outcome::Ok) {
                if(static_cast<int>(out.size()) != (count + 1) / 2) { rs.error = "the answer has another length"; return Answer::broken(rs.error); }
                for(bool b : slmp_unpack_bits(out.data(), out.size(), static_cast<size_t>(count))) rs.values.push_back(b ? "1" : "0");
            }
        }
    }
    else if(a->bit >= 0) {                                  // D100.3: a bit of a word
        if(rq.write) { rs.error = "a bit of a word is not written here: write the word"; return Answer::ok(); }
        r = transact(kCmdRead, 0x0000, slmp_batch_data(*a->dev, a->number, 1), out);
        if(r.kind == Outcome::Ok) {
            if(out.size() != 2) { rs.error = "the answer has another length"; return Answer::broken(rs.error); }
            rs.values.push_back(((out[0] | (out[1] << 8)) >> a->bit) & 1 ? "1" : "0");
        }
    }
    else {
        const std::string type = rq.type.empty() ? "int16" : rq.type;
        const int words = device_type_words(type);
        if(words == 0) { rs.error = "unknown type '" + type + "'"; return Answer::ok(); }
        const int total = rq.write ? words : words * count;
        if(static_cast<uint64_t>(a->number) + static_cast<uint64_t>(total) - 1 > kSlmpMaxNumber) { rs.error = "this goes past the last device number"; return Answer::ok(); }
        if(rq.write) {
            uint16_t w[2] = {};
            if(!device_parse(type, rq.value, w, &err)) { rs.error = err; return Answer::ok(); }
            if(!write_allowed(*a, words, why)) { rs.error = "not written: " + why; return Answer::ok(); }
            std::vector<uint8_t> data = slmp_batch_data(*a->dev, a->number, static_cast<uint16_t>(words));
            for(int k = 0; k < words; k++) { data.push_back(static_cast<uint8_t>(w[k])); data.push_back(static_cast<uint8_t>(w[k] >> 8)); }
            r = transact(kCmdWrite, 0x0000, data, out);
        }
        else {
            r = transact(kCmdRead, 0x0000, slmp_batch_data(*a->dev, a->number, static_cast<uint16_t>(total)), out);
            if(r.kind == Outcome::Ok) {
                if(static_cast<int>(out.size()) != total * 2) { rs.error = "the answer has another length"; return Answer::broken(rs.error); }
                for(int i = 0; i < count; i++) {
                    uint16_t w[2] = {};
                    for(int k = 0; k < words; k++) {
                        const size_t at = static_cast<size_t>(i * words + k) * 2;
                        w[k] = static_cast<uint16_t>(out[at] | (out[at + 1] << 8));
                    }
                    rs.values.push_back(device_format(type, w));
                }
            }
        }
    }
    if(r.kind == Outcome::Refused) rs.error = r.why;          // (the end code, in words)
    else if(r.kind == Outcome::Ok) rs.ok = true;
    if(rs.ok && rq.write) HML_INFO("slmp: %s written with %s (System > Addresses)", slmp_format_address(*a).c_str(), rq.value.c_str());
    return r;
}

} // namespace

// (driver.hpp: what one entry of this driver's "write_ranges" is - for the driver, --check and --capabilities)
const WriteRangeKind kSlmpWriteRange{ "ranges", "range", "a range like \"D0-D999\"",
                                      [](const std::string& s, std::string& err) { SlmpWriteRange r; return slmp_write_range(s, r, err); } };

std::unique_ptr<Driver> make_slmp_driver(const json& cfg)
{
    auto d = std::make_unique<SlmpDriver>(cfg);
    if(!d->ok()) return nullptr;
    return d;
}

} // namespace hml
