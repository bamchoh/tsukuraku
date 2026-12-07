// Modbus client drivers: Modbus TCP, Modbus RTU and Modbus ASCII.
//
// {
//   "type": "modbus_tcp",
//   "host": "192.168.0.10", "port": 502, "unit_id": 1,
//   "poll_ms": 200, "timeout_ms": 1000,
//   "status_tag": "plc_online",            // optional bool tag: connection state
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
//   "unit_id": 1, "poll_ms": 200, "timeout_ms": 500, "status_tag": "plc_online",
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
// Reads run on a worker thread; UI writes to a mapped tag are queued and sent by the same thread.
//
// Online state: Modbus TCP is online while the connection is up (an I/O error or a timeout
// closes it and it is opened again). A serial line has no connection: it is online while at
// least one unit answers. A unit that does not answer costs one timeout per poll cycle, the
// other units on the line keep being polled.
//
// A unit that does not answer while others do (a serial line; Modbus TCP: a gateway that says so with exception 0x0A
// "gateway path unavailable" / 0x0B "target device failed to respond") - review of #473, Q2-2: its tags kept their last
// values as good ones, alarms on them counted as checked, and a write to it changed the tag although it never arrived.
// Until it answers a read again:
//   - its tags have NO VALUE (Tag::set_device_refused, as a refused address: greyed, "No value", alarms not checked)
//   - a write to one of its tags is refused before the tag changes (write_route: "unit 2 does not answer")
//   - the badge says which unit: "<driver> unit 2: no answer" (Driver::not_answering, comm_watch.hpp)
// Only a READ marks a unit as not answering, and an answer to a read (an exception too) marks it as answering again.
// A write that gets no answer is said for itself ("Not sent: <tag> (no answer)", Driver::write_done) and does not mark
// the unit: a unit with only "wo" rows is never read, so nothing would have brought it back - every later write to it
// was refused until a restart (the OFF of a held jog among them; review of #475, Q3-1). For such a unit (no row this
// driver reads) an answered write is what ends the mark. A unit with rows to read is marked and cleared by reads only:
// with a heartbeat to a unit that answers writes but not reads, an answered write cleared the mark every cycle and the
// next read set it again - two log lines a cycle, the badge never named the unit, writes passed (review of #478, Q4-1).
#include "driver.hpp"
#include "modbus_link.hpp"
#include "tag.hpp"
#include "util.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>

namespace hml {
namespace {

constexpr size_t kWriteQueueLen = 64;        // more than these waiting: from there on a tag has one place in the queue (its newest value)
constexpr size_t kWriteQueueMax = 2048;      // ... and this is all there is room for (many tags written at once: data_transfer.hpp)
enum class Framing { Tcp, Rtu, Ascii };

// transact() results below zero
constexpr int kFatal = -1;       // the link is broken: close it and open it again
constexpr int kException = -2;   // the unit answered with an exception
constexpr int kNoAnswer = -3;    // timeout or a damaged frame (serial framings)
constexpr int kMisfit = -4;      // not sent: the value does not fit the row (encode)

class ModbusDriver final : public Driver {
public:
    ModbusDriver(const json& cfg, Framing framing);
    bool device_access() const override { return true; }
    std::string device_help() const override { return "holding:100  input:5  coil:3  discrete:0   (another unit: holding:100@2)"; }
    ~ModbusDriver() override { stop(); }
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
            // (a unit that does not answer: the write would not arrive - and the tag would show it as if it had)
            if(unit_state_[it.unit].load() == 0) {
                if(why) *why = vformat("unit %d does not answer", static_cast<int>(it.unit));
                return WriteProblem::NoAnswer;
            }
            if(std::string misfit = encode(it, v.as_number(), nullptr); !misfit.empty()) {
                if(why) *why = std::move(misfit);
                return WriteProblem::DoesNotFit;
            }
        }
        if(written) return std::nullopt;
        return blocked ? WriteProblem::NotAllowed : WriteProblem::NotWritable;
    }
    bool writes_tag_as_bit(const Tag& t) const override { for(const auto& it : items_) if(it.tag == &t && it.writable && (it.area == Area::Coil || it.dtype == DType::Bool)) return true; return false; }

