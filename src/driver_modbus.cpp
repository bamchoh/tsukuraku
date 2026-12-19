// Modbus client drivers: Modbus TCP, Modbus RTU and Modbus ASCII.
//
// {
//   "type": "modbus_tcp",
//   "host": "192.168.0.10", "port": 502, "unit_id": 1,
//   "poll_ms": 200, "timeout_ms": 1000,
//   "reconnect_ms": 500,                   // the first wait before connecting again (doubles up to 5 s)
//   "status_tag": "plc_online",            // optional bool tag: connection state
//   "read_max": 1,                         // the most registers one read asks for (1 .. 125; 1 = one item a request)
//   "map": [
//     { "tag": "speed", "area": "holding", "addr": 0, "dtype": "u16", "scale": 1, "offset": 0 },
//     { "tag": "temp",  "area": "input",   "addr": 10, "dtype": "s16", "scale": 0.1 },
//     { "tag": "flow",  "area": "holding", "addr": 20, "dtype": "float", "swap_words": false },
//     { "tag": "run",   "area": "coil",    "addr": 0 },
//     { "tag": "fault", "area": "discrete","addr": 3 },
//     { "tag": "cmd",   "area": "holding", "addr": 5, "access": "wo" },  // write only, never polled
//     { "tag": "temp2", "area": "input",   "addr": 10, "unit_id": 2 }    // another unit on the same line
//   ]
// }
//
// {
//   "type": "modbus_rtu",                  // or "modbus_ascii"
//   "device": "/dev/ttyUSB0",              // serial port ("COM4" on Windows)
//   "baud": 9600, "data_bits": 8, "parity": "none", "stop_bits": 1,
//   "unit_id": 1, "poll_ms": 200, "timeout_ms": 500, "reconnect_ms": 500, "status_tag": "plc_online",
//   "map": [ ... ]                         // as above
// }
//   Defaults: modbus_rtu 9600 8N1, modbus_ascii 9600 7E1. Instead of "device", "host" + "port"
//   send the same frames through a TCP connection (serial-to-Ethernet gateway).
//
// area:   coil (FC1/FC5) | discrete (FC2) | holding (FC3/FC6/FC16) | input (FC4)
// dtype:  bool | u16 | s16 | u32 | s32 | float   (32-bit types occupy two registers, big-endian
//         word order unless "swap_words" is true)
// access: "rw" (default for coil/holding) | "ro" | "wo"
// "write_ranges": ["holding:100-199", "coil:0-15"]   optional: only these registers and coils may be written (as
//         with slmp / fins / s7 / enip: a list that is there and names no valid range lets nothing be written)
//
// The connection, the rounds, the write queue and the back-off are FlowDriver's (driver_flow.hpp, #483). Each mapped
// item that is read is one request of a round (as in 0.9.1: neighbours are never asked together) - unless "read_max" is
// more than 1 (asked for by the user, off by default: always-on block reads were taken out in #450 because some
// devices never came back). Then items of one unit and area whose addresses touch or overlap share a request of at most
// read_max registers (coils / discrete inputs: 16 per register, at most 2000); a gap is never read. A request of
// several items that is not answered as asked:
//   - exception 1 / 2 / 3 (function, address, value: the request) -> its items are read one by one from now on (to
//     find the address refused); another exception is the items' (greyed, as one item's would be);
//   - an answer of another length -> every request of that unit is one item from now on;
//   - no answer -> the first item is asked alone at once, and its answer (or none) is the unit's. It answers: every
//     request of that unit is one item from now on. It does not either (the unit is away - a cable, a restart): one
//     item a request until it answers, then merged again - unless the merged request had not been answered since the
//     last time (then for good: a device that drops long requests is not asked them again and again);
//   - the connection closed or broken -> as no answer, without the first item (the connection is made anew);
//   in each case it is said, and the round is done again with the new plan (round_complete).
// What an answer was:
//   Modbus TCP:
//   - an exception 01 .. 06 (and any other but 0A / 0B) -> Refused: the tag greyed, said once per item;
//   - 0x0A "gateway path unavailable" / 0x0B "target device failed to respond" -> Refused for the UNIT (decided in
//     #483): its rows are greyed, "unit u" is in not_answering (the badge), its other rows are not asked in this round,
//     the connection stays; a write that gets it is told "Not sent (no answer)";
//   - an answer to a transaction nobody asked with, a frame of a length that cannot be or cut short, an answer to
//     another function, a read answered with fewer bytes than asked for -> Broken (a new connection);
//   - no answer within timeout_ms -> NoAnswer. With one unit it is the connection's: a new one, as ever. With several
//     (a gateway) it is the unit's (#523): its rows greyed, "unit u" in not_answering, asked again after a rest
//     (reconnect_ms, doubling up to 5 s: FlowDriver T15);
//     the connection is made anew only when no unit answers (FlowDriver T11). The request's transaction id is
//     remembered (the last 16 that timed out): its answer, if it comes later, is dropped and the wait for the answer
//     on the wire goes on.
//   Modbus RTU / ASCII (FlowConfig::shared_line - a serial port, or the frames through a TCP gateway):
//   - no answer within timeout_ms, a damaged frame (CRC / LRC), an answer from another unit or to another function, a
//     read answered short -> NoAnswer for the unit: its rows greyed, not asked again in this round, asked again after a
//     rest (FlowDriver T15); a write to it is sent at once all the same (decided in #483) and told "Not sent (no answer)"
//     when it gets none;
//   - no unit answered its latest read (one unit: its timeout) -> the line is quiet: it is closed and opened again, as
//     a timeout of the other drivers (#483, #523: FlowDriver T11);
//   - a late answer cannot be told from the answer to the next request (RTU / ASCII have no transaction id): what came
//     before a request is discarded; a unit that answers later than timeout_ms needs a longer timeout_ms;
//   - exceptions as for TCP; the stream failed (the port, the gateway's connection) -> Broken.
// Only a READ marks a unit as not answering (and starts its rest), and only an answer to a read (an exception too) clears
// the mark (and ends the rest); a write does neither (a write without an answer is said for itself: Driver::write_done).
#include "driver_flow.hpp"
#include "modbus_link.hpp"
#include "tag.hpp"
#include "util.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <utility>

