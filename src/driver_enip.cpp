// EtherNet/IP client driver: tags of a Rockwell ControlLogix / CompactLogix or an Omron NJ / NX,
// read and written by name with CIP explicit messages (unconnected, through the UCMM).
//
// {
//   "type": "enip",                                 // also "ethernet_ip"
//   "host": "192.168.1.10", "port": 44818,
//   "path": "1,0",                                  // the route to the CPU: port 1 (backplane), slot 0 (the default; also "slot": 0)
//                                                   //   "" or "none": no route: CompactLogix 5380, Micro800, Omron NJ / NX
//   "poll_ms": 200, "timeout_ms": 1000, "status_tag": "plc_online",
//   "reconnect_ms": 500,                            // the first wait before connecting again (doubles up to 5 s)
//   "write_ranges": ["Setpoint", "Recipe", "HMI_*"],   // optional: only these tags (and what is in them) may be written
//   "map": [
//     { "tag": "level", "addr": "Tank_Level" },                         // the type is the PLC's: BOOL, SINT .. LINT, USINT .. ULINT, REAL, LREAL, STRING
//     { "tag": "count", "addr": "Program:Main.Count" },                 // a tag of a program
//     { "tag": "speed", "addr": "Line.Speed", "scale": 0.1 },           // a member of a structure
//     { "tag": "v3",    "addr": "Values[3]" },                          // an array element
//     { "tag": "run",   "addr": "Flags.5" },                            // bit 5 of an integer
//     { "tag": "name",  "addr": "Batch_Name" },                         // a STRING
//     { "tag": "cmd",   "addr": "HMI_Start", "access": "wo", "dtype": "bool" }
//   ]
// }
//
// "dtype" is optional: every answer to a read carries the type of the value, and that is how it
// is read. A dtype that does not match is said once. For a write the type of the tag has to be
// known (the PLC refuses a write of another type): from a read, else from the dtype, else the
// driver reads the tag once first.
// Reads go as Read Tag services, many in one Multiple Service Packet that is kept within what an
// unconnected message can carry (about 500 bytes, the request and the reply). Elements of one
// array near each other are read as one Read Tag of several elements once their type is known.
// A PLC that does not know the Multiple Service Packet gets one request per tag.
// Writes: Write Tag, one value per request; a bit (Flags.5) with Read Modify Write, so the PLC
// changes that bit alone.
// The connection, the writes and the back-off are FlowDriver's (driver_flow.hpp, #483): open() is the TCP connection and
// RegisterSession; a round is the plan's requests. What an answer was:
//   - an encapsulation status (the device did not take the message) -> Refused, except 0x0064 (invalid session) -> Broken;
//   - a CIP general status -> Refused (the tags of that Read Tag greyed, said once); the Unconnected Send's own failure
//     (the module on the route could not deliver it: no controller in that slot) -> Refused as well (decided in #483);
//   - what makes the plan better, not an error: 04 / 05 / 06 / 11 / FF to a Read Tag of several array elements (they
//     are read one by one), 08 / 16 to a Multiple Service Packet (one request per tag), 11 to it (smaller packets) -
//     the round is not complete (round_complete) and is done again with the new plan;
//   - an answer to another command, request (sender context), session or service, what cannot be parsed, a closed
//     socket -> Broken; no answer within "timeout_ms" -> NoAnswer.
#include "driver_flow.hpp"
#include "enip.hpp"
#include "modbus_link.hpp"
#include "tag.hpp"
#include "util.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>