    const char* type() const override { return framing_ == Framing::Tcp ? "modbus_tcp" : framing_ == Framing::Rtu ? "modbus_rtu" : "modbus_ascii"; }
    std::vector<std::string> not_answering() const override
    {
        std::vector<std::string> out;
        for(int u = 0; u < 256; u++) if(unit_state_[u].load() == 0) out.push_back(vformat("unit %d", u));
        return out;
    }
    bool start() override;
    void stop() override;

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
        int      pending_writes = 0;   // guarded by qlock_: reads are ignored while a write is queued
        int      read_refused = -1;    // the exception the unit answers a read with, -1: it is read (said once: refused())
        int      write_refused = -1;   // the same for a write
        int      regs() const { return (dtype == DType::U32 || dtype == DType::S32 || dtype == DType::Float) ? 2 : 1; }
    };
    struct Write { size_t item; double value; };

    // Response PDU length (>= 1), or kFatal / kException / kNoAnswer.
    int  transact(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max);
    // What a read or a write of an item came to (r: what transact() returned). An exception is said once per item,
    // until its code changes or the item is read (written) again - which is said once too, as the other drivers do.
    void refused(Item& it, bool write, int r)
    {
        int& was = write ? it.write_refused : it.read_refused;
        const char* area = it.area == Area::Coil ? "coil" : it.area == Area::Discrete ? "discrete" : it.area == Area::Holding ? "holding" : "input";
        if(r == kException) {
            if(was == last_exception_) return;
            was = last_exception_;
            const char* what = last_exception_ == 1 ? "illegal function" : last_exception_ == 2 ? "illegal data address" : last_exception_ == 3 ? "illegal data value"
                             : last_exception_ == 4 ? "device failure" : "exception";
            HML_WARN("%s: %s '%s' (unit %d, %s:%d): the unit refuses: %s (%d)", type(), write ? "writing" : "reading", it.tag->name().c_str(), it.unit, area,
                     static_cast<int>(it.addr), what, last_exception_);
        }
        else if(r >= 0 && was >= 0) {
            was = -1;
            HML_INFO("%s: '%s' (unit %d, %s:%d) can be %s again", type(), it.tag->name().c_str(), it.unit, area, static_cast<int>(it.addr), write ? "written" : "read");
        }
    }
    int  transact_tcp(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max);
    int  transact_rtu(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max);
    int  transact_ascii(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max);
    int  read_exact(uint8_t* buf, int n, std::chrono::steady_clock::time_point deadline);   // 1 ok, 0 timeout, -1 error
    int  read_item(Item& it);                       // 1 answered, kNoAnswer, kFatal
    int  write_item(const Item& it, double value);
    int  device_do(const DeviceRequest& rq, DeviceResult& rs);
    static double decode(const Item& it, const uint8_t* b);
    // The bytes of the tag's value `value` for the row (scale / offset applied here), or why the address does not
    // hold it ("70000 does not fit u16 (0 .. 65535)": it wrapped around - went out as 4464). ONE function for the
    // question before the tag changes (write_route), the queue (on_tag_changed) and the send (write_item): they
    // cannot disagree. b: nullptr - only the question.
    static std::string encode(const Item& it, double value, uint8_t* b);
    void set_online(bool on);
    bool write_allowed(Area area, uint32_t addr, int count, std::string& why) const;
    bool link_polls_cyclically() const override { return true; }
    bool writes_waiting() override
    {
        std::lock_guard<std::mutex> lock(qlock_);
        for(const Item& it : items_) if(it.pending_writes > 0) return true;
        return false;
    }
    void note_unit(uint8_t unit, bool answers);
    // A gateway's answer for the unit behind it: 0x0A "gateway path unavailable", 0x0B "target device failed to respond"
    // - the unit does not answer (not a refusal of an address)
    bool gateway_silent(int n) const { return n == kException && (last_exception_ == 0x0A || last_exception_ == 0x0B); }
    void thread_main();
    void on_tag_changed(Tag& tag, const Value& v, const void* source);

    Framing     framing_;
    bool        serial_ = false;      // a serial port (not RTU / ASCII through TCP)
    SerialSettings serial_cfg_;
    std::unique_ptr<ModbusStream> stream_;
    uint8_t     unit_ = 1;
    uint32_t    poll_ms_ = 200, timeout_ms_ = 1000;
    Tag*        status_tag_ = nullptr;
    std::vector<Item> items_;
    int         late_rounds_ = 0, timely_rounds_ = 0;
    bool        late_said_ = false;    // "a round takes longer than poll_ms" was said (once, until the rounds are in time again)
    struct Range { Area area; uint32_t from, to; };
    std::vector<Range> write_ranges_;
    bool               write_limited_ = false;   // "write_ranges" is there: only what it lists is written (nothing, if it lists nothing valid)

    std::mutex        qlock_;
    std::deque<Write> queue_;
    bool              queue_full_said_ = false;    // guarded by qlock_: the warning is given once until the queue is empty again
    std::thread       thread_;
    std::atomic<bool> running_{ false };
    uint16_t          tid_ = 0;
    int               online_ = -1;       // -1 unknown, 0 offline, 1 online
    std::atomic<int8_t> unit_state_[256];   // -1 unknown, 0 silent, 1 answers (note_unit; write_route asks it from any thread)
    bool              unit_read_[256] = {}; // the unit has a row this driver reads (set by the map, before the thread starts)
    bool              open_failed_logged_ = false;
    bool              ok_ = false;
    bool              quiet_exception_ = false;    // System > Addresses asks: the exception goes to the page, not to the log
    uint8_t           last_exception_ = 0;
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
    link_set(false);
    for(auto& u : unit_state_) u.store(-1);
    const json* map = jget(cfg, "map");
    if(!map || !map->is_array()) { HML_WARN("%s: \"map\" array missing", type()); return; }

    // (the numbers: what the table of all drivers allows - driver.hpp. 0 flooded the device; -5 froze the driver)
    unit_ = static_cast<uint8_t>(driver_number(cfg, type(), "unit_id", 1));
    poll_ms_ = static_cast<uint32_t>(driver_number(cfg, type(), "poll_ms", 200));
    timeout_ms_ = static_cast<uint32_t>(driver_number(cfg, type(), "timeout_ms", framing == Framing::Tcp ? 1000 : 500));
    if(auto st = jstr_opt(cfg, "status_tag"); st && !st->empty()) {
        // (as the other drivers: a name that is no tag is said - " gv" from the System > Driver page left the PLC lamp dark silently)
        status_tag_ = tags().find(*st);
        if(!status_tag_) HML_WARN("%s: unknown status_tag '%s'", type(), st->c_str());
        link_status_tag(status_tag_);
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
        if(it.readable) unit_read_[it.unit] = true;
        items_.push_back(it);
    }
    ok_ = true;
}