namespace hml {
namespace {

enum class Framing { Tcp, Rtu, Ascii };

class ModbusDriver final : public FlowDriver {
public:
    ModbusDriver(const json& cfg, Framing framing);
    ~ModbusDriver() override { stop(); }      // (the thread calls this class's functions: ended while they are still its own)
    bool device_access() const override { return true; }
    std::string device_help() const override { return "holding:100  input:5  coil:3  discrete:0   (another unit: holding:100@2)"; }
    bool ok() const { return ok_; }
    bool writes_tag(const Tag& t) const override { for(const auto& it : items_) if(it.tag == &t && it.writable) return true; return false; }
    // (write_tag, step 4: driver.hpp) - the fit is encode's, as the send's. A unit that does not answer is written all
    // the same (decided in #483): the write goes out, and is told "Not sent (no answer)" when it gets none.
    std::optional<WriteProblem> write_route(const Tag& t, const Value& v, std::string* why) const override
    {
        bool blocked = false, written = false;
        for(const auto& it : items_) {
            if(it.tag != &t) continue;
            blocked = blocked || it.blocked;
            if(!it.writable) continue;
            written = true;
            if(std::string misfit = encode(it, v.as_number(), nullptr); !misfit.empty()) {
                if(why) *why = std::move(misfit);
                return WriteProblem::DoesNotFit;
            }
        }
        if(written) return std::nullopt;
        return blocked ? WriteProblem::NotAllowed : WriteProblem::NotWritable;
    }
    bool unit_reads_tag(int unit, const Tag& t) const override { for(const auto& it : items_) if(it.tag == &t && it.readable && it.unit == unit) return true; return false; }
    bool writes_tag_as_bit(const Tag& t) const override { for(const auto& it : items_) if(it.tag == &t && it.writable && (it.area == Area::Coil || it.dtype == DType::Bool)) return true; return false; }
    const char* type() const override { return framing_ == Framing::Tcp ? "modbus_tcp" : framing_ == Framing::Rtu ? "modbus_rtu" : "modbus_ascii"; }

private:
    enum class Area { Coil, Discrete, Holding, Input };
    enum class DType { Bool, U16, S16, U32, S32, Float };

    struct Item {
        Tag*     tag = nullptr;
        Area     area = Area::Holding;
        DType    dtype = DType::U16;
        uint8_t  unit = 1;
        uint16_t addr = 0;
        double   scale = 1, offset = 0;
        bool     readable = true, writable = false, swap_words = false;
        bool     blocked = false;      // it would be written, but "write_ranges" does not let it (said on the screen when tried)
        int      read_refused = -1;    // the exception the unit answers a read with, -1: it is read (said once: refused())
        int      write_refused = -1;   // the same for a write
        int      regs() const { return (dtype == DType::U32 || dtype == DType::S32 || dtype == DType::Float) ? 2 : 1; }
        bool     alone = false;        // read_max: this item is not merged (a request of several with it was refused)
    };
    // A request of a round: one item, or (read_max) several of one unit and area whose addresses touch
    struct Block {
        uint8_t  unit = 1;
        Area     area = Area::Holding;
        uint16_t first = 0;            // the first register / bit
        int      count = 1;            // registers / bits
        std::vector<size_t> items;     // indexes into items_
    };

    // ---- FlowDriver
    std::string describe() const override { return stream_->describe(); }
    Answer open() override { late_tids_.clear(); return stream_->open() ? Answer::ok() : failed(); }
    void   close() override { stream_->close(); late_tids_.clear(); }
    void   begin_round() override { incomplete_ = false; if(plan_dirty_) plan(); }
    bool   round_complete() const override { return !incomplete_; }
    size_t read_requests() const override { return blocks_.size(); }
    int    read_unit(size_t q) const override { return blocks_[q].unit; }
    int    write_unit(size_t row) const override { return items_[written_[row]].unit; }
    Answer read(size_t q) override
    {
        Block& b = blocks_[q];
        const Answer a = b.items.size() == 1 ? read_item(items_[b.items[0]]) : read_block(b);
        // a unit that was away when its merged request went answers again: merged again (block_unanswered)
        if((a.kind == Outcome::Ok || (a.kind == Outcome::Refused && a.unit < 0)) && b.items.size() == 1)
            if(auto m = merge_off_.find(b.unit); m != merge_off_.end() && m->second == 1) { merge_off_.erase(m); retried_.insert(b.unit); plan_dirty_ = true; }
        return a;
    }
    void   unit_answering(int unit, bool answering) override
    {
        // (it answers again: the next read of each row gives it its value - Tag::set_number_from_device)
        if(!answering) for(const Item& it : items_) if(it.unit == unit && it.readable) it.tag->set_device_refused(true);
    }
    size_t write_rows() const override { return written_.size(); }
    Tag&   write_row_tag(size_t row) const override { return *items_[written_[row]].tag; }
    std::string misfit(size_t row, const Value& v) const override { return encode(items_[written_[row]], v.as_number(), nullptr); }
    Answer write(size_t row, const Value& v) override { return write_item(items_[written_[row]], v.as_number()); }
    Answer read_row(size_t row, double& value) override { return read_item(items_[written_[row]], &value); }
    Answer device(const DeviceRequest& rq, DeviceResult& rs) override;

    bool   shared_line() const { return framing_ != Framing::Tcp; }
    Answer failed() const { return Answer::broken(stream_->last_error().empty() ? "connection closed" : stream_->last_error()); }
    // One request and its answer: Ok with the answer's PDU in resp (n bytes, the function or the exception of the
    // request), or NoAnswer / Broken as the head of this file says.
    Answer transact(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max, int& n);
    Answer transact_tcp(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max, int& n);
    Answer transact_rtu(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max, int& n);
    Answer transact_ascii(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max, int& n);
    // 1 ok, 0 timeout, -1 error (got: the bytes that came before the timeout)
    int    read_exact(uint8_t* buf, int n, std::chrono::steady_clock::time_point deadline, int* got = nullptr);
    // Modbus TCP: a request that got no answer in time - its transaction id is remembered (its answer may still come)
    Answer timed_out(uint8_t unit, uint16_t tid);
    // An answer that is not what a request of this kind gets (a read answered short): Broken on a connection of its own,
    // NoAnswer for the unit on a shared line (a damaged frame).
    Answer misshapen(uint8_t unit, const char* what) const
    {
        return shared_line() ? Answer::no_answer(vformat("unit %d: %s", unit, what), unit) : Answer::broken(what);
    }
    // An exception answer (resp[1] its code): a gateway's 0x0A / 0x0B is the unit behind it that does not answer.
    static bool gateway_silent(uint8_t code) { return code == 0x0A || code == 0x0B; }
    static const char* exception_text(uint8_t code)
    {
        return code == 1 ? "illegal function" : code == 2 ? "illegal data address" : code == 3 ? "illegal data value" : code == 4 ? "device failure"
             : code == 0x0A ? "gateway path unavailable" : code == 0x0B ? "target device failed to respond" : "exception";
    }
    // What a read or a write of an item came to: an exception is said once per item, until its code changes or the item
    // is read (written) again - which is said once too, as the other drivers do. code -1: answered.
    void refused(Item& it, bool write, int code)
    {
        int& was = write ? it.write_refused : it.read_refused;
        const char* area = it.area == Area::Coil ? "coil" : it.area == Area::Discrete ? "discrete" : it.area == Area::Holding ? "holding" : "input";
        if(code >= 0) {
            if(was == code) return;
            was = code;
            HML_WARN("%s: %s '%s' (unit %d, %s:%d): the unit refuses: %s (%d)", type(), write ? "writing" : "reading", it.tag->name().c_str(), it.unit, area,
                     static_cast<int>(it.addr), exception_text(static_cast<uint8_t>(code)), code);
        }
        else if(was >= 0) {
            was = -1;
            HML_INFO("%s: '%s' (unit %d, %s:%d) can be %s again", type(), it.tag->name().c_str(), it.unit, area, static_cast<int>(it.addr), write ? "written" : "read");
        }
    }
    // out: the value read is given back, not to the tag (FlowDriver::read_modify: an inc / dec / toggle)
    Answer read_item(Item& it, double* out = nullptr);
    Answer read_block(Block& b);
    Answer block_unanswered(Block& b, const Answer& a);
    void   plan();                    // blocks_ from reads_, read_max_, Item::alone and merge_off_
    void   replan(const char* why, const Block& b);
    Answer write_item(Item& it, double value);
    static double decode(const Item& it, const uint8_t* b);
    // The bytes of the tag's value `value` for the row (scale / offset applied here), or why the address does not
    // hold it ("70000 does not fit u16 (0 .. 65535)": it wrapped around - went out as 4464). ONE function for the
    // question before the tag changes (write_route), the queue (misfit) and the send (write_item): they cannot
    // disagree. b: nullptr - only the question.
    static std::string encode(const Item& it, double value, uint8_t* b);
    bool write_allowed(Area area, uint32_t addr, int count, std::string& why) const;