namespace hml {
namespace {

constexpr int    kMaxMessage = 500;          // bytes of a CIP message, request and reply (an unconnected message carries about 504)
constexpr int    kMaxEncap = 4096;           // of the data of an answer we take
constexpr int    kUnknownReply = 4 + 4 + kLogixStringBytes;   // the reply to a Read Tag of a type not known yet (as long as a STRING's)
constexpr uint32_t kGapElements = 8;         // array elements this far apart are read together

std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while(a < b && std::isspace(static_cast<unsigned char>(s[a]))) a++;
    while(b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
    return s.substr(a, b - a);
}
std::string lower(std::string s) { for(char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }

uint64_t get_le(const uint8_t* p, int n) { uint64_t v = 0; for(int k = n - 1; k >= 0; k--) v = (v << 8) | p[k]; return v; }
void put_le(std::vector<uint8_t>& b, uint64_t v, int n) { for(int k = 0; k < n; k++) b.push_back(static_cast<uint8_t>(v >> (8 * k))); }

// The number in the bytes of a value of this type (not a string, not a structure).
double number_of(const EnipType& t, const uint8_t* p)
{
    switch(t.code) {
        case kCipBool: return p[0] ? 1 : 0;
        case kCipSint: return static_cast<int8_t>(p[0]);
        case kCipInt: return static_cast<int16_t>(get_le(p, 2));
        case kCipDint: return static_cast<int32_t>(get_le(p, 4));
        case kCipLint: return static_cast<double>(static_cast<int64_t>(get_le(p, 8)));
        case kCipReal: { const uint32_t u = static_cast<uint32_t>(get_le(p, 4)); float f; std::memcpy(&f, &u, 4); return float32_number(f); }
        case kCipLreal: { const uint64_t u = get_le(p, 8); double d; std::memcpy(&d, &u, 8); return d; }
        default: return static_cast<double>(get_le(p, enip_type_size(t)));      // the unsigned ones
    }
}

bool is_signed(const EnipType& t) { return t.code == kCipSint || t.code == kCipInt || t.code == kCipDint || t.code == kCipLint; }

// Why this number cannot be written into a value of this type ("" = it can): outside what the type holds, or no
// number at all. It was limited to the range without a word: 70000 for an INT arrived as 32767.
std::string range_problem_of(const EnipType& t, double v)
{
    const char* name = "";
    switch(t.code) {
        case kCipSint: name = "s8"; break;
        case kCipInt: name = "s16"; break;
        case kCipDint: name = "s32"; break;
        case kCipLint: name = "s64"; break;
        case kCipUsint: case kCipByte: name = "u8"; break;
        case kCipUint: case kCipWord: name = "u16"; break;
        case kCipUdint: case kCipDword: name = "u32"; break;
        case kCipUlint: case kCipLword: name = "u64"; break;
        case kCipReal: name = "float"; break;
        case kCipLreal: name = "double"; break;
        default: break;                      // (BOOL: 0 / not 0)
    }
    std::string why = Driver::raw_range_problem(name, v);
    // in the words of the PLC: "does not fit s16 (...)" -> "does not fit INT (...)"
    if(const size_t at = why.find(std::string(" fit ") + name + " "); at != std::string::npos && *name) why.replace(at + 5, std::strlen(name), enip_type_name(t));
    return why;
}

// The bytes of a number in this type (write_value has refused what is outside its range; the limits here are a net).
void bytes_of(const EnipType& t, double v, std::vector<uint8_t>& out)
{
    out.clear();
    const int n = enip_type_size(t);
    if(t.code == kCipBool) { out.push_back(v != 0 ? 1 : 0); return; }
    if(t.code == kCipReal) { const float f = static_cast<float>(v); uint32_t u; std::memcpy(&u, &f, 4); put_le(out, u, 4); return; }
    if(t.code == kCipLreal) { uint64_t u; std::memcpy(&u, &v, 8); put_le(out, u, 8); return; }
    if(std::isnan(v)) v = 0;
    v = std::round(v);
    if(is_signed(t)) {
        const double hi = n == 8 ? 9223372036854774784.0 : std::ldexp(1.0, n * 8 - 1) - 1, lo = n == 8 ? -9223372036854775807.0 : -std::ldexp(1.0, n * 8 - 1);
        put_le(out, static_cast<uint64_t>(static_cast<int64_t>(std::clamp(v, lo, hi))), n);
    }
    else {
        const double hi = n == 8 ? 18446744073709549568.0 : std::ldexp(1.0, n * 8) - 1;
        put_le(out, static_cast<uint64_t>(std::clamp(v, 0.0, hi)), n);
    }
}

// The bytes of a value for a tag of the PLC of this type (bit >= 0: that bit of it - no bytes, the PLC changes the bit),
// or why the address does not hold it: a number outside the type (it was limited to the range without a word), a text
// longer than a STRING, a bit of what is no integer, a structure. ONE function for the question before the tag changes
// (EnipDriver::write_route, when the type is known: "dtype", or read) and the send (write_value): they cannot disagree.
// string_room: the bytes of the PLC's STRING when a read told them (0: not known). data: nullptr - only the question.
std::string enip_encode(const EnipType& type, int bit, const Value& v, size_t string_room, const std::string& name, std::vector<uint8_t>* data)
{
    if(bit >= 0) {
        const int size = enip_type_size(type);
        if(!enip_type_integer(type)) return "a bit is a bit of an integer (" + name + ": " + enip_type_name(type) + ")";
        if(bit >= size * 8) return vformat("%s has bits 0..%d", enip_type_name(type).c_str(), size * 8 - 1);
        return "";
    }
    std::vector<uint8_t> bytes;
    if(enip_type_string(type)) {
        std::string err;
        const std::string text = v.is_string() ? v.str : v.format();
        // (a longer text was cut without a word)
        if(std::string why = Driver::text_length_problem(text, kLogixStringChars); !why.empty()) return why;
        if(!enip_string_bytes(type, text, string_room, bytes, &err)) return err;
    }
    else if(enip_type_size(type) > 0 && type.code != kCipStruct) {
        if(std::string why = range_problem_of(type, v.as_number()); !why.empty()) return why;      // not limited to the range: not written
        if(data) bytes_of(type, v.as_number(), bytes);
    }
    else return name + " is " + enip_type_name(type) + ": write one of its members";
    if(data) *data = std::move(bytes);
    return "";
}

std::string text_of(const EnipType& t, const uint8_t* p, bool hex)
{
    if(t.code == kCipReal || t.code == kCipLreal) return number_text(number_of(t, p));
    const int n = enip_type_size(t);
    if(hex && t.code != kCipBool) return vformat("%0*llX", n * 2, static_cast<unsigned long long>(get_le(p, n)));
    if(t.code == kCipLint) return std::to_string(static_cast<int64_t>(get_le(p, 8)));
    if(t.code == kCipUlint || t.code == kCipLword) return std::to_string(get_le(p, 8));
    return vformat("%.0f", number_of(t, p));
}

struct Item {                          // a row of the map
    Tag*        tag = nullptr;
    EnipAddress addr;
    std::string name;                  // the address, as it is written
    std::optional<EnipType> declared;  // "dtype"
    double      scale = 1, offset = 0;
    bool        readable = true, writable = false;
    bool        blocked = false;       // it would be written, but "write_ranges" does not let it (write_route)
    size_t      read = 0;              // its tag of the PLC (reads_)
    std::string last_error;            // said once
};

struct Read {                          // one tag of the PLC (without a bit): what the rows of the map name
    EnipAddress addr;
    std::string name, key;
    std::vector<uint8_t> path;
    bool        polled = false;        // a row reads it
    bool        known = false;         // its type is known (from a reply)
    EnipType    type;
    int         reply = kUnknownReply; // bytes the reply to reading it alone takes (for the plan)
    bool        type_said = false;
    std::string last_error;            // said once
    bool        declared_wrong = false;  // the PLC refused a write in the type of "dtype": learn the type
    std::vector<size_t> items;
    // an element of a one-dimensional array: read with its neighbours
    std::string array;                 // the key of the array ("" = not an element)
    uint32_t    index = 0;
    size_t      block = 0;
    uint32_t    element = 0;           // its place in the block
};

struct Block {                         // one Read Tag of the plan
    std::vector<uint8_t> path;
    uint16_t count = 1;
    std::vector<size_t> reads;
    int request_bytes = 0, reply_bytes = 0;
    std::string array;
};

class EnipDriver final : public FlowDriver {
public:
    explicit EnipDriver(const json& cfg);
    ~EnipDriver() override { stop(); }      // (the thread calls this class's functions: ended while they are still its own)
    bool ok() const { return ok_; }
    bool writes_tag(const Tag& t) const override { for(const auto& it : items_) if(it.tag == &t && it.writable) return true; return false; }
    // (write_tag, step 4: driver.hpp) - the fit is enip_encode's, as the send's, in the type the send would write: the
    // "dtype" of the row, or the type a read told. A row whose type nobody told yet (no "dtype", not read: "wo") is
    // answered by the send (WriteResult::DoesNotFit).
    std::optional<WriteProblem> write_route(const Tag& t, const Value& v, std::string* why) const override
    {
        bool blocked = false, written = false;
        for(const auto& it : items_) {
            if(it.tag != &t) continue;
            blocked = blocked || it.blocked;
            if(!it.writable) continue;
            written = true;
            if(std::string m = misfit(it, v); !m.empty()) {
                if(why) *why = std::move(m);
                return WriteProblem::DoesNotFit;
            }
        }
        if(written) return std::nullopt;
        return blocked ? WriteProblem::NotAllowed : WriteProblem::NotWritable;
    }
    // Why the row does not hold the tag's value `v` in the type the send would write ("" = it does, or the type is not
    // known yet). Any thread.
    std::string misfit(const Item& it, const Value& v) const
    {
        std::optional<EnipType> type;
        size_t room = 0;
        {
            std::lock_guard<std::mutex> lock(types_lock_);     // (the driver's thread learns them)
            const Read& r = reads_[it.read];
            if(!r.known && it.declared && it.addr.bit < 0 && !r.declared_wrong) type = *it.declared;      // (as write_value)
            else if(r.known) { type = r.type; room = static_cast<size_t>(r.reply - 8); }
        }
        return type ? enip_encode(*type, it.addr.bit, raw_of(it, v), room, it.addr.bit >= 0 ? reads_[it.read].name : it.name, nullptr) : std::string();
    }
    bool writes_tag_as_bit(const Tag& t) const override { for(const auto& it : items_) if(it.tag == &t && it.writable && (it.addr.bit >= 0 || (it.declared && it.declared->code == kCipBool))) return true; return false; }
    const char* type() const override { return "enip"; }
    bool device_access() const override { return true; }
    std::string device_help() const override { return "Tank_Level  Program:Main.Count  Line.Speed  Values[3]  Flags.5   (the type is the PLC's; \"hex\": integers in hexadecimal)"; }

private:
    // ---- FlowDriver
    std::string describe() const override { return stream_->describe(); }
    Answer open() override;
    void   close() override { close_link(); }
    void   begin_round() override { incomplete_ = false; if(plan_dirty_) plan(); }
    size_t read_requests() const override { return requests_.size(); }
    Answer read(size_t q) override;
    bool   round_complete() const override { return !incomplete_; }
    size_t write_rows() const override { return written_.size(); }
    Tag&   write_row_tag(size_t row) const override { return *items_[written_[row]].tag; }
    std::string misfit(size_t row, const Value& v) const override { return misfit(items_[written_[row]], v); }
    Answer write(size_t row, const Value& v) override { return write_item(items_[written_[row]], v); }
    Answer read_row(size_t row, double& value) override;
    Answer device(const DeviceRequest& rq, DeviceResult& rs) override;

    // The value of the tag as the PLC holds it: scale / offset applied (a number, not a bit)
    static Value raw_of(const Item& it, const Value& v)
    {
        if(v.is_string() || it.addr.bit >= 0) return v;
        return Value::number(it.scale != 0 ? (v.as_number() - it.offset) / it.scale : v.as_number());
    }

    Answer failed() const;                    // the stream failed: Broken, with what the socket said
    void   close_link();
    // 1: all there, 0: not in time (or stopped), -1: the stream failed
    int    read_exact(uint8_t* buf, int n, std::chrono::steady_clock::time_point deadline);
    // One CIP message and its reply: Ok (`r` is the reply, its general status not looked at), Refused (an encapsulation
    // status, the route failed: `why`), else lost.
    Answer transact(const std::vector<uint8_t>& cip, uint8_t service, CipReply& r);
    Answer read_tag(const std::vector<uint8_t>& path, uint16_t count, EnipType& type, std::vector<uint8_t>& values);
    Answer learn(Read& r);
    Answer take_block(size_t b, const CipReply& reply);
    void   block_failed(size_t b, uint8_t status, const std::string& why);
    void   refused_reads(const Block& bl);
    void   apply(Read& r, const uint8_t* p, size_t len);
    void   item_error(Item& it, const std::string& why);
    // NotSent: the value or the type does not allow it (enip_encode) - nothing went out
    Answer write_value(Read& r, int bit, const Value& v, const std::optional<EnipType>& declared, const std::string& name);
    Answer write_item(Item& it, const Value& v);
    void   plan();
    bool   write_allowed(const EnipAddress& a, std::string& why) const;

    std::unique_ptr<ModbusStream> stream_;
    std::string route_text_;
    std::vector<uint8_t> route_;
    uint32_t    timeout_ms_ = 1000;
    bool        write_limited_ = false;
    std::vector<std::string> write_names_, write_prefixes_;     // lower case
    std::vector<Item> items_;
    std::vector<Read> reads_;
    std::vector<size_t> written_;                    // the rows of FlowDriver's write queue: the items that are written

    // what is read, laid out (plan)
    std::vector<Block> blocks_;
    std::vector<std::vector<size_t>> requests_;      // the blocks of each request
    std::vector<std::string> request_error_;         // per request: what was last said about it
    std::set<std::string> no_merge_;                 // arrays whose elements are read one by one
    bool        multiple_ = true;                    // the PLC takes the Multiple Service Packet
    int         reply_budget_ = kMaxMessage;
    bool        plan_dirty_ = false;
    bool        incomplete_ = false;                 // this round did not read everything

    mutable std::mutex types_lock_;               // Read::known / type / reply / declared_wrong: written by the driver's thread, asked by write_route
    uint32_t          session_ = 0;
    uint64_t          context_ = 0;
    bool              ok_ = false;
};

// One entry of "write_ranges": a tag name ("Setpoint", "Recipe": the tag and what is in it) or the beginning of
// names ("HMI_*"). The name in small letters, as it is compared.
struct EnipWriteRange { bool prefix = false; std::string name; };
static bool enip_write_range(const std::string& s, EnipWriteRange& out, std::string& err)
{
    if(!s.empty() && s.back() == '*') {
        const std::string head = s.substr(0, s.size() - 1);
        if(head.find_first_of(" \t*") == std::string::npos) { out = { true, lower(head) }; return true; }
    }
    auto a = enip_parse_address(s, &err);
    if(!a) return false;
    out = { false, lower(enip_format_address(*a)) };
    return true;
}
// ---------------------------------------------------------------- construction

EnipDriver::EnipDriver(const json& cfg)
{
    const json* map = jget(cfg, "map");
    if(!map || !map->is_array()) { HML_WARN("enip: \"map\" array missing"); return; }
    if(!jhas(cfg, "host")) { HML_ERROR("enip: \"host\" is needed"); return; }
    // the route: "path", or "slot" (on the backplane), or the backplane slot 0
    std::string err;
    if(const json* p = jget(cfg, "path"); p && !p->is_null()) {
        route_text_ = p->is_string() ? p->get<std::string>() : "";
        if(!p->is_string()) HML_WARN("enip: \"path\" is a text like \"1,0\" (or \"\" for none): none is used");
    }
    else if(jhas(cfg, "slot")) {
        const double slot = jnum(cfg, "slot", 0);
        if(slot < 0 || slot > 255) HML_WARN("enip: \"slot\" is 0..255");
        route_text_ = "1," + std::to_string(static_cast<int>(std::clamp(slot, 0.0, 255.0)));
    }
    else route_text_ = "1,0";
    if(iequals(trim(route_text_), "none")) route_text_.clear();     // (the designer leaves out an empty text)
    if(!enip_parse_route(route_text_, route_, &err)) { HML_WARN("enip: %s: no route is used", err.c_str()); route_text_.clear(); }
    FlowConfig fc;
    fc.poll_ms = static_cast<uint32_t>(driver_number(cfg, "enip", "poll_ms", 200));
    fc.timeout_ms = timeout_ms_ = static_cast<uint32_t>(driver_number(cfg, "enip", "timeout_ms", 1000));
    fc.reconnect_ms = static_cast<uint32_t>(driver_number(cfg, "enip", "reconnect_ms", 500));       // (doubled up to 5 s)
    fc.send_wait_ms = static_cast<uint32_t>(driver_number(cfg, "enip", "send_wait_ms", 0));         // (#579: 0 = none)
    fc.reconnect_max_ms = 5000;
    flow_config(fc);
    if(auto st = jstr_opt(cfg, "status_tag"); st && !st->empty()) {
        Tag* status = tags().find(*st);
        if(!status) HML_WARN("enip: unknown status_tag '%s'", st->c_str());
        flow_status_tag(status);
    }
    // "write_ranges": tag names (a tag, and what is in it: "Recipe" lets "Recipe.Speed" and
    // "Recipe[2]" be written) and beginnings of names ("HMI_*"). There but naming nothing valid: nothing is written.
    // (read by the one function of all drivers: driver.hpp)
    write_limited_ = read_write_ranges(cfg, kEnipWriteRange, [this](const std::string& s, std::string& why) {
        EnipWriteRange r;
        if(!enip_write_range(s, r, why)) return false;
        (r.prefix ? write_prefixes_ : write_names_).push_back(r.name);
        return true;
    }, "enip").limited;
    stream_ = make_tcp_stream(jstr(cfg, "host", "127.0.0.1"), static_cast<uint16_t>(driver_number(cfg, "enip", "port", 44818)), timeout_ms_);

    std::map<std::string, size_t> by_key;
    for(const json& m : *map) {
        std::string tagname = jstr(m, "tag", "");
        Tag* tag = tags().find(tagname);
        if(!tag) { HML_WARN("enip: unknown tag '%s'", tagname.c_str()); continue; }
        auto addr = enip_parse_address(jstr(m, "addr", ""), &err);
        if(!addr) { HML_WARN("enip: tag '%s': %s", tagname.c_str(), err.c_str()); continue; }
        Item it;
        it.tag = tag;
        it.addr = *addr;
        it.name = enip_format_address(*addr);
        if(auto dt = jstr_opt(m, "dtype"); dt && !dt->empty()) {
            it.declared = enip_type_from_name(*dt);
            if(!it.declared) HML_WARN("enip: tag '%s': unknown dtype '%s' ignored (bool, sint, int, dint, lint, usint, uint, udint, ulint, real, lreal, string; the PLC says the type anyway)", tagname.c_str(), dt->c_str());
            else if(addr->bit >= 0 && it.declared->code != kCipBool) {
                HML_WARN("enip: tag '%s': %s is a bit, dtype '%s' ignored (a dtype names the type of the integer the bit is in only as \"bool\")", tagname.c_str(), it.name.c_str(), dt->c_str());
                it.declared.reset();
            }
            else if(addr->bit >= 0) it.declared.reset();
        }
        EnipAddress base = *addr;
        base.bit = -1;
        if(enip_tag_path(base).empty()) { HML_WARN("enip: tag '%s': %s is too long for a request", tagname.c_str(), it.name.c_str()); continue; }
        it.scale = jnum(m, "scale", 1);
        it.offset = jnum(m, "offset", 0);
        const std::string access = map_access(m, "rw", type(), tagname);       // (one it does not know: read only)
        it.readable = access != "wo";
        it.writable = access != "ro";
        std::string why;
        if(it.writable && !write_allowed(*addr, why)) {
            HML_WARN("enip: tag '%s': %s is not written (%s)", tagname.c_str(), it.name.c_str(), why.c_str());
            it.writable = false;
            it.blocked = true;
        }
        if(!it.readable && !it.writable) continue;
        // rows that name the same tag of the PLC (or bits of one integer) share its read
        const std::string key = enip_base_key(*addr);
        auto found = by_key.find(key);
        if(found == by_key.end()) {
            Read r;
            r.addr = base;
            r.name = enip_format_address(base);
            r.key = key;
            r.path = enip_tag_path(base);
            const EnipSegment& last = base.segments.back();
            if(last.index.size() == 1) {
                EnipAddress arr = base;
                arr.segments.back().index.clear();
                r.array = enip_base_key(arr);
                r.index = last.index[0];
            }
            found = by_key.emplace(key, reads_.size()).first;
            reads_.push_back(std::move(r));
        }
        Read& r = reads_[found->second];
        if(it.declared && addr->bit < 0 && !r.known) { r.type = *it.declared; r.reply = 4 + 4 + std::max(enip_type_size(*it.declared), 1); }
        it.read = found->second;
        r.items.push_back(items_.size());
        if(it.readable) r.polled = true;
        if(it.writable) written_.push_back(items_.size());
        items_.push_back(std::move(it));
    }
    plan();
    ok_ = true;
}

bool EnipDriver::write_allowed(const EnipAddress& a, std::string& why) const
{
    if(!write_limited_) return true;
    const std::string s = lower(enip_format_address(a));
    for(const std::string& n : write_names_) {
        if(s.compare(0, n.size(), n) == 0 && (s.size() == n.size() || s[n.size()] == '.' || s[n.size()] == '[')) return true;
    }
    for(const std::string& p : write_prefixes_) if(s.compare(0, p.size(), p) == 0) return true;
    why = "outside \"write_ranges\"";
    return false;
}

// Lay out what is read: the elements of one array near each other (of a known type) are one
// Read Tag; the Read Tags go into as few Multiple Service Packets as fit into a message.
void EnipDriver::plan()
{
    plan_dirty_ = false;
    blocks_.clear();
    requests_.clear();
    std::map<std::string, std::vector<size_t>> arrays;
    std::vector<size_t> alone;
    for(size_t i = 0; i < reads_.size(); i++) {
        const Read& r = reads_[i];
        if(!r.polled) continue;
        const int size = r.known ? enip_type_size(r.type) : 0;
        if(!r.array.empty() && size > 0 && !no_merge_.count(r.array)) arrays[r.array].push_back(i);
        else alone.push_back(i);
    }
    auto add = [&](size_t i) {
        Read& r = reads_[i];
        Block b;
        b.path = r.path;
        b.reads.push_back(i);
        b.reply_bytes = r.reply;
        r.block = blocks_.size();
        r.element = 0;
        blocks_.push_back(std::move(b));
    };
    for(size_t i : alone) add(i);
    for(auto& [key, list] : arrays) {
        std::sort(list.begin(), list.end(), [&](size_t a, size_t b) { return reads_[a].index < reads_[b].index; });
        Block* cur = nullptr;
        uint32_t first = 0;
        for(size_t i : list) {
            Read& r = reads_[i];
            const int size = enip_type_size(r.type);
            const int head = r.type.code == kCipStruct ? 8 : 6;
            const uint64_t count = cur ? static_cast<uint64_t>(r.index - first) + 1 : 1;
            const bool same_type = cur && reads_[cur->reads[0]].type == r.type;
            if(cur && same_type && r.index - (first + cur->count - 1) <= kGapElements + 1 && count <= 0xFFFF &&
               head + static_cast<int>(count) * size <= reply_budget_ - kEnipMultipleReplyHead - kEnipMultipleEach) {
                cur->count = static_cast<uint16_t>(count);
                cur->reply_bytes = head + static_cast<int>(count) * size;
                cur->reads.push_back(i);
                r.block = static_cast<size_t>(cur - blocks_.data());
                r.element = r.index - first;
                continue;
            }
            add(i);
            cur = &blocks_.back();
            cur->array = key;
            first = r.index;
        }
    }
    for(Block& b : blocks_) b.request_bytes = 2 + static_cast<int>(b.path.size()) + 2;
    // each block into the first request that still has room, the request and its reply
    std::vector<int> req, rep;
    for(size_t b = 0; b < blocks_.size(); b++) {
        const Block& bl = blocks_[b];
        size_t q = 0;
        if(multiple_) {
            for(; q < requests_.size(); q++) {
                if(req[q] + kEnipMultipleEach + bl.request_bytes <= kMaxMessage && rep[q] + kEnipMultipleEach + bl.reply_bytes <= reply_budget_) break;
            }
        }
        else q = requests_.size();
        if(q == requests_.size()) { requests_.emplace_back(); req.push_back(kEnipMultipleRequestHead); rep.push_back(kEnipMultipleReplyHead); }
        requests_[q].push_back(b);
        req[q] += kEnipMultipleEach + bl.request_bytes;
        rep[q] += kEnipMultipleEach + bl.reply_bytes;
    }
    request_error_.assign(requests_.size(), "");
}

// ---------------------------------------------------------------- messages

int EnipDriver::read_exact(uint8_t* buf, int n, std::chrono::steady_clock::time_point deadline)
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

Answer EnipDriver::failed() const
{
    return Answer::broken(stream_->last_error().empty() ? "connection closed" : stream_->last_error());
}

// The TCP connection, then a session (RegisterSession).
Answer EnipDriver::open()
{
    session_ = 0;
    if(!stream_->open()) return Answer::broken(stream_->last_error());
    const uint64_t ctx = ++context_;
    const std::vector<uint8_t> rq = enip_register_session(ctx);
    if(!stream_->write(rq.data(), static_cast<int>(rq.size()))) return failed();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    uint8_t h[kEnipHeader];
    if(const int r = read_exact(h, kEnipHeader, deadline); r != 1) return r == 0 ? Answer::no_answer("no answer to RegisterSession (is this an EtherNet/IP device?)") : failed();
    EnipHeader hd;
    enip_parse_header(h, kEnipHeader, hd);
    if(hd.length > 64) return Answer::broken("not an EtherNet/IP answer");
    uint8_t data[64];
    if(const int r = read_exact(data, hd.length, deadline); r != 1) return r == 0 ? Answer::no_answer("the answer to RegisterSession is cut off") : failed();
    std::string err;
    if(hd.context != ctx && hd.command == kEnipRegisterSession) return Answer::broken("RegisterSession: answer to another request");
    if(!enip_parse_register_reply(hd, data, hd.length, &err)) return Answer::refused(err);
    session_ = hd.session;
    HML_INFO("enip %s: session 0x%08X, route \"%s\"", stream_->describe().c_str(), session_, route_text_.c_str());
    return Answer::ok();
}

void EnipDriver::close_link()
{
    if(stream_->is_open() && session_) {
        const std::vector<uint8_t> b = enip_unregister_session(session_, ++context_);
        stream_->write(b.data(), static_cast<int>(b.size()));
    }
    session_ = 0;
    stream_->close();
}

// One CIP message and its reply. Every failure on the connection (also a timeout or an answer we do not understand)
// means: start over with a new connection (FlowDriver), so that a late answer cannot be taken for the next one.
Answer EnipDriver::transact(const std::vector<uint8_t>& cip, uint8_t service, CipReply& r)
{
    const uint64_t ctx = ++context_;
    const std::vector<uint8_t> rq = enip_send_rr_data(session_, ctx, cip, route_, timeout_ms_);
    if(!stream_->write(rq.data(), static_cast<int>(rq.size()))) return failed();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    uint8_t h[kEnipHeader];
    if(const int got = read_exact(h, kEnipHeader, deadline); got != 1) return got == 0 ? Answer::no_answer("timeout") : failed();
    EnipHeader hd;
    enip_parse_header(h, kEnipHeader, hd);
    if(hd.length > kMaxEncap) return Answer::broken("not an EtherNet/IP answer (or one too long)");
    std::vector<uint8_t> body(hd.length);
    if(hd.length) {
        if(const int got = read_exact(body.data(), hd.length, deadline); got != 1) return got == 0 ? Answer::no_answer("timeout") : failed();
    }
    if(hd.command != kEnipSendRRData) return Answer::broken(vformat("answer to another command (0x%04X)", hd.command));
    if(hd.context != ctx) return Answer::broken("answer to another request");
    if(hd.session != session_) return Answer::broken("answer in another session");
    if(hd.status) {
        // The device did not take the message, in the encapsulation (not with a CIP status). The session goes on -
        // unless it is the session that is not valid.
        if(hd.status == 0x0064) return Answer::broken(enip_encap_status_text(hd.status));
        return Answer::refused("the device refused the message: " + enip_encap_status_text(hd.status));
    }
    std::vector<uint8_t> msg;
    std::string err;
    if(!enip_parse_rr_data(body.data(), static_cast<int>(body.size()), msg, &err) || !enip_parse_reply(msg.data(), static_cast<int>(msg.size()), r, &err))
        return Answer::broken(err);
    if(!route_.empty() && r.service == (kCipUnconnectedSend | 0x80) && service != kCipUnconnectedSend) {
        // the module on the way could not deliver it: no controller there, or the route is wrong - a refusal: the tags
        // greyed, the connection kept (decided in #483; it was a new connection each time)
        return Answer::refused("the route \"" + route_text_ + "\" to the controller failed: " + enip_status_text(r.status, r.ext));
    }
    if(r.service != (service | 0x80)) return Answer::broken(vformat("answer to another service (0x%02X)", r.service));
    return Answer::ok();
}

Answer EnipDriver::read_tag(const std::vector<uint8_t>& path, uint16_t count, EnipType& type, std::vector<uint8_t>& values)
{
    CipReply r;
    if(Answer a = transact(enip_read_tag(path, count), kCipReadTag, r); a.kind != Outcome::Ok) return a;
    if(r.status) return Answer::refused(enip_status_text(r.status, r.ext));
    std::string err;
    if(!enip_parse_read_data(r.data, count, type, values, &err)) return Answer::broken(err);
    return Answer::ok();
}

// The type of a tag no read has told yet: one read.
Answer EnipDriver::learn(Read& r)
{
    EnipType type;
    std::vector<uint8_t> values;
    if(Answer a = read_tag(r.path, 1, type, values); a.kind != Outcome::Ok) return a;
    if(!r.known || r.type != type) plan_dirty_ = r.polled;
    std::lock_guard<std::mutex> lock(types_lock_);
    r.known = true;
    r.type = type;
    r.reply = 4 + 4 + static_cast<int>(values.size());
    return Answer::ok();
}

// ---------------------------------------------------------------- reading

void EnipDriver::item_error(Item& it, const std::string& why)
{
    it.tag->set_device_refused(true);            // (what it shows is not what the PLC holds: greyed, comm_watch.hpp)
    if(it.last_error == why) return;
    it.last_error = why;
    HML_WARN("enip: tag '%s' (%s): %s", it.tag->name().c_str(), it.name.c_str(), why.c_str());
}

void EnipDriver::apply(Read& r, const uint8_t* p, size_t len)
{
    if(!r.last_error.empty()) { HML_INFO("enip: %s can be read again", r.name.c_str()); r.last_error.clear(); }
    const int size = enip_type_size(r.type);
    const bool string = enip_type_string(r.type);
    for(size_t i : r.items) {
        Item& it = items_[i];
        if(!it.readable) continue;
        if(it.declared && !r.type_said && *it.declared != r.type && it.addr.bit < 0) {
            r.type_said = true;
            HML_WARN("enip: tag '%s': %s is %s in the PLC, not %s (\"dtype\"): read as %s", it.tag->name().c_str(), r.name.c_str(),
                     enip_type_name(r.type).c_str(), enip_type_name(*it.declared).c_str(), enip_type_name(r.type).c_str());
        }
        // (asked after the answer is in: a write queued while the read was on the wire is newer)
        if(write_pending(*it.tag)) continue;
        if(it.addr.bit >= 0) {
            if(!enip_type_integer(r.type)) { item_error(it, "a bit is a bit of an integer (" + r.name + ": " + enip_type_name(r.type) + ")"); continue; }
            if(it.addr.bit >= size * 8) { item_error(it, vformat("%s has bits 0..%d", enip_type_name(r.type).c_str(), size * 8 - 1)); continue; }
            it.last_error.clear();
            it.tag->set_number_from_device(static_cast<double>((p[it.addr.bit / 8] >> (it.addr.bit % 8)) & 1), this);
            continue;
        }
        if(string) { it.last_error.clear(); it.tag->set_from_device(Value::string(enip_string_value(r.type, p, len)), this); continue; }
        if(size <= 0 || r.type.code == kCipStruct) {
            item_error(it, r.type.code == kCipStruct ? r.name + " is " + enip_type_name(r.type) + ": map one of its members (" + r.name + ".Member)"
                                                     : "the PLC answered with " + enip_type_name(r.type) + ", which this driver does not read");
            continue;
        }
        it.last_error.clear();
        it.tag->set_number_from_device(number_of(r.type, p) * it.scale + it.offset, this);
    }
}

// The tags of this Read Tag do not hold the machine's values any more: shown greyed, their alarms "not checked" (they kept
// the last value, shown as good - review 4, SAF11; taken back by the next value).
void EnipDriver::refused_reads(const Block& bl)
{
    for(size_t r : bl.reads)
        for(size_t i : reads_[r].items) if(items_[i].readable) items_[i].tag->set_device_refused(true);
}

void EnipDriver::block_failed(size_t b, uint8_t status, const std::string& why)
{
    Block& bl = blocks_[b];
    // one of the elements is not there (the array is shorter, an element went beyond it): read
    // them one by one, to find which. (Other refusals - busy, not allowed - are the whole array's.)
    const bool elements = status == 0x04 || status == 0x05 || status == 0x06 || status == 0x11 || status == 0xFF;
    if(bl.count > 1 && elements) {
        HML_INFO("enip: reading %u elements of %s together failed (%s): they are read one by one", static_cast<unsigned>(bl.count), reads_[bl.reads[0]].name.c_str(), why.c_str());
        no_merge_.insert(bl.array);
        plan_dirty_ = true;
        incomplete_ = true;                  // (not an error: the round is done again with the new plan - round_complete)
        return;
    }
    Read& r = reads_[bl.reads[0]];
    refused_reads(bl);
    if(r.last_error == why) return;
    for(size_t i : bl.reads) reads_[i].last_error = why;
    HML_WARN("enip: reading %s%s: the PLC refused: %s", r.name.c_str(), bl.count > 1 ? vformat(" (and %u elements after it)", static_cast<unsigned>(bl.count - 1)).c_str() : "", why.c_str());
}

// The reply to one Read Tag of the plan. Broken: a reply that is not what was asked for.
Answer EnipDriver::take_block(size_t b, const CipReply& reply)
{
    Block& bl = blocks_[b];
    if(reply.status) { block_failed(b, reply.status, enip_status_text(reply.status, reply.ext)); return Answer::ok(); }
    EnipType type;
    std::vector<uint8_t> values;
    std::string err;
    if(!enip_parse_read_data(reply.data, bl.count, type, values, &err)) return Answer::broken("reading " + reads_[bl.reads[0]].name + ": " + err);
    const int size = enip_type_size(type);
    for(size_t i : bl.reads) {
        Read& r = reads_[i];
        if(!r.known || r.type != type) plan_dirty_ = true;       // (now it can be merged, or its size is known)
        const int alone = 4 + 4 + (size > 0 ? size : static_cast<int>(values.size()));
        if(alone > r.reply || (size > 0 && alone != r.reply)) plan_dirty_ = true;
        {
            std::lock_guard<std::mutex> lock(types_lock_);
            r.known = true;
            r.type = type;
            r.reply = size > 0 ? alone : std::max(alone + 16, r.reply);
        }
        const size_t at = static_cast<size_t>(r.element) * static_cast<size_t>(size > 0 ? size : 0);
        if(size > 0 && at + static_cast<size_t>(size) > values.size()) return Answer::broken("reading " + r.name + ": the reply is too short");   // (parse_read_data saw to it already)
        apply(r, values.data() + at, size > 0 ? static_cast<size_t>(size) : values.size());
    }
    return Answer::ok();
}

// One request of the plan: a Read Tag, or a Multiple Service Packet of them.
Answer EnipDriver::read(size_t q)
{
    const std::vector<size_t>& list = requests_[q];
    // (the PLC said in this round that it does not take the Multiple Service Packet: the new plan comes with the next)
    if(!multiple_ && list.size() > 1) { incomplete_ = true; return Answer::ok(); }
    std::vector<std::vector<uint8_t>> services;
    for(size_t b : list) services.push_back(enip_read_tag(blocks_[b].path, blocks_[b].count));
    CipReply r;
    // the whole request refused: the values stay, said once (per request)
    auto refused = [&](const std::string& reason) {
        for(size_t b : list) refused_reads(blocks_[b]);
        if(request_error_[q] != reason) {
            request_error_[q] = reason;
            HML_WARN("enip: reading %s%s: the PLC refused: %s", reads_[blocks_[list[0]].reads[0]].name.c_str(), list.size() > 1 ? " ..." : "", reason.c_str());
        }
        return Answer::refused(reason);
    };
    if(services.size() == 1) {
        const Answer a = transact(services[0], kCipReadTag, r);
        if(a.kind == Outcome::Refused) return refused(a.why);
        if(a.kind != Outcome::Ok) return a;
        request_error_[q].clear();
        return take_block(list[0], r);
    }
    const Answer a = transact(enip_multiple(services), kCipMultiple, r);
    if(a.kind == Outcome::Refused) return refused(a.why);
    if(a.kind != Outcome::Ok) return a;
    if(r.status == 0x08 || r.status == 0x16) {
        // (a Micro800, a simple adapter): one request per tag from now on - not an error, the round is done again
        HML_INFO("enip %s: the PLC does not take the Multiple Service Packet (%s): one request per tag", stream_->describe().c_str(), enip_status_text(r.status, r.ext).c_str());
        multiple_ = false;
        plan_dirty_ = true;
        incomplete_ = true;
        return Answer::ok();
    }
    if(r.status == 0x11 && reply_budget_ > 150) { reply_budget_ -= 100; plan_dirty_ = true; incomplete_ = true; return Answer::ok(); }    // (smaller packets)
    std::vector<CipReply> replies;
    std::string err;
    if(r.status && r.status != 0x1E && r.data.empty()) return refused(enip_status_text(r.status, r.ext));
    request_error_[q].clear();
    if(!enip_parse_multiple(r.data, services.size(), replies, &err)) return Answer::broken(err);
    for(size_t k = 0; k < replies.size(); k++) {
        if(replies[k].service != (kCipReadTag | 0x80)) return Answer::broken("a reply in the Multiple Service Packet is to another service");
    }
    for(size_t k = 0; k < replies.size(); k++) if(Answer t = take_block(list[k], replies[k]); t.kind != Outcome::Ok) return t;
    return Answer::ok();
}

// inc / dec / toggle (FlowDriver::read_modify): the row's tag of the PLC alone (a bit: of the integer that holds it)
Answer EnipDriver::read_row(size_t row, double& value)
{
    const Item& it = items_[written_[row]];
    Read& r = reads_[it.read];
    EnipType type;
    std::vector<uint8_t> values;
    if(Answer a = read_tag(r.path, 1, type, values); a.kind != Outcome::Ok) return a;
    if(!r.known || r.type != type) plan_dirty_ = r.polled;
    {
        std::lock_guard<std::mutex> lock(types_lock_);
        r.known = true;
        r.type = type;
    }
    const int size = enip_type_size(type);
    if(it.addr.bit >= 0) {
        if(!enip_type_integer(type) || it.addr.bit >= size * 8 || static_cast<size_t>(it.addr.bit / 8) >= values.size())
            return Answer::refused("a bit is a bit of an integer (" + r.name + ": " + enip_type_name(type) + ")");
        value = static_cast<double>((values[static_cast<size_t>(it.addr.bit / 8)] >> (it.addr.bit % 8)) & 1);
        return Answer::ok();
    }
    if(size <= 0 || type.code == kCipStruct || enip_type_string(type) || values.size() < static_cast<size_t>(size))
        return Answer::refused(r.name + " is " + enip_type_name(type) + ", not a number");
    value = number_of(type, values.data()) * it.scale + it.offset;
    return Answer::ok();
}

// ---------------------------------------------------------------- writing

// A value into the tag of the PLC (a bit of it, bit >= 0). why: the PLC's refusal, or what is wrong with the value.
Answer EnipDriver::write_value(Read& r, int bit, const Value& v, const std::optional<EnipType>& declared, const std::string& name)
{
    if(!r.known && declared && bit < 0 && !r.declared_wrong) { std::lock_guard<std::mutex> lock(types_lock_); r.type = *declared; }
    else if(!r.known) {
        if(Answer a = learn(r); a.kind != Outcome::Ok) return a;
    }
    const EnipType type = r.type;
    std::vector<uint8_t> data;
    // (a bit: what the type allows; the name in the words is the PLC's tag (r.name) for a bit, the row's for a structure)
    if(std::string why = enip_encode(type, bit, v, r.known ? static_cast<size_t>(r.reply - 8) : 0, bit >= 0 ? r.name : name, &data); !why.empty())
        return Answer::not_sent(why);
    CipReply reply;
    const Answer a = bit >= 0 ? transact(enip_write_bit(r.path, enip_type_size(type), bit, v.as_number() != 0), kCipReadModifyWrite, reply)
                              : transact(enip_write_tag(r.path, type, 1, data.data(), data.size()), kCipWriteTag, reply);
    if(a.kind != Outcome::Ok) return a;
    if(reply.status) {
        if(!r.known) { std::lock_guard<std::mutex> lock(types_lock_); r.declared_wrong = true; }   // (the dtype was wrong, maybe: learn the type next time)
        return Answer::refused(enip_status_text(reply.status, reply.ext));
    }
    return Answer::ok();
}

Answer EnipDriver::write_item(Item& it, const Value& v)
{
    // (the heartbeat on a tag the PLC says is a BOOL: it would never change - driver.hpp heartbeat_on_bit)
    if(it.tag == heartbeat_tag() && it.read < reads_.size() && reads_[it.read].known && reads_[it.read].type.code == kCipBool) heartbeat_on_bit();
    Answer a = write_value(reads_[it.read], it.addr.bit, raw_of(it, v), it.declared, it.name);
    if(a.kind == Outcome::Refused && !heartbeat_quiet(*it.tag)) HML_WARN("enip: writing '%s' (%s): the PLC refused: %s", it.tag->name().c_str(), it.name.c_str(), a.why.c_str());
    // (NotSent: not the device's refusal - nothing was sent; write_done says it: "enip: writing '<tag>': <row>: <why> - not written".
    // It was said as one, and the OFF of a held button kept a lasting "refused by the device" sign: #452 BUG-3)
    if(a.kind == Outcome::NotSent) a.why = it.name + ": " + a.why;
    return a;
}

// ---------------------------------------------------------------- an address without a tag (System > Addresses)

Answer EnipDriver::device(const DeviceRequest& rq, DeviceResult& rs)
{
    std::string err, why;
    const auto a = enip_parse_address(rq.address, &err);
    if(!a) { rs.error = err; return Answer::ok(); }
    EnipAddress base = *a;
    base.bit = -1;
    Read r;
    r.addr = base;
    r.name = enip_format_address(base);
    r.path = enip_tag_path(base);
    if(r.path.empty()) { rs.error = "the name is too long for a request"; return Answer::ok(); }
    const bool hex = rq.type == "hex";
    Answer res;
    if(rq.write) {
        if(!write_allowed(*a, why)) { rs.error = "not written: " + why; return Answer::ok(); }
        const std::string value = trim(rq.value);
        if(a->bit >= 0) {
            bool on = false;
            if(!device_parse_bit(value, on)) { rs.error = "a bit is written with 0 or 1"; return Answer::ok(); }
            res = write_value(r, a->bit, Value::number(on ? 1 : 0), std::nullopt, r.name);
        }
        else {
            res = learn(r);
            if(res.kind == Outcome::Ok) {
                // the text as a value of the PLC's type
                Value v = Value::string(rq.value);
                if(!enip_type_string(r.type)) {
                    const EnipType t = r.type;
                    char* end = nullptr;
                    bool good = !value.empty();
                    double d = 0;
                    if(t.code == kCipBool) { bool on = false; good = device_parse_bit(value, on); d = on ? 1 : 0; }
                    else if(t.code == kCipReal || t.code == kCipLreal) { d = std::strtod(value.c_str(), &end); good = good && *end == '\0' && std::isfinite(d); }
                    else if(enip_type_integer(t)) {
                        const int n = enip_type_size(t);
                        std::string s = value;
                        const bool as_hex = hex || (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'));
                        if(as_hex && s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s.erase(0, 2);
                        if(as_hex) {
                            good = !s.empty() && s.size() <= static_cast<size_t>(n * 2) && s.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
                            if(!good) { rs.error = vformat("in hexadecimal, %s takes 0 .. %s", enip_type_name(t).c_str(), std::string(static_cast<size_t>(n * 2), 'F').c_str()); return Answer::ok(); }
                            const uint64_t u = std::strtoull(s.c_str(), nullptr, 16);
                            // (the bits as they are: a signed type takes the pattern)
                            std::vector<uint8_t> bytes;
                            put_le(bytes, u, n);
                            d = number_of(t, bytes.data());
                        }
                        else {
                            good = good && s.find_first_not_of("+-0123456789") == std::string::npos && s.size() <= 21;
                            d = good ? std::strtod(s.c_str(), &end) : 0;
                            good = good && end && *end == '\0';
                            const double lo = is_signed(t) ? -std::ldexp(1.0, n * 8 - 1) : 0, hi = is_signed(t) ? std::ldexp(1.0, n * 8 - 1) - 1 : std::ldexp(1.0, n * 8) - 1;
                            if(good && (d < lo || d > hi)) { rs.error = vformat("%s takes %.0f .. %.0f", enip_type_name(t).c_str(), lo, hi); return Answer::ok(); }
                        }
                    }
                    else { rs.error = r.name + " is " + enip_type_name(t) + ": write one of its members"; return Answer::ok(); }
                    if(!good) { rs.error = vformat("not a value for %s", enip_type_name(t).c_str()); return Answer::ok(); }
                    v = Value::number(d);
                }
                res = write_value(r, -1, v, std::nullopt, r.name);
            }
        }
    }
    else {
        const int count = std::clamp(rq.count, 1, kDeviceMaxCount);
        EnipType type;
        std::vector<uint8_t> values;
        res = read_tag(r.path, static_cast<uint16_t>(a->bit >= 0 ? 1 : count), type, values);
        if(res.kind == Outcome::Ok) {
            const int size = enip_type_size(type);
            if(a->bit >= 0) {
                if(!enip_type_integer(type)) { rs.error = "a bit is a bit of an integer (" + r.name + ": " + enip_type_name(type) + ")"; return Answer::ok(); }
                if(a->bit >= size * 8) { rs.error = vformat("%s has bits 0..%d", enip_type_name(type).c_str(), size * 8 - 1); return Answer::ok(); }
                for(int i = a->bit; i < std::min(a->bit + count, size * 8); i++) rs.values.push_back((values[static_cast<size_t>(i / 8)] >> (i % 8)) & 1 ? "1" : "0");
            }
            else if(enip_type_string(type)) {
                for(int i = 0; i < (size > 0 ? count : 1); i++) {
                    const size_t at = static_cast<size_t>(i) * static_cast<size_t>(size);
                    rs.values.push_back(enip_string_value(type, values.data() + at, size > 0 ? std::min(values.size() - at, static_cast<size_t>(size)) : values.size()));
                }
            }
            else if(size > 0 && type.code != kCipStruct) {
                for(int i = 0; i < count; i++) rs.values.push_back(text_of(type, values.data() + static_cast<size_t>(i) * static_cast<size_t>(size), hex));
            }
            else { rs.error = r.name + " is " + enip_type_name(type) + ": name one of its members"; return Answer::ok(); }
        }
    }
    // (the route failed: said as it is - the module on the way answered, not the PLC)
    if(res.kind == Outcome::Refused) rs.error = res.why.compare(0, 10, "the route ") == 0 ? res.why : "the PLC refused: " + res.why;
    else if(res.kind == Outcome::NotSent) rs.error = res.why;
    else if(res.lost()) rs.error = "no answer";
    else rs.ok = true;
    if(rs.ok && rq.write) HML_INFO("enip: %s written with %s (System > Addresses)", enip_format_address(*a).c_str(), rq.value.c_str());
    return res;
}

} // namespace

// (driver.hpp: what one entry of this driver's "write_ranges" is - for the driver, --check and --capabilities)
const WriteRangeKind kEnipWriteRange{ "tag names", "tag name", "a tag name like \"Setpoint\", \"Recipe\" or \"HMI_*\"",
                                      [](const std::string& s, std::string& err) { EnipWriteRange r; return enip_write_range(s, r, err); } };

std::unique_ptr<Driver> make_enip_driver(const json& cfg)
{
    auto d = std::make_unique<EnipDriver>(cfg);
    if(!d->ok()) return nullptr;
    return d;
}

} // namespace hml