bool ModbusDriver::start()
{
    for(auto& it : items_) {
        if(it.writable || it.blocked) {
            it.tag->subscribe(SubGroup::Driver, [this](Tag& t, const Value& v, const void* src) { on_tag_changed(t, v, src); }, true);
        }
    }
    running_ = true;
    thread_ = std::thread([this] { thread_main(); });
    return true;
}

void ModbusDriver::stop()
{
    if(!running_) return;
    running_ = false;
    if(thread_.joinable()) thread_.join();
}

// ---------------------------------------------------------------- frames

int ModbusDriver::read_exact(uint8_t* buf, int n, std::chrono::steady_clock::time_point deadline)
{
    int have = 0;
    while(have < n) {
        auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
        if(left <= 0 || !running_) return 0;
        int r = stream_->read(buf + have, n - have, static_cast<uint32_t>(left > 50 ? 50 : left));   // short waits: stop() stays quick
        if(r < 0) return -1;
        have += r;
    }
    return 1;
}

int ModbusDriver::transact(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max)
{
    int n = framing_ == Framing::Tcp ? transact_tcp(unit, pdu, pdu_len, resp, resp_max)
          : framing_ == Framing::Rtu ? transact_rtu(unit, pdu, pdu_len, resp, resp_max)
                                     : transact_ascii(unit, pdu, pdu_len, resp, resp_max);
    if(n >= 1 && (resp[0] & 0x80)) {
        last_exception_ = n > 1 ? resp[1] : 0;
        // (not said here: a unit that refuses an address does so at every poll - 145 MB of log a day, and the system
        // log pushed out in 83 minutes: review 5 FR7. The reads and the writes say it once per item: refused())
        return kException;
    }
    // a serial line is shared: leave the silent time between frames before the next request
    if(serial_ && framing_ == Framing::Rtu) {
        uint32_t us = serial_cfg_.char_time_us(3.5);
        sleep_ms(us < 2000 ? 2 : (us + 999) / 1000);
    }
    return n;
}

int ModbusDriver::transact_tcp(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max)
{
    uint8_t frame[7 + 260];
    uint16_t tid = ++tid_;
    frame[0] = static_cast<uint8_t>(tid >> 8); frame[1] = static_cast<uint8_t>(tid & 0xFF);
    frame[2] = 0; frame[3] = 0;
    frame[4] = static_cast<uint8_t>((pdu_len + 1) >> 8); frame[5] = static_cast<uint8_t>((pdu_len + 1) & 0xFF);
    frame[6] = unit;
    std::memcpy(frame + 7, pdu, static_cast<size_t>(pdu_len));
    if(!stream_->write(frame, 7 + pdu_len)) return kFatal;

    // On a connection every failure (also a timeout) means: start over with a new one.
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    uint8_t hdr[7];
    if(read_exact(hdr, 7, deadline) != 1) return kFatal;
    int len = ((hdr[4] << 8) | hdr[5]) - 1;
    if(len < 1 || len > resp_max) return kFatal;
    if(read_exact(resp, len, deadline) != 1) return kFatal;
    if(((hdr[0] << 8) | hdr[1]) != tid) return kFatal;
    return len;
}