    Framing     framing_;
    bool        serial_ = false;      // a serial port (not RTU / ASCII through TCP)
    SerialSettings serial_cfg_;
    std::unique_ptr<ModbusStream> stream_;
    uint8_t     unit_ = 1;
    uint32_t    timeout_ms_ = 1000;
    std::vector<Item> items_;
    std::vector<size_t> reads_;       // the items that are read, in the order of the map
    std::vector<Block> blocks_;       // the requests of a round (read_max 1: one per item of reads_, in that order)
    int         read_max_ = 1;        // "read_max": registers a request may ask for (1: one item a request)
    bool        plan_dirty_ = false, incomplete_ = false;
    std::map<int, int> merge_off_;    // unit -> its requests are one item each: 1 until it answers (it was away), 2 for good
    std::set<int> retried_;           // units merged again after being away, whose merged request was not answered since
    std::vector<size_t> written_;     // the rows of FlowDriver's write queue: the items that are written
    struct Range { Area area; uint32_t from, to; };
    std::vector<Range> write_ranges_;
    bool        write_limited_ = false;   // "write_ranges" is there: only what it lists is written (nothing, if it lists nothing valid)
    uint16_t    tid_ = 0;
    // Modbus TCP (#523): the transaction ids of the last kLateTids requests that timed out on this connection - an
    // answer that comes later with one of them is dropped and the answer to the request on the wire waited for. Each is
    // forgotten when its answer came, when the counter comes round to it, and on a new connection.
    static constexpr size_t kLateTids = 16;
    std::deque<uint16_t> late_tids_;
    bool        tcp_units_ = false;   // Modbus TCP with more than one unit (a gateway): a timeout names the unit (T10)
    bool        ok_ = false;
};

// One entry of "write_ranges": <area>:<first>[-<last>], the area as in an address of the System > Addresses page.
struct ModbusWriteRange { bool coil = false; uint32_t from = 0, to = 0; };
static bool modbus_write_range(const std::string& text, ModbusWriteRange& out)
{
    std::string t = text;
    for(char& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    t.erase(std::remove(t.begin(), t.end(), ' '), t.end());
    const size_t colon = t.find(':'), dash = t.find('-', colon == std::string::npos ? 0 : colon);
    const std::string area = t.substr(0, colon);
    auto number = [](const std::string& s, long& n) {
        n = -1;
        if(s.empty() || s.size() > 5 || s.find_first_not_of("0123456789") != std::string::npos) return false;
        n = std::strtol(s.c_str(), nullptr, 10);
        return n >= 0 && n <= 65535;
    };
    long from = -1, to = -1;
    const bool holding = area == "holding" || area == "hr", coil = area == "coil";
    const bool ok = colon != std::string::npos && (holding || coil)
                    && number(t.substr(colon + 1, dash == std::string::npos ? dash : dash - colon - 1), from)
                    && (dash == std::string::npos ? (to = from, true) : number(t.substr(dash + 1), to)) && to >= from;
    if(!ok) return false;
    out = { coil, static_cast<uint32_t>(from), static_cast<uint32_t>(to) };
    return true;
}
// ---------------------------------------------------------------- construction

ModbusDriver::ModbusDriver(const json& cfg, Framing framing) : framing_(framing)
{
    const json* map = jget(cfg, "map");
    if(!map || !map->is_array()) { HML_WARN("%s: \"map\" array missing", type()); return; }

    // (the numbers: what the table of all drivers allows - driver.hpp. 0 flooded the device; -5 froze the driver)
    unit_ = static_cast<uint8_t>(driver_number(cfg, type(), "unit_id", 1));
    FlowConfig fc;
    fc.poll_ms = static_cast<uint32_t>(driver_number(cfg, type(), "poll_ms", 200));
    fc.timeout_ms = timeout_ms_ = static_cast<uint32_t>(driver_number(cfg, type(), "timeout_ms", framing == Framing::Tcp ? 1000 : 500));
    fc.reconnect_ms = static_cast<uint32_t>(driver_number(cfg, type(), "reconnect_ms", 500));       // (doubled up to 5 s)
    fc.send_wait_ms = static_cast<uint32_t>(driver_number(cfg, type(), "send_wait_ms", 0));         // (#579: 0 = none)
    read_max_ = static_cast<int>(driver_number(cfg, type(), "read_max", 1));
    fc.reconnect_max_ms = 5000;
    fc.shared_line = framing != Framing::Tcp;         // (units on one line: a serial port, or its frames through a gateway)
    flow_config(fc);
    if(auto st = jstr_opt(cfg, "status_tag"); st && !st->empty()) {
        // (as the other drivers: a name that is no tag is said - " gv" from the System > Driver page left the PLC lamp dark silently)
        Tag* status = tags().find(*st);
        if(!status) HML_WARN("%s: unknown status_tag '%s'", type(), st->c_str());
        flow_status_tag(status);
    }

    // "write_ranges" limits what may be written, as for the other PLC drivers (it was taken without a word and
    // limited nothing: review 4 SEC18). A list that is there but names no valid range allows NOTHING - read by the one
    // function of all drivers (driver.hpp).
    write_limited_ = read_write_ranges(cfg, kModbusWriteRange, [this](const std::string& s, std::string&) {
        ModbusWriteRange r;
        if(!modbus_write_range(s, r)) return false;
        write_ranges_.push_back({ r.coil ? Area::Coil : Area::Holding, r.from, r.to });
        return true;
    }, type()).limited;

    const std::string device = jstr(cfg, "device", "");
    if(framing == Framing::Tcp || device.empty()) {
        // Modbus TCP, or RTU / ASCII frames through a TCP connection (a serial gateway)
        if(framing != Framing::Tcp && !jhas(cfg, "host")) { HML_ERROR("%s: \"device\" (serial port) or \"host\" is needed", type()); return; }
        stream_ = make_tcp_stream(jstr(cfg, "host", "127.0.0.1"), static_cast<uint16_t>(driver_number(cfg, type(), "port", 502)), timeout_ms_);
    }
    else {
        serial_ = true;
        serial_cfg_.device = device;
        serial_cfg_.baud = static_cast<int>(jnum(cfg, "baud", 9600));
        serial_cfg_.data_bits = static_cast<int>(jnum(cfg, "data_bits", framing == Framing::Ascii ? 7 : 8));
        std::string parity = jstr(cfg, "parity", framing == Framing::Ascii ? "even" : "none");
        serial_cfg_.parity = iequals(parity, "even") || iequals(parity, "e") ? 'E' : iequals(parity, "odd") || iequals(parity, "o") ? 'O' : 'N';
        if(serial_cfg_.parity == 'N' && !iequals(parity, "none") && !iequals(parity, "n")) HML_WARN("%s: unknown parity '%s' (none | even | odd), using none", type(), parity.c_str());
        serial_cfg_.stop_bits = static_cast<int>(jnum(cfg, "stop_bits", 1)) == 2 ? 2 : 1;
        if(serial_cfg_.data_bits != 7 && serial_cfg_.data_bits != 8) { HML_WARN("%s: data_bits must be 7 or 8, using 8", type()); serial_cfg_.data_bits = 8; }
        if(framing == Framing::Rtu && serial_cfg_.data_bits != 8) { HML_WARN("modbus_rtu needs 8 data bits, using 8"); serial_cfg_.data_bits = 8; }
        stream_ = make_serial_stream(serial_cfg_);
    }

    // "default_swap_words" of the driver: the word order of every 32-bit value of this device; a row may say its own
    // ("swap_words"). The driver's own "swap_words" is not read, as it never was - and said (driver.hpp; review 5, Q2)
    const bool swap_words = driver_default_swap_words(cfg, type());
    for(const json& m : *map) {
        std::string tagname = jstr(m, "tag", "");
        Tag* tag = tags().find(tagname);
        if(!tag) { HML_WARN("%s: unknown tag '%s'", type(), tagname.c_str()); continue; }
        Item it;
        it.tag = tag;
        it.unit = static_cast<uint8_t>(jnum(m, "unit_id", unit_));
        std::string area = jstr(m, "area", "holding");
        if(iequals(area, "coil")) it.area = Area::Coil;
        else if(iequals(area, "discrete") || iequals(area, "di")) it.area = Area::Discrete;
        else if(iequals(area, "input") || iequals(area, "ir")) it.area = Area::Input;
        else it.area = Area::Holding;

        auto dt = jstr_opt(m, "dtype");
        if(it.area == Area::Coil || it.area == Area::Discrete) it.dtype = DType::Bool;
        else if(!dt || iequals(*dt, "u16") || iequals(*dt, "uint16")) it.dtype = DType::U16;
        else if(iequals(*dt, "s16") || iequals(*dt, "int16")) it.dtype = DType::S16;
        else if(iequals(*dt, "u32") || iequals(*dt, "uint32")) it.dtype = DType::U32;
        else if(iequals(*dt, "s32") || iequals(*dt, "int32")) it.dtype = DType::S32;
        else if(iequals(*dt, "float") || iequals(*dt, "f32") || iequals(*dt, "real")) it.dtype = DType::Float;
        else { HML_WARN("%s: unknown dtype '%s'", type(), dt->c_str()); it.dtype = DType::U16; }

        it.addr = static_cast<uint16_t>(jnum(m, "addr", 0));
        it.scale = jnum(m, "scale", 1);
        it.offset = jnum(m, "offset", 0);
        // (the driver's "default_swap_words" unless the row says its own; a 16-bit row has no word order - swapped, it read 0)
        it.swap_words = it.regs() == 2 && jbool(m, "swap_words", swap_words);
        bool can_write = (it.area == Area::Coil || it.area == Area::Holding);
        const std::string access = map_access(m, can_write ? "rw" : "ro", type(), tagname);     // (one it does not know: read only)
        it.readable = access != "wo";
        it.writable = can_write && access != "ro";
        std::string why;
        if(it.writable && !write_allowed(it.area, it.addr, it.regs(), why)) {
            HML_WARN("%s: tag '%s': %s:%d is not written (%s)", type(), tagname.c_str(), it.area == Area::Coil ? "coil" : "holding", static_cast<int>(it.addr), why.c_str());
            it.writable = false;
            it.blocked = true;
        }
        if(!it.readable && !it.writable && !it.blocked) continue;
        if(it.readable) reads_.push_back(items_.size());
        if(it.writable) written_.push_back(items_.size());
        items_.push_back(it);
    }
    std::set<int> units;
    for(const Item& it : items_) units.insert(it.unit);
    tcp_units_ = framing == Framing::Tcp && units.size() > 1;
    plan();
    ok_ = true;
}

void ModbusDriver::plan()
{
    plan_dirty_ = false;
    blocks_.clear();
    const auto bits_of = [](Area a) { return a == Area::Coil || a == Area::Discrete; };
    const auto single = [&](size_t i) {
        const Item& it = items_[i];
        Block b;
        b.unit = it.unit; b.area = it.area; b.first = it.addr; b.count = bits_of(it.area) ? 1 : it.regs(); b.items = { i };
        return b;
    };
    if(read_max_ <= 1) { for(size_t i : reads_) blocks_.push_back(single(i)); return; }
    // the items that may share a request, by unit and area, in the order of their addresses
    std::map<std::pair<int, int>, std::vector<size_t>> groups;
    std::vector<size_t> place(items_.size(), 0);                 // (an item's place in the map: the blocks keep that order)
    for(size_t k = 0; k < reads_.size(); k++) place[reads_[k]] = k;
    std::vector<std::pair<size_t, Block>> out;                   // (the first place of its items, the block)
    for(size_t i : reads_) {
        const Item& it = items_[i];
        if(it.alone || merge_off_.count(it.unit)) out.push_back({ place[i], single(i) });
        else groups[{ it.unit, static_cast<int>(it.area) }].push_back(i);
    }
    for(auto& g : groups) {
        auto& v = g.second;
        std::stable_sort(v.begin(), v.end(), [&](size_t a, size_t b) { return items_[a].addr < items_[b].addr; });
        const bool bits = bits_of(items_[v[0]].area);
        const int most = bits ? std::min(2000, read_max_ * 16) : std::min(125, read_max_);
        Block cur;
        size_t first_place = 0;
        int end = -1;                                            // (the last register / bit of cur)
        for(size_t i : v) {
            const Item& it = items_[i];
            const int a = it.addr, e = a + (bits ? 1 : it.regs()) - 1;
            if(!cur.items.empty() && a <= end + 1 && std::max(end, e) - cur.first + 1 <= most) {
                end = std::max(end, e);
                cur.count = end - cur.first + 1;
                cur.items.push_back(i);
                first_place = std::min(first_place, place[i]);
                continue;
            }
            if(!cur.items.empty()) out.push_back({ first_place, cur });
            cur = single(i);
            end = e;
            first_place = place[i];
        }
        if(!cur.items.empty()) out.push_back({ first_place, cur });
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for(auto& o : out) blocks_.push_back(std::move(o.second));
}

void ModbusDriver::replan(const char* why, const Block& b)
{
    const char* area = b.area == Area::Coil ? "coil" : b.area == Area::Discrete ? "discrete" : b.area == Area::Holding ? "holding" : "input";
    HML_INFO("%s: unit %d: a read of %d %s from %s:%d %s", type(), b.unit, b.count, b.area == Area::Coil || b.area == Area::Discrete ? "bits" : "registers",
             area, static_cast<int>(b.first), why);
    plan_dirty_ = true;
    incomplete_ = true;                  // (not an error: the round is done again with the new plan - round_complete)
}

// ---------------------------------------------------------------- frames

int ModbusDriver::read_exact(uint8_t* buf, int n, std::chrono::steady_clock::time_point deadline, int* got)
{
    int have = 0;
    if(got) *got = 0;
    while(have < n) {
        auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if(left <= 0 || !running()) { if(got) *got = have; return 0; }
        int r = stream_->read(buf + have, n - have, static_cast<uint32_t>(left > 50 ? 50 : left));   // short waits: stop() stays quick
        if(r < 0) return -1;
        have += r;
    }
    return 1;
}

Answer ModbusDriver::transact(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max, int& n)
{
    n = 0;
    const Answer a = framing_ == Framing::Tcp ? transact_tcp(unit, pdu, pdu_len, resp, resp_max, n)
                   : framing_ == Framing::Rtu ? transact_rtu(unit, pdu, pdu_len, resp, resp_max, n)
                                              : transact_ascii(unit, pdu, pdu_len, resp, resp_max, n);
    // a serial line is shared: leave the silent time between frames before the next request
    if(serial_ && framing_ == Framing::Rtu) {
        uint32_t us = serial_cfg_.char_time_us(3.5);
        sleep_ms(us < 2000 ? 2 : (us + 999) / 1000);
    }
    // (an exception is not said here: a unit that refuses an address does so at every poll - 145 MB of log a day, and
    // the system log pushed out in 83 minutes: review 5 FR7. The reads and the writes say it once per item: refused())
    return a;
}

Answer ModbusDriver::transact_tcp(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max, int& n)
{
    uint8_t frame[7 + 260];
    const uint16_t tid = ++tid_;
    late_tids_.erase(std::remove(late_tids_.begin(), late_tids_.end(), tid), late_tids_.end());    // (the counter came round)
    frame[0] = static_cast<uint8_t>(tid >> 8); frame[1] = static_cast<uint8_t>(tid & 0xFF);
    frame[2] = 0; frame[3] = 0;
    frame[4] = static_cast<uint8_t>((pdu_len + 1) >> 8); frame[5] = static_cast<uint8_t>((pdu_len + 1) & 0xFF);
    frame[6] = unit;
    std::memcpy(frame + 7, pdu, static_cast<size_t>(pdu_len));
    if(!stream_->write(frame, 7 + pdu_len)) return failed();

    // The answer carries the request's transaction id (#523): a late answer to a request that timed out (an id that is
    // remembered) is dropped and this request's answer waited for, within its timeout. A frame that cannot be read - a
    // length that cannot be, a frame cut short by the timeout - or an id nobody asked with: Broken (a new connection).
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    for(;;) {
        uint8_t hdr[7];
        int got = 0;
        if(const int r = read_exact(hdr, 7, deadline, &got); r != 1) return r < 0 ? failed() : got > 0 ? Answer::broken("a frame cut short") : timed_out(unit, tid);
        const int len = ((hdr[4] << 8) | hdr[5]) - 1;
        if(len < 1 || len > resp_max) return Answer::broken(vformat("a frame of length %d", len + 1));
        if(const int r = read_exact(resp, len, deadline); r != 1) return r < 0 ? failed() : Answer::broken("a frame cut short");
        const uint16_t answer_to = static_cast<uint16_t>((hdr[0] << 8) | hdr[1]);
        if(answer_to != tid) {
            auto late = std::find(late_tids_.begin(), late_tids_.end(), answer_to);
            if(late == late_tids_.end()) return Answer::broken("an answer to another request");
            late_tids_.erase(late);                                     // (a late answer: dropped, the wait goes on)
            continue;
        }
        if((resp[0] & 0x7F) != pdu[0]) return Answer::broken(vformat("an answer to function %d, not %d", resp[0] & 0x7F, pdu[0]));
        n = len;
        return Answer::ok();
    }
}

Answer ModbusDriver::timed_out(uint8_t unit, uint16_t tid)
{
    late_tids_.push_back(tid);
    if(late_tids_.size() > kLateTids) late_tids_.pop_front();
    // (a gateway: the unit's - T10, the connection stays unless no unit answers; one unit: the connection's - as ever)
    return tcp_units_ ? Answer::no_answer(vformat("unit %d: timeout", unit), unit) : Answer::no_answer("timeout");
}

Answer ModbusDriver::transact_rtu(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max, int& n)
{
    uint8_t adu[1 + 253];
    adu[0] = unit;
    std::memcpy(adu + 1, pdu, static_cast<size_t>(pdu_len));
    std::vector<uint8_t> frame = modbus_rtu_frame(adu, static_cast<size_t>(pdu_len) + 1);
    stream_->discard_input();                                   // a late answer to an earlier request
    if(!stream_->write(frame.data(), static_cast<int>(frame.size()))) return failed();

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    uint8_t buf[260];
    int have = 0, total = 0, adu_len = 0;
    for(;;) {
        while(total == 0 || have < total) {
            int want = total ? total - have : (have < 2 ? 2 - have : 1);
            int r = read_exact(buf + have, want, deadline);
            if(r < 0) return failed();
            if(r == 0) return Answer::no_answer(vformat("unit %d: timeout", unit), unit);
            have += want;
            if(total == 0) {
                total = modbus_rtu_response_len(buf, have);
                // not a frame we know: resynchronise next time (discard_input)
                if(total < 0 || total > static_cast<int>(sizeof(buf))) return Answer::no_answer(vformat("unit %d: a damaged frame", unit), unit);
            }
        }
        adu_len = modbus_rtu_check(buf, total);
        if(adu_len < 2) return Answer::no_answer(vformat("unit %d: a damaged frame (CRC)", unit), unit);
        if(buf[0] == unit) break;
        // an answer from another unit (a late answer to an earlier request): not this one's - thrown away, this unit's
        // answer is waited for until the timeout (#523)
        have = total = 0;
    }
    if((buf[1] & 0x7F) != pdu[0]) return Answer::no_answer(vformat("unit %d: an answer to function %d", unit, buf[1] & 0x7F), unit);
    if(adu_len - 1 > resp_max) return Answer::no_answer(vformat("unit %d: a damaged frame", unit), unit);
    std::memcpy(resp, buf + 1, static_cast<size_t>(adu_len - 1));
    n = adu_len - 1;
    return Answer::ok();
}

Answer ModbusDriver::transact_ascii(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max, int& n)
{
    uint8_t adu[1 + 253];
    adu[0] = unit;
    std::memcpy(adu + 1, pdu, static_cast<size_t>(pdu_len));
    std::string frame = modbus_ascii_frame(adu, static_cast<size_t>(pdu_len) + 1);
    stream_->discard_input();
    if(!stream_->write(reinterpret_cast<const uint8_t*>(frame.data()), static_cast<int>(frame.size()))) return failed();

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    std::vector<uint8_t> in;
    for(;;) {
        std::string line;
        for(;;) {
            uint8_t c;
            int r = read_exact(&c, 1, deadline);
            if(r < 0) return failed();
            if(r == 0) return Answer::no_answer(vformat("unit %d: timeout", unit), unit);
            if(c == ':') line.clear();                          // a frame starts (again)
            line += static_cast<char>(c);
            if(c == '\n') break;
            if(line.size() > 600) return Answer::no_answer(vformat("unit %d: a damaged frame", unit), unit);
        }
        in.clear();
        if(!modbus_ascii_decode(line, in) || in.size() < 2) return Answer::no_answer(vformat("unit %d: a damaged frame (LRC)", unit), unit);
        if(in[0] == unit) break;
        // an answer from another unit (a late answer to an earlier request): thrown away, this unit's is waited for (#523)
    }
    if((in[1] & 0x7F) != pdu[0]) return Answer::no_answer(vformat("unit %d: an answer to function %d", unit, in[1] & 0x7F), unit);
    if(static_cast<int>(in.size()) - 1 > resp_max) return Answer::no_answer(vformat("unit %d: a damaged frame", unit), unit);
    std::memcpy(resp, in.data() + 1, in.size() - 1);
    n = static_cast<int>(in.size()) - 1;
    return Answer::ok();
}

// ---------------------------------------------------------------- encode / decode

double ModbusDriver::decode(const Item& it, const uint8_t* b)
{
    uint16_t w0 = static_cast<uint16_t>((b[0] << 8) | b[1]);
    uint16_t w1 = static_cast<uint16_t>((b[2] << 8) | b[3]);
    if(it.swap_words) std::swap(w0, w1);
    uint32_t u32 = (static_cast<uint32_t>(w0) << 16) | w1;
    switch(it.dtype) {
        case DType::U16: return w0;
        case DType::S16: return static_cast<int16_t>(w0);
        case DType::U32: return u32;
        case DType::S32: return static_cast<int32_t>(u32);
        case DType::Float: { float f; std::memcpy(&f, &u32, 4); return float32_number(f); }
        default: return w0 != 0;
    }
}

std::string ModbusDriver::encode(const Item& it, double value, uint8_t* b)
{
    const double raw = it.scale != 0 ? (value - it.offset) / it.scale : value;
    const char* t = "";
    switch(it.dtype) {
        case DType::U16: t = "u16"; break;
        case DType::S16: t = "s16"; break;
        case DType::U32: t = "u32"; break;
        case DType::S32: t = "s32"; break;
        case DType::Float: t = "float"; break;
        default: break;                                   // (a bit: 0 / not 0)
    }
    if(std::string why = raw_range_problem(t, raw); !why.empty()) return why;
    if(!b) return "";
    uint32_t u32 = 0;
    switch(it.dtype) {
        case DType::U16: u32 = static_cast<uint16_t>(static_cast<uint32_t>(std::llround(raw))); break;
        case DType::S16: u32 = static_cast<uint16_t>(static_cast<int16_t>(std::llround(raw))); break;
        case DType::U32: u32 = static_cast<uint32_t>(std::llround(raw)); break;
        case DType::S32: u32 = static_cast<uint32_t>(static_cast<int32_t>(std::llround(raw))); break;
        case DType::Float: { float f = static_cast<float>(raw); std::memcpy(&u32, &f, 4); break; }
        default: u32 = raw != 0; break;
    }
    uint16_t w0, w1;
    if(it.regs() == 2) {
        w0 = static_cast<uint16_t>(u32 >> 16); w1 = static_cast<uint16_t>(u32 & 0xFFFF);
        if(it.swap_words) std::swap(w0, w1);
    }
    else { w0 = static_cast<uint16_t>(u32 & 0xFFFF); w1 = 0; }
    b[0] = static_cast<uint8_t>(w0 >> 8); b[1] = static_cast<uint8_t>(w0 & 0xFF);
    b[2] = static_cast<uint8_t>(w1 >> 8); b[3] = static_cast<uint8_t>(w1 & 0xFF);
    return "";
}

// ---------------------------------------------------------------- read / write

Answer ModbusDriver::read_item(Item& it, double* out)
{
    uint8_t pdu[5], resp[260];
    const bool bits = it.area == Area::Coil || it.area == Area::Discrete;
    const int nregs = it.regs();
    pdu[0] = it.area == Area::Coil ? 0x01 : it.area == Area::Discrete ? 0x02 : it.area == Area::Holding ? 0x03 : 0x04;
    pdu[1] = static_cast<uint8_t>(it.addr >> 8); pdu[2] = static_cast<uint8_t>(it.addr & 0xFF);
    pdu[3] = 0;
    pdu[4] = static_cast<uint8_t>(bits ? 1 : nregs);
    int n = 0;
    if(Answer a = transact(it.unit, pdu, 5, resp, sizeof(resp), n); a.kind != Outcome::Ok) return a;
    if(resp[0] & 0x80) {
        const uint8_t code = n > 1 ? resp[1] : 0;
        // a gateway: the unit behind it does not answer - the unit's rows are greyed and it is said for the unit
        // (FlowDriver: unit_answering, not_answering), not for this item
        if(gateway_silent(code)) return { Outcome::Refused, vformat("unit %d: %s", it.unit, exception_text(code)), it.unit };
        refused(it, false, code);
        it.tag->set_device_refused(true);           // the tag does not hold the machine's value (greyed, comm_watch.hpp)
        return Answer::refused(vformat("exception %d", code));
    }
    if(n < (bits ? 3 : 2 + nregs * 2)) return misshapen(it.unit, "a read answered short");
    refused(it, false, -1);
    double v = 0;
    if(bits) v = (resp[2] & 1) ? 1 : 0;
    else {
        uint8_t b[4] = { 0, 0, 0, 0 };
        std::memcpy(b, resp + 2, static_cast<size_t>(nregs) * 2);
        v = decode(it, b) * it.scale + it.offset;
    }
    if(out) { *out = v; return Answer::ok(); }
    // Asked after the answer is in, not before the request goes out: the operator may write the tag while this read
    // is on the wire, and the value read is older than that write.
    if(write_pending(*it.tag)) return Answer::ok();
    it.tag->set_number_from_device(v, this);
    return Answer::ok();
}

Answer ModbusDriver::read_block(Block& b)
{
    // (a request of the old plan, of a unit that asks for one item a request since a moment ago: not sent - the round is
    // done again with the new plan; 30 merged requests to a unit that drops them were 30 timeouts in one round)
    if(merge_off_.count(b.unit)) { incomplete_ = true; return Answer::ok(); }
    uint8_t pdu[5], resp[260];
    const bool bits = b.area == Area::Coil || b.area == Area::Discrete;
    pdu[0] = b.area == Area::Coil ? 0x01 : b.area == Area::Discrete ? 0x02 : b.area == Area::Holding ? 0x03 : 0x04;
    pdu[1] = static_cast<uint8_t>(b.first >> 8); pdu[2] = static_cast<uint8_t>(b.first & 0xFF);
    pdu[3] = static_cast<uint8_t>(b.count >> 8); pdu[4] = static_cast<uint8_t>(b.count & 0xFF);
    int n = 0;
    const Answer a = transact(b.unit, pdu, 5, resp, sizeof(resp), n);
    if(a.kind == Outcome::NoAnswer || a.kind == Outcome::Broken) return block_unanswered(b, a);
    if(a.kind != Outcome::Ok) return a;
    retried_.erase(b.unit);                                    // (it answered the merged request)
    if(resp[0] & 0x80) {
        const uint8_t code = n > 1 ? resp[1] : 0;
        if(gateway_silent(code)) return { Outcome::Refused, vformat("unit %d: %s", b.unit, exception_text(code)), b.unit };
        if(code >= 1 && code <= 3) {                           // (the request: which item - read them one by one)
            for(size_t i : b.items) items_[i].alone = true;
            replan(vformat("was refused (%s): these items are read one by one from now on", exception_text(code)).c_str(), b);
            return Answer::ok();
        }
        for(size_t i : b.items) { refused(items_[i], false, code); items_[i].tag->set_device_refused(true); }
        return Answer::refused(vformat("exception %d", code));
    }
    const int bytes = bits ? (b.count + 7) / 8 : b.count * 2;
    if(n != 2 + bytes || resp[1] != bytes) {
        merge_off_[b.unit] = 2;
        replan("was answered with another length: every read of this unit asks for one item from now on", b);
        return Answer::ok();
    }
    for(size_t i : b.items) {
        Item& it = items_[i];
        const int at = it.addr - b.first;
        double v = 0;
        if(bits) v = (resp[2 + at / 8] >> (at % 8)) & 1 ? 1 : 0;
        else v = decode(it, resp + 2 + at * 2) * it.scale + it.offset;
        refused(it, false, -1);
        if(write_pending(*it.tag)) continue;                   // (as read_item: a write of it is newer than this read)
        it.tag->set_number_from_device(v, this);
    }
    return Answer::ok();
}

// A request of several items got no answer: the unit may not take long requests (a timeout, a gateway that drops
// them) - or be off. Its requests are one item each from now on, and its first item is asked alone at once: what that
// gets is the unit's answer (a late answer to the long request is dropped: TCP by its transaction id; RTU / ASCII: the
// line is cleared before a request, and an answer that still comes begins with the same address).
Answer ModbusDriver::block_unanswered(Block& b, const Answer& got)
{
    const bool again = retried_.count(b.unit) > 0;            // (merged again after being away, and not answered since)
    retried_.erase(b.unit);
    Answer a = got;
    if(got.kind == Outcome::NoAnswer) {
        if(flow().send_wait_ms) sleep_ms(flow().send_wait_ms);
        size_t first = b.items[0];
        for(size_t i : b.items) if(items_[i].addr < items_[first].addr) first = i;
        a = read_item(items_[first]);
    }
    const bool answered = a.kind == Outcome::Ok || (a.kind == Outcome::Refused && a.unit < 0);
    const bool for_good = answered || again;                   // (it answers one item: the long request is what it does not take)
    merge_off_[b.unit] = for_good ? 2 : 1;
    const std::string why = std::string(got.kind == Outcome::NoAnswer ? "got no answer" : "lost the connection") +
        (for_good ? ": every read of this unit asks for one item from now on" : ": every read of this unit asks for one item until it answers");
    replan(why.c_str(), b);
    return a;
}

Answer ModbusDriver::write_item(Item& it, double value)
{
    uint8_t pdu[16], resp[260];
    int len = 5;
    pdu[1] = static_cast<uint8_t>(it.addr >> 8); pdu[2] = static_cast<uint8_t>(it.addr & 0xFF);
    if(it.area == Area::Coil) {
        pdu[0] = 0x05;
        pdu[3] = value != 0 ? 0xFF : 0x00; pdu[4] = 0x00;
    }
    else {
        uint8_t b[4];
        if(std::string why = encode(it, value, b); !why.empty()) return Answer::not_sent(why);
        if(it.regs() == 1) {
            pdu[0] = 0x06;
            pdu[3] = b[0]; pdu[4] = b[1];
        }
        else {
            pdu[0] = 0x10;
            pdu[3] = 0; pdu[4] = 2; pdu[5] = 4;
            std::memcpy(pdu + 6, b, 4);
            len = 10;
        }
    }
    int n = 0;
    Answer a = transact(it.unit, pdu, len, resp, sizeof(resp), n);
    if(a.kind == Outcome::NoAnswer && a.unit >= 0)
        HML_WARN("%s: unit %d did not answer a write to '%s'", type(), it.unit, it.tag->name().c_str());
    if(a.kind != Outcome::Ok) return a;
    if(resp[0] & 0x80) {
        const uint8_t code = n > 1 ? resp[1] : 0;
        // a gateway: the unit behind it did not answer - the write did not arrive ("Not sent (no answer)"); the unit is
        // marked by its reads only, the connection stays
        if(gateway_silent(code)) {
            HML_WARN("%s: unit %d did not answer a write to '%s' (%s)", type(), it.unit, it.tag->name().c_str(), exception_text(code));
            return Answer::no_answer(vformat("unit %d: %s", it.unit, exception_text(code)), it.unit);
        }
        refused(it, true, code);
        return Answer::refused(vformat("exception %d", code));
    }
    refused(it, true, -1);
    return Answer::ok();
}

bool ModbusDriver::write_allowed(Area area, uint32_t addr, int count, std::string& why) const
{
    if(!write_limited_) return true;
    const uint32_t last = addr + static_cast<uint32_t>(count > 0 ? count - 1 : 0);
    for(const Range& r : write_ranges_) if(r.area == area && addr >= r.from && last <= r.to) return true;
    why = "outside \"write_ranges\"";
    return false;
}

// An address no tag is mapped to ("holding:100", "coil:3@2"): one read or one write, answered with text. What the
// request came to for the connection: NoAnswer / Broken as a read's (a unit on a shared line: that unit's).
Answer ModbusDriver::device(const DeviceRequest& rq, DeviceResult& rs)
{
    // <area>:<number>[@<unit>]
    std::string text = rq.address;
    for(char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    text.erase(std::remove(text.begin(), text.end(), ' '), text.end());
    int unit = unit_;
    if(const size_t at = text.find('@'); at != std::string::npos) {
        char* end = nullptr;
        const long u = std::strtol(text.c_str() + at + 1, &end, 10);
        if(at + 1 >= text.size() || *end != '\0' || u < 0 || u > 255) { rs.error = "the unit after @ is 0 .. 255"; return Answer::ok(); }
        unit = static_cast<int>(u);
        text.erase(at);
    }
    size_t digits = text.find_first_of("0123456789");
    std::string area = text.substr(0, digits == std::string::npos ? text.size() : digits);
    if(!area.empty() && area.back() == ':') area.pop_back();
    Area ar;
    if(area == "holding" || area == "hr") ar = Area::Holding;
    else if(area == "input" || area == "ir") ar = Area::Input;
    else if(area == "coil") ar = Area::Coil;
    else if(area == "discrete" || area == "di") ar = Area::Discrete;
    else { rs.error = "an address is holding:100, input:5, coil:3 or discrete:0"; return Answer::ok(); }
    char* end = nullptr;
    const long number = digits == std::string::npos ? -1 : std::strtol(text.c_str() + digits, &end, 10);
    if(number < 0 || number > 65535 || !end || *end != '\0') { rs.error = "the number of a register or coil is 0 .. 65535"; return Answer::ok(); }

    const int count = std::clamp(rq.count, 1, kDeviceMaxCount);
    const bool bits = ar == Area::Coil || ar == Area::Discrete;
    const std::string type = rq.type.empty() ? "uint16" : rq.type;
    const int words = bits ? 1 : device_type_words(type);
    if(words == 0) { rs.error = "unknown type '" + type + "'"; return Answer::ok(); }
    const int total = rq.write ? words : words * count;
    if(number + total - 1 > 65535) { rs.error = "this goes past the last address"; return Answer::ok(); }
    if(rq.write && (ar == Area::Input || ar == Area::Discrete)) { rs.error = "inputs cannot be written"; return Answer::ok(); }
    if(std::string why; rq.write && !write_allowed(ar, static_cast<uint32_t>(number), total, why)) { rs.error = "not written: " + why; return Answer::ok(); }

    uint8_t pdu[16], resp[260];
    pdu[1] = static_cast<uint8_t>(number >> 8); pdu[2] = static_cast<uint8_t>(number & 0xFF);
    int len = 5;
    if(bits && rq.write) {
        bool on = false;
        if(!device_parse_bit(rq.value, on)) { rs.error = "a coil is written with 0 or 1"; return Answer::ok(); }
        pdu[0] = 0x05; pdu[3] = on ? 0xFF : 0x00; pdu[4] = 0x00;
    }
    else if(bits) { pdu[0] = ar == Area::Coil ? 0x01 : 0x02; pdu[3] = 0; pdu[4] = static_cast<uint8_t>(count); }
    else if(rq.write) {
        uint16_t w[2] = {};
        std::string err;
        if(!device_parse(type, rq.value, w, &err)) { rs.error = err; return Answer::ok(); }
        if(words == 1) { pdu[0] = 0x06; pdu[3] = static_cast<uint8_t>(w[0] >> 8); pdu[4] = static_cast<uint8_t>(w[0]); }
        else {                                              // the high word in the first register (as "dtype" without swap_words)
            pdu[0] = 0x10; pdu[3] = 0; pdu[4] = 2; pdu[5] = 4;
            pdu[6] = static_cast<uint8_t>(w[1] >> 8); pdu[7] = static_cast<uint8_t>(w[1]);
            pdu[8] = static_cast<uint8_t>(w[0] >> 8); pdu[9] = static_cast<uint8_t>(w[0]);
            len = 10;
        }
    }
    else { pdu[0] = ar == Area::Holding ? 0x03 : 0x04; pdu[3] = 0; pdu[4] = static_cast<uint8_t>(total); }

    int n = 0;
    const Answer a = transact(static_cast<uint8_t>(unit), pdu, len, resp, sizeof(resp), n);
    if(a.kind != Outcome::Ok) { rs.error = vformat("unit %d does not answer", unit); return a; }
    if(resp[0] & 0x80) {
        const uint8_t code = n > 1 ? resp[1] : 0;
        rs.error = vformat("the unit answers: %s (%d)", exception_text(code), code);
        return Answer::ok();
    }
    if(!rq.write && bits) {
        if(n < 2 + (count + 7) / 8) { rs.error = vformat("unit %d does not answer", unit); return Answer::ok(); }     // (answered short: as 0.11.0)
        for(int i = 0; i < count; i++) rs.values.push_back((resp[2 + i / 8] >> (i % 8)) & 1 ? "1" : "0");
    }
    else if(!rq.write) {
        if(n < 2 + total * 2) { rs.error = vformat("unit %d does not answer", unit); return Answer::ok(); }
        for(int i = 0; i < count; i++) {
            const uint8_t* b = resp + 2 + i * words * 2;
            uint16_t w[2] = { static_cast<uint16_t>((b[0] << 8) | b[1]), 0 };
            if(words == 2) { w[1] = w[0]; w[0] = static_cast<uint16_t>((b[2] << 8) | b[3]); }
            rs.values.push_back(device_format(type, w));
        }
    }
    rs.ok = true;
    if(rq.write) HML_INFO("%s: %s written with %s (System > Addresses)", this->type(), rq.address.c_str(), rq.value.c_str());
    return Answer::ok();
}

std::unique_ptr<Driver> make(const json& cfg, Framing framing)
{
    auto d = std::make_unique<ModbusDriver>(cfg, framing);
    if(!d->ok()) return nullptr;
    return d;
}

} // namespace

// (driver.hpp: what one entry of this driver's "write_ranges" is - for the driver, --check and --capabilities)
const WriteRangeKind kModbusWriteRange{ "ranges", "range", "a range like \"holding:100-199\" or \"coil:0-15\"",
                                        [](const std::string& s, std::string&) { ModbusWriteRange r; return modbus_write_range(s, r); } };

std::unique_ptr<Driver> make_modbus_tcp_driver(const json& cfg) { return make(cfg, Framing::Tcp); }
std::unique_ptr<Driver> make_modbus_rtu_driver(const json& cfg) { return make(cfg, Framing::Rtu); }
std::unique_ptr<Driver> make_modbus_ascii_driver(const json& cfg) { return make(cfg, Framing::Ascii); }

} // namespace hml