int ModbusDriver::transact_rtu(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max)
{
    uint8_t adu[1 + 253];
    adu[0] = unit;
    std::memcpy(adu + 1, pdu, static_cast<size_t>(pdu_len));
    std::vector<uint8_t> frame = modbus_rtu_frame(adu, static_cast<size_t>(pdu_len) + 1);
    stream_->discard_input();                                   // a late answer to an earlier request
    if(!stream_->write(frame.data(), static_cast<int>(frame.size()))) return kFatal;

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    uint8_t buf[260];
    int have = 0, total = 0;
    while(total == 0 || have < total) {
        int want = total ? total - have : (have < 2 ? 2 - have : 1);
        int r = read_exact(buf + have, want, deadline);
        if(r < 0) return kFatal;
        if(r == 0) return kNoAnswer;
        have += want;
        if(total == 0) {
            total = modbus_rtu_response_len(buf, have);
            if(total < 0 || total > static_cast<int>(sizeof(buf))) return kNoAnswer;      // not a frame we know: resynchronise next time
        }
    }
    int adu_len = modbus_rtu_check(buf, total);
    if(adu_len < 2 || buf[0] != unit || (buf[1] & 0x7F) != pdu[0]) return kNoAnswer;      // damaged, or somebody else's frame
    if(adu_len - 1 > resp_max) return kNoAnswer;
    std::memcpy(resp, buf + 1, static_cast<size_t>(adu_len - 1));
    return adu_len - 1;
}

int ModbusDriver::transact_ascii(uint8_t unit, const uint8_t* pdu, int pdu_len, uint8_t* resp, int resp_max)
{
    uint8_t adu[1 + 253];
    adu[0] = unit;
    std::memcpy(adu + 1, pdu, static_cast<size_t>(pdu_len));
    std::string frame = modbus_ascii_frame(adu, static_cast<size_t>(pdu_len) + 1);
    stream_->discard_input();
    if(!stream_->write(reinterpret_cast<const uint8_t*>(frame.data()), static_cast<int>(frame.size()))) return kFatal;

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    std::string line;
    for(;;) {
        uint8_t c;
        int r = read_exact(&c, 1, deadline);
        if(r < 0) return kFatal;
        if(r == 0) return kNoAnswer;
        if(c == ':') line.clear();                              // a frame starts (again)
        line += static_cast<char>(c);
        if(c == '\n') break;
        if(line.size() > 600) return kNoAnswer;
    }
    std::vector<uint8_t> in;
    if(!modbus_ascii_decode(line, in) || in.size() < 2 || in[0] != unit || (in[1] & 0x7F) != pdu[0]) return kNoAnswer;
    if(static_cast<int>(in.size()) - 1 > resp_max) return kNoAnswer;
    std::memcpy(resp, in.data() + 1, in.size() - 1);
    return static_cast<int>(in.size()) - 1;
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

int ModbusDriver::read_item(Item& it)
{
    uint8_t pdu[5], resp[260];
    // Asked after the answer is in, not before the request goes out: the operator may write
    // the tag while this read is on the wire, and the value read is older than that write.
    auto write_pending = [&] { std::lock_guard<std::mutex> lock(qlock_); return it.pending_writes > 0; };
    pdu[1] = static_cast<uint8_t>(it.addr >> 8); pdu[2] = static_cast<uint8_t>(it.addr & 0xFF);
    pdu[3] = 0;
    if(it.area == Area::Coil || it.area == Area::Discrete) {
        pdu[0] = it.area == Area::Coil ? 0x01 : 0x02;
        pdu[4] = 1;
        int n = transact(it.unit, pdu, 5, resp, sizeof(resp));
        if(n == kFatal || n == kNoAnswer) return n;
        if(gateway_silent(n)) return kNoAnswer;
        if(n < 3) it.tag->set_device_refused(true);      // an exception: the tag does not hold the machine's value (greyed, comm_watch.hpp)
        else if(!write_pending()) it.tag->set_number_from_device((resp[2] & 1) ? 1 : 0, this);
        return n == kException ? kException : 1;       // (the unit answered; refused() says an exception once)
    }
    int nregs = it.regs();
    pdu[0] = it.area == Area::Holding ? 0x03 : 0x04;
    pdu[4] = static_cast<uint8_t>(nregs);
    int n = transact(it.unit, pdu, 5, resp, sizeof(resp));
    if(n == kFatal || n == kNoAnswer) return n;
    if(gateway_silent(n)) return kNoAnswer;
    if(n < 2 + nregs * 2) it.tag->set_device_refused(true);      // (as above)
    else if(!write_pending()) {
        uint8_t b[4] = { 0, 0, 0, 0 };
        std::memcpy(b, resp + 2, static_cast<size_t>(nregs) * 2);
        it.tag->set_number_from_device(decode(it, b) * it.scale + it.offset, this);
    }
    return n == kException ? kException : 1;
}

int ModbusDriver::write_item(const Item& it, double value)
{
    uint8_t pdu[16], resp[260];
    int n;
    pdu[1] = static_cast<uint8_t>(it.addr >> 8); pdu[2] = static_cast<uint8_t>(it.addr & 0xFF);
    if(it.area == Area::Coil) {
        pdu[0] = 0x05;
        pdu[3] = value != 0 ? 0xFF : 0x00; pdu[4] = 0x00;
        n = transact(it.unit, pdu, 5, resp, sizeof(resp));
    }
    else if(it.area != Area::Holding) return 1;
    else {
        uint8_t b[4];
        if(!encode(it, value, b).empty()) return kMisfit;
        if(it.regs() == 1) {
            pdu[0] = 0x06;
            pdu[3] = b[0]; pdu[4] = b[1];
            n = transact(it.unit, pdu, 5, resp, sizeof(resp));
        }
        else {
            pdu[0] = 0x10;
            pdu[3] = 0; pdu[4] = 2; pdu[5] = 4;
            std::memcpy(pdu + 6, b, 4);
            n = transact(it.unit, pdu, 10, resp, sizeof(resp));
        }
    }
    if(gateway_silent(n)) return kNoAnswer;
    return (n == kFatal || n == kNoAnswer || n == kException) ? n : 1;
}

bool ModbusDriver::write_allowed(Area area, uint32_t addr, int count, std::string& why) const
{
    if(!write_limited_) return true;
    const uint32_t last = addr + static_cast<uint32_t>(count > 0 ? count - 1 : 0);
    for(const Range& r : write_ranges_) if(r.area == area && addr >= r.from && last <= r.to) return true;
    why = "outside \"write_ranges\"";
    return false;
}

// An address no tag is mapped to ("holding:100", "coil:3@2"): one read or one write, answered
// with text. Returns what transact() does (1 = the unit answered, also with an exception).
int ModbusDriver::device_do(const DeviceRequest& rq, DeviceResult& rs)
{
    // <area>:<number>[@<unit>]
    std::string text = rq.address;
    for(char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    text.erase(std::remove(text.begin(), text.end(), ' '), text.end());
    int unit = unit_;
    if(const size_t at = text.find('@'); at != std::string::npos) {
        char* end = nullptr;
        const long u = std::strtol(text.c_str() + at + 1, &end, 10);
        if(at + 1 >= text.size() || *end != '\0' || u < 0 || u > 255) { rs.error = "the unit after @ is 0 .. 255"; return 1; }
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
    else { rs.error = "an address is holding:100, input:5, coil:3 or discrete:0"; return 1; }
    char* end = nullptr;
    const long number = digits == std::string::npos ? -1 : std::strtol(text.c_str() + digits, &end, 10);
    if(number < 0 || number > 65535 || !end || *end != '\0') { rs.error = "the number of a register or coil is 0 .. 65535"; return 1; }

    const int count = std::clamp(rq.count, 1, kDeviceMaxCount);
    const bool bits = ar == Area::Coil || ar == Area::Discrete;
    const std::string type = rq.type.empty() ? "uint16" : rq.type;
    const int words = bits ? 1 : device_type_words(type);
    if(words == 0) { rs.error = "unknown type '" + type + "'"; return 1; }
    const int total = rq.write ? words : words * count;
    if(number + total - 1 > 65535) { rs.error = "this goes past the last address"; return 1; }
    if(rq.write && (ar == Area::Input || ar == Area::Discrete)) { rs.error = "inputs cannot be written"; return 1; }
    if(std::string why; rq.write && !write_allowed(ar, static_cast<uint32_t>(number), total, why)) { rs.error = "not written: " + why; return 1; }

    uint8_t pdu[16], resp[260];
    pdu[1] = static_cast<uint8_t>(number >> 8); pdu[2] = static_cast<uint8_t>(number & 0xFF);
    int n = 0;
    quiet_exception_ = true;
    if(bits && rq.write) {
        bool on = false;
        if(!device_parse_bit(rq.value, on)) { quiet_exception_ = false; rs.error = "a coil is written with 0 or 1"; return 1; }
        pdu[0] = 0x05; pdu[3] = on ? 0xFF : 0x00; pdu[4] = 0x00;
        n = transact(static_cast<uint8_t>(unit), pdu, 5, resp, sizeof(resp));
    }
    else if(bits) {
        pdu[0] = ar == Area::Coil ? 0x01 : 0x02; pdu[3] = 0; pdu[4] = static_cast<uint8_t>(count);
        n = transact(static_cast<uint8_t>(unit), pdu, 5, resp, sizeof(resp));
        if(n >= 2 + (count + 7) / 8) for(int i = 0; i < count; i++) rs.values.push_back((resp[2 + i / 8] >> (i % 8)) & 1 ? "1" : "0");
        else if(n >= 0) n = kNoAnswer;
    }
    else if(rq.write) {
        uint16_t w[2] = {};
        std::string err;
        if(!device_parse(type, rq.value, w, &err)) { quiet_exception_ = false; rs.error = err; return 1; }
        if(words == 1) {
            pdu[0] = 0x06; pdu[3] = static_cast<uint8_t>(w[0] >> 8); pdu[4] = static_cast<uint8_t>(w[0]);
            n = transact(static_cast<uint8_t>(unit), pdu, 5, resp, sizeof(resp));
        }
        else {                                              // the high word in the first register (as "dtype" without swap_words)
            pdu[0] = 0x10; pdu[3] = 0; pdu[4] = 2; pdu[5] = 4;
            pdu[6] = static_cast<uint8_t>(w[1] >> 8); pdu[7] = static_cast<uint8_t>(w[1]);
            pdu[8] = static_cast<uint8_t>(w[0] >> 8); pdu[9] = static_cast<uint8_t>(w[0]);
            n = transact(static_cast<uint8_t>(unit), pdu, 10, resp, sizeof(resp));
        }
    }
    else {
        pdu[0] = ar == Area::Holding ? 0x03 : 0x04; pdu[3] = 0; pdu[4] = static_cast<uint8_t>(total);
        n = transact(static_cast<uint8_t>(unit), pdu, 5, resp, sizeof(resp));
        if(n >= 2 + total * 2) {
            for(int i = 0; i < count; i++) {
                const uint8_t* b = resp + 2 + i * words * 2;
                uint16_t w[2] = { static_cast<uint16_t>((b[0] << 8) | b[1]), 0 };
                if(words == 2) { w[1] = w[0]; w[0] = static_cast<uint16_t>((b[2] << 8) | b[3]); }
                rs.values.push_back(device_format(type, w));
            }
        }
        else if(n >= 0) n = kNoAnswer;
    }
    quiet_exception_ = false;
    if(n == kException) {
        const char* what = last_exception_ == 1 ? "illegal function" : last_exception_ == 2 ? "illegal data address" : last_exception_ == 3 ? "illegal data value"
                         : last_exception_ == 4 ? "device failure" : "exception";
        rs.error = vformat("the unit answers: %s (%d)", what, last_exception_);
        return 1;
    }
    if(n == kFatal || n == kNoAnswer) { rs.values.clear(); rs.error = vformat("unit %d does not answer", unit); return n; }
    rs.ok = true;
    if(rq.write) HML_INFO("%s: %s written with %s (System > Addresses)", this->type(), rq.address.c_str(), rq.value.c_str());
    return 1;
}

void ModbusDriver::set_online(bool on)
{
    link_set(on);
    if(!on) {
        // what was waiting to be written when the connection went is not sent when it is back - and said (write_dropped)
        std::deque<Write> lost;
        {
            std::lock_guard<std::mutex> lock(qlock_);
            for(const Write& w : queue_) items_[w.item].pending_writes--;
            lost.swap(queue_);
        }
        for(const Write& w : lost) write_dropped(*items_[w.item].tag, Value::number(w.value));
    }
    // online_ starts as "unknown" so that the status tag is written on the first attempt
    // even when the server was never reachable.
    if(online_ == (on ? 1 : 0)) return;
    // never reached since the start (a wrong address, a PLC that is off): why, as a warning - the log said only
    // "disconnected", as information, for a connection that never was
    if(framing_ == Framing::Tcp && !on && online_ < 0) {
        HML_WARN("%s %s: cannot connect (%s)", type(), stream_->describe().c_str(), stream_->last_error().empty() ? "no answer" : stream_->last_error().c_str());
        online_ = 0;
        if(status_tag_) status_tag_->set_number(0, this);
        return;
    }
    online_ = on ? 1 : 0;
    if(framing_ == Framing::Tcp) HML_INFO("modbus %s %s", stream_->describe().c_str(), on ? "connected" : "disconnected");
    else HML_INFO("%s %s: %s", type(), stream_->describe().c_str(), on ? "online" : "offline");
    // (1: Driver::arm, once the map was read on this connection - a "PLC OK" lamp never lights for old values)
    if(status_tag_ && !on) status_tag_->set_number(0, this);
}

// The driver's thread: a unit answered a request (also with an exception), or did not. Said once when it stops or starts
// answering. While it does not, its tags have no value and nothing is written to it (the head of this file); its next
// answer to a read gives each tag its value again (Tag::set_from_device).
void ModbusDriver::note_unit(uint8_t unit, bool answers)
{
    const int8_t s = answers ? 1 : 0;
    const int8_t was = unit_state_[unit].exchange(s);      // (before the tags: a write asked now is refused already)
    if(was == s) return;
    if(answers) {
        if(was == 0) HML_INFO("%s: unit %d answers again", type(), unit);
        return;
    }
    HML_WARN("%s: unit %d does not answer - its tags have no value and are not written until it answers again", type(), unit);
    for(const Item& it : items_) if(it.unit == unit && it.readable) it.tag->set_device_refused(true);
}

void ModbusDriver::thread_main()
{
    uint32_t backoff = 500;
    auto wait = [this](uint32_t ms) { for(uint32_t t = 0; t < ms && running_; t += 50) sleep_ms(50); };   // responsive to stop()
    while(running_) {
        if(!stream_->is_open()) {
            if(!stream_->open()) {
                if(framing_ != Framing::Tcp && !open_failed_logged_) {
                    HML_WARN("%s: %s", type(), stream_->last_error().c_str());
                    open_failed_logged_ = true;
                }
                set_online(false);
                device_fail_all("not connected");
                wait(backoff);
                if(backoff < 5000) backoff *= 2;
                continue;
            }
            open_failed_logged_ = false;
            // (TCP: online once the device answers - a device that takes the connection and says nothing was
            // "connected" twice a second, and the status tag never went false)
        }

        uint32_t cycle_start = millis();
        bool link_ok = true;
        int answered = 0, silent = 0;
        bool unit_silent[256] = {};                              // this cycle: do not wait for a silent unit again

        // pending writes first so operator actions feel immediate - and between the reads too: with many
        // tags and a slow device a write waited for the whole round (6 s for 200 tags at 50 ms an answer)
        auto drain_writes = [&] {
        for(;;) {
            Write w;
            {
                std::lock_guard<std::mutex> lock(qlock_);
                if(queue_.empty()) queue_full_said_ = false;
                if(queue_.empty() || !link_ok) break;
                w = queue_.front();
                queue_.pop_front();
            }
            Item& it = items_[w.item];
            int r = write_item(it, w.value);
            if(r == kMisfit) {                                   // (encode let it into the queue: it does not come)
                write_done(*it.tag, Value::number(w.value), WriteResult::DoesNotFit, encode(it, w.value, nullptr));
                std::lock_guard<std::mutex> lock(qlock_);
                items_[w.item].pending_writes--;
                continue;
            }
            refused(it, true, r);
            write_done(*it.tag, Value::number(w.value), r == kFatal || r == kNoAnswer ? WriteResult::NoAnswer : r == kException ? WriteResult::Refused : WriteResult::Sent);
            if(r == kFatal) link_ok = false;
            else if(r == kNoAnswer) {
                HML_WARN("%s: unit %d did not answer a write to '%s'", type(), it.unit, it.tag->name().c_str());
                unit_silent[it.unit] = true;                     // (this cycle: no read waits for it again)
                silent++;
            }
            else {
                answered++;
                if(!unit_read_[it.unit]) note_unit(it.unit, true);   // (a unit with rows to read: its reads say it - Q4-1)
            }
            std::lock_guard<std::mutex> lock(qlock_);
            items_[w.item].pending_writes--;
        }
        };
        drain_writes();
        for(uint64_t id = 0; link_ok && running_;) {    // addresses without a tag (System > Addresses)
            DeviceRequest rq;
            if(!device_next(id, rq)) break;
            DeviceResult rs;
            if(device_do(rq, rs) == kFatal) link_ok = false;
            device_done(id, std::move(rs));
        }

        int requests = 0;
        for(size_t i = 0; link_ok && i < items_.size() && running_; i++) {
            if(i % 8 == 7) drain_writes();                       // (a write waits for 8 reads at most)
            if(!link_ok) break;
            Item& it = items_[i];
            if(!it.readable || unit_silent[it.unit]) continue;
            requests++;
            int r = read_item(it);
            refused(it, false, r);
            if(r == kFatal) link_ok = false;
            else if(r == kNoAnswer) { unit_silent[it.unit] = true; silent++; note_unit(it.unit, false); }
            else { answered++; note_unit(it.unit, true); }
        }

        if(!link_ok) {
            if(framing_ == Framing::Tcp) HML_WARN("modbus: communication error (%s), reconnecting", stream_->last_error().empty() ? "timeout" : stream_->last_error().c_str());
            else HML_WARN("%s: %s", type(), stream_->last_error().empty() ? "the link was lost" : stream_->last_error().c_str());
            stream_->close();
            set_online(false);
            device_fail_all("not connected");
            if(framing_ != Framing::Tcp) wait(500);
            else { wait(backoff); if(backoff < 5000) backoff *= 2; }      // (reconnect at 0.5 s, 1 s ... 5 s while it does not answer)
            continue;
        }
        if(framing_ == Framing::Tcp && (answered > 0 || silent == 0)) { set_online(true); backoff = 500; }
        if(framing_ != Framing::Tcp) {
            // no connection to tell us: online = somebody answers (or there is nothing to ask)
            if(answered > 0 || silent == 0) { set_online(true); backoff = 500; }
            else {
                set_online(false);
                wait(backoff);                                    // nobody there: ask less often
                if(backoff < 5000) backoff *= 2;
                continue;
            }
        }

        link_polled();
        uint32_t elapsed = millis() - cycle_start;
        // A round that takes longer than "poll_ms": the values on the screen are older than the project asks for, and
        // nothing said so (review 5 PCP3). Said once, with the numbers, when three rounds in a row were late with every
        // unit answering (a unit that is silent has its own line); again only after the rounds were in time for a while.
        if(silent == 0 && elapsed > poll_ms_) {
            timely_rounds_ = 0;
            if(++late_rounds_ >= 3 && !late_said_) {
                late_said_ = true;
                HML_WARN("%s: a round of reading takes %u ms, longer than \"poll_ms\" (%u ms): %d request(s) for %d item(s), about %u ms each. The values are that much "
                         "older than asked for - a longer \"poll_ms\" or fewer items help",
                         type(), static_cast<unsigned>(elapsed), static_cast<unsigned>(poll_ms_), requests, static_cast<int>(items_.size()),
                         static_cast<unsigned>(requests > 0 ? elapsed / static_cast<uint32_t>(requests) : 0));
            }
        }
        else if(silent == 0) {
            late_rounds_ = 0;
            if(late_said_ && ++timely_rounds_ >= 50) { late_said_ = false; HML_INFO("%s: the rounds of reading are within \"poll_ms\" (%u ms) again", type(), static_cast<unsigned>(poll_ms_)); }
        }
        uint32_t rest = elapsed < poll_ms_ ? poll_ms_ - elapsed : 0;
        for(uint32_t t = 0; t < rest && running_; t += 10) sleep_ms(rest - t < 10 ? rest - t : 10);
    }
    stream_->close();
    set_online(false);
}

// UI thread: a mapped tag changed. Queue a write unless we caused it.
void ModbusDriver::on_tag_changed(Tag& tag, const Value& v, const void* source)
{
    if(source == this) return;
    for(size_t i = 0; i < items_.size(); i++) {
        Item& it = items_[i];
        // (a row outside "write_ranges", a value that does not fit: write_tag asked write_route before the tag changed -
        // the fit is asked here again for who writes without it, the heartbeat: the same encode, the same answer)
        if(it.tag != &tag || !it.writable) continue;
        if(refuse_write(tag.name(), encode(it, v.as_number(), nullptr))) continue;      // (the log, and a note on the screen)
        if(!accept_write(tag, v)) continue;                          // (no connection: driver.hpp)
        std::lock_guard<std::mutex> lock(qlock_);
        if(queue_.size() < kWriteQueueLen) {
            queue_.push_back({ i, v.as_number() });
            it.pending_writes++;
            continue;
        }
        // Many are waiting: nothing has been sent for a while (no connection), or many tags were
        // written at once. The newest value of a tag is the one that counts: it replaces the one
        // waiting and goes to the end - the writes still go out in the order they were made. A tag
        // that is not waiting yet gets a place while there is room; with none left the oldest write
        // gives its place.
        if(!queue_full_said_ && link_state() != 1) {
            queue_full_said_ = true;
            HML_WARN("%s: %zu writes are waiting (no connection?): from now on only the newest value of each tag is kept", type(), queue_.size());
        }
        auto old = std::find_if(queue_.rbegin(), queue_.rend(), [i](const Write& w) { return w.item == i; });
        if(old != queue_.rend()) { queue_.erase(std::next(old).base()); queue_.push_back({ i, v.as_number() }); continue; }
        if(queue_.size() < kWriteQueueMax) { queue_.push_back({ i, v.as_number() }); it.pending_writes++; continue; }
        items_[queue_.front().item].pending_writes--;
        write_dropped(*items_[queue_.front().item].tag, Value::number(queue_.front().value), true);
        queue_.pop_front();
        queue_.push_back({ i, v.as_number() });
        it.pending_writes++;
    }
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
