// Data drivers: pluggable sources/sinks that move values between the tag store and
// the outside world (PLC, simulation, ...). Each driver is created from one object of
// the project's "drivers" array, keyed by its "type".
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include "device_access.hpp"
#include "jsonutil.hpp"
#include "lvgl.h"
#include "tag.hpp"
#include "util.hpp"

namespace hml {

// An address among a driver's settings that names no device (driver_address_problem): the setting, its value as
// written, and the range it must be in - "unit_id", "300", "0 .. 255".
// reason (key empty): a driver of the project that does not run for another reason - its settings cannot be used, it
// did not start - in English, for sys_text ("its settings cannot be used"). With value (key empty), reason is a format of
// two %s, value and range its words: "%s - two drivers named '%s': ..." with the type and the name.
struct DriverAddressProblem { std::string key, value, range, reason; };

// What became of a write that did not reach a device (write_watch.cpp, write_tag.hpp)
// (NotAllowed: outside the driver's "write_ranges"; DoesNotFit: the driver did not send it - Driver::refuse_write;
// QueueFull: too many writes were waiting and this one gave its place - Driver::write_dropped; NotWritable: the tag is
// not written - a read only row, a tag the runtime reports (write_tag.hpp); BadValue: the value does not fit the tag)
// (NotReadYet: connected, but the device was not read on this connection yet - its lamp is on: not "no connection")
enum class WriteProblem { NotConnected, Refused, NoAnswer, NotAllowed, DoesNotFit, QueueFull, NotWritable, BadValue, NotReadYet, SourcesOld };
// The words of the "Not sent" sign for it, in English ("no connection", "refused by the device" ...): sys_text translates
const char* write_problem_text(WriteProblem why);

class Driver {
public:
    virtual ~Driver() = default;
    virtual const char* type() const = 0;
    virtual bool start() = 0;    // UI thread, LVGL is initialised
    virtual void stop() = 0;     // UI thread, LVGL still alive

    const std::string& name() const { return name_; }
    void set_name(std::string n) { name_ = std::move(n); }
    // Made, but not started and never to be: its settings name no device (driver_address_problem). It counts as a
    // driver whose connection is lost - the badge, the alarm, the values greyed - and nothing is sent.
    void park(DriverAddressProblem why = {}) { parked_ = true; parked_why_ = std::move(why); link_set(false); }
    bool parked() const { return parked_; }
    const DriverAddressProblem& parked_why() const { return parked_why_; }

    // ---- addresses that no tag is mapped to (System > Addresses, device_access.hpp)
    // A driver that can do it answers true and looks at the requests in its own thread, between
    // its writes and its reads: device_next() ... device_done().
    virtual bool device_access() const { return false; }
    virtual std::string device_help() const { return ""; }      // how an address is written, in a line
    // UI thread. The number to ask for the answer with; 0 = too many requests are waiting.
    uint64_t device_post(const DeviceRequest& r);
    // UI thread. True once the request is done (the answer is handed out once).
    bool     device_take(uint64_t id, DeviceResult& out);

    // ---- the connection, for those who must not act on old values (data_transfer.hpp)
    // -1: this driver has no connection to lose (a simulation, a server); 0: not connected; 1: connected
    int      link_state() const { return link_.load(); }
    // counts the times the connection came (back): what was read before is old then
    uint64_t link_epoch() const { return link_epoch_.load(); }
    // counts the complete rounds of reading all values (drivers that read in cycles)
    uint64_t link_polls() const { return link_polls_.load(); }
    virtual bool link_polls_cyclically() const { return false; }
    // Does the driver say when it has read its whole map on a connection (link_polled)? A driver that reads in rounds
    // does at the end of every complete round; the OPC UA client once the values of all its nodes were read. One that
    // does not (MQTT, the tests' fakes) counts the connection as the read.
    virtual bool link_reports_reads() const { return link_polls_cyclically(); }
    // Connected, and the map was read completely on THIS connection (link_polled since the connection came): what the
    // tags hold is the device's now. Until then - at the start and after every reconnect - the values are greyed and
    // the driver counts as without a connection on the screen (tag_device_offline, comm_watch). Any thread.
    bool     link_read() const;
    // When the connection came last (next_stamp): a read after it is a read of THIS connection (write_notices)
    uint64_t link_stamp() const { return link_stamp_.load(); }
    // A tag written now is sent: connected, the device read completely on this connection, and the main loop has
    // passed since (accept_write). A reconnect is a start (issue #452, rule A): nothing is written before the device
    // was read again - another station may have changed it meanwhile. UI thread.
    bool     takes_writes() const;
    // The device was read once since the start (and the main loop has passed since): before, nothing is written to it
    // - a start script, --set, a schedule that catches up (write_tag.cpp) - and that is said in the log only. Once true
    // it stays: a reconnect keeps writes back as well (takes_writes), with the "Not sent" sign. UI thread.
    bool     read_since_start() const;
    // The parts of the device behind this driver that do not answer now while the rest does - a Modbus unit on a shared
    // line or behind a gateway: "unit 2". Their tags have no value (Tag::set_device_refused) and writes to them are
    // refused before the tag changes (write_route: NoAnswer) until they answer again; comm_watch puts a line on the
    // badge for each ("plc unit 2: no answer"). Any thread.
    virtual std::vector<std::string> not_answering() const { return {}; }
    // Connected and read, but the values were read too long ago (ms since then; 0: they are current, or the driver does
    // not say): a driver that reads in rounds has not completed a round for more than 5 x poll_ms (at least 2 s), or its
    // last round took longer - writes that keep coming and starve the reads, a device that answers slowly (FlowDriver
    // T14, #483); the ms since that round began. Its tags are
    // greyed and their alarms not checked (comm_watch.hpp) until a round is read in time; writes go on. Any thread.
    virtual uint32_t values_old_ms() const { return 0; }
    // The same, unit by unit (#523): a driver with several units (Modbus on a shared line or behind a gateway) decides it
    // for each unit, by the time since that unit's last complete read; a unit that does not answer is "no answer"
    // (not_answering), not old. unit -1: the whole driver (one unit, or a driver without units). Any thread.
    struct OldValues { int unit; uint32_t ms; };
    virtual std::vector<OldValues> values_old_units() const
    {
        const uint32_t ms = values_old_ms();
        if(ms == 0) return {};
        return { OldValues{ -1, ms } };
    }
    // Does unit `unit` of this driver give `tag` its value (a row it reads)? (comm_watch greys the tags of an old unit.)
    virtual bool unit_reads_tag(int unit, const Tag& tag) const { (void)unit; (void)tag; return true; }
    // The values are old because the rounds themselves are slow (the last complete round took longer than the limit -
    // not writes that starve the reads): what to do, for the log ("" = not that). Any thread.
    virtual std::string values_old_advice() const { return ""; }

    // ---- the heartbeat (a PLC driver whose settings name "heartbeat_tag"; README "Heartbeat")
    // A number the HMI counts up - 0, 1, 2 ... up to heartbeat_wrap(), then 0 again - every "heartbeat_ms" (default
    // 1000), written to the tag's address of THIS driver through its normal write path. The PLC watches it: when it
    // stops changing, the HMI is gone or frozen, and the PLC drops what only the HMI may hold ON (a jog).
    //   - Counted by the main loop (DriverRegistry::heartbeat_tick, a timer of the UI thread: main.cpp), never by the driver's thread: a
    //     screen that freezes stops the heartbeat too.
    //   - Written only while the driver takes writes (takes_writes: connected, read on this connection): nothing is
    //     written at the start nor kept for when the connection is back, and after a reconnect the beats start again
    //     once the device was read. Not an operation of a person (not in the operation log).
    //   - A refusal of the device, or the connection lost, is said once (the log, and the badge), not at every beat.
    // Does this driver write the tag to its device (a row of its map that is written, inside its "write_ranges")?
    virtual bool writes_tag(const Tag& tag) const { (void)tag; return false; }
    // ... and writes it to a bit (a coil, a bit device, a bit of a word, a BOOL): a heartbeat there never changes - it
    // is 1 from the second beat on, and the PLC sees no change. As far as the map tells (an EtherNet/IP tag without
    // "dtype" and an OPC UA node are known from the PLC only: heartbeat_on_bit).
    virtual bool writes_tag_as_bit(const Tag& tag) const { (void)tag; return false; }
    // The driver types that offer it (the PLC drivers: Modbus, SLMP, FINS, S7, EtherNet/IP, the OPC UA client).
    static bool heartbeat_type(const std::string& type);
    // What the heartbeat of a tag of this type and these limits counts up to before it starts again from 0 - the
    // lower of 32767 (what an int16 word of the PLC holds) and the tag's "max" - or why the tag cannot be one ("" = it can).
    static std::string heartbeat_tag_problem(const Tag& tag, double* wrap = nullptr);
    // UI thread, after the driver is made and before start(): reads "heartbeat_tag" / "heartbeat_ms". What is wrong is
    // an error in the log, and the heartbeat is off (also for --check, which reads the log). True: it is on.
    bool heartbeat_setup(const json& cfg);
    const Tag* heartbeat_tag() const { return beat_.tag; }
    uint32_t heartbeat_ms() const { return beat_.interval; }
    double   heartbeat_wrap() const { return beat_.wrap; }
    // UI thread, at every pass of the heartbeat's timer of the main loop (DriverRegistry::heartbeat_tick): the next beat when it is time.
    void heartbeat_tick(uint32_t now);

    // ---- writes (UI thread unless said otherwise)
    // Step 4 of write_tag (write_tag.hpp): does this driver send `v` (the tag's value, fitted to the tag) to its device?
    // nullopt: yes - also what a driver without a map of rows answers. A PLC driver answers from its map: NotAllowed for
    // a row outside "write_ranges", NotWritable for a row that is not written ("ro", a Modbus input, an SLMP bit of a
    // word) or that the driver did not take, DoesNotFit for a value the address does not hold (*why: "70000 does not fit
    // u16 (0 .. 65535)" - the row's type, its scale, a text longer than the field, BCD, the type the PLC said). The fit
    // is asked of the SAME function of the driver that makes the bytes it sends (each driver's encode): the question
    // and the send cannot disagree. Asked before the tag changes: the screen never shows a value that was not sent for
    // that. Any thread (the network writes from its own): what it reads is the map, or guarded.
    virtual std::optional<WriteProblem> write_route(const Tag& tag, const Value& v, std::string* why = nullptr) const { (void)tag; (void)v; (void)why; return std::nullopt; }
    // True while a write waits in the driver's queue or is on the wire (to let them go out before the driver stops).
    virtual bool writes_waiting() { return false; }
    // ---- inc / dec / toggle of a tag this driver reads and writes: read-modify-write (#531, write_tag.hpp)
    // One request of the write queue: the tag's address is read from the device now, the value is computed from what
    // was read (inc / dec: + by, at the tag's limits as before; toggle: 0 <-> 1) and written. The requests go out in the
    // order they were made, among the other writes (a "set" before an inc is written before the inc reads), and are
    // never merged. The value read is the tag's, as a read of a round is. What becomes of it:
    //   - the read or the write refused: that operation stops, said ("Not sent: <tag> (refused by the device)");
    //   - a timeout, an answer that cannot be: as any request's - the connection is made again, what waits is dropped
    //     (said), and nothing is sent again later (an inc sent twice would count twice);
    //   - a unit of a serial line that does not answer: that operation stops, said; the line is not opened again.
    // Does this driver do it (FlowDriver)? A driver that does not: inc / dec / toggle of its tags are refused (write_tag).
    virtual bool does_rmw() const { return false; }
    struct Rmw { bool toggle = false; double by = 0; };
    // UI thread, at the place of the press in the store's order of writes (TagStore::post_in_order): queued, or said
    // (no connection, not read yet: accept_write). False: nothing was queued.
    virtual bool read_modify_write(Tag& tag, const Rmw& op) { (void)tag; (void)op; return false; }
    // An inc / dec / toggle of the tag waits in the queue or is on the wire (a held button's repeat waits for it: Q7-2).
    // Any thread.
    virtual bool rmw_waiting(const Tag& tag) const { (void)tag; return false; }
    // (what became of a write: write_done. DoesNotFit: not sent - the driver's encode said no when it was to be sent: a
    // writer that does not ask write_route first (the heartbeat), or a type the PLC said only then (an EtherNet/IP row
    // without "dtype" that is not read, an OPC UA node). Not the device's refusal: nothing went out.)
    enum class WriteResult { Sent, Refused, NoAnswer, DoesNotFit };

protected:
    void link_set(bool on);                                      // any thread
    // The driver's thread: the map was read completely - a round of reading (a driver that reads in rounds: at the end
    // of every complete one), the OPC UA client's read of all its nodes after it connected. ONE call for every driver:
    // the first one on a connection lets writes through (takes_writes) and ends the greyed look (link_read).
    void link_polled();
    // The driver's "status_tag" (before start()): 1 once the map was read on the connection (link_read), with the
    // writes; the driver sets it to 0 when the connection goes. A project's "PLC OK" lamp lit at the TCP connect, before
    // the values were read again (SLMP, FINS, S7, the OPC UA client).
    void link_status_tag(Tag* t) { status_out_ = t; }
    // A mapped tag was written on the HMI side: true = put it in the queue. What is taken goes out in the order it was
    // written: the OFF of a held button before what was written after it.
    // No connection, or the device has not been read completely once since the start: false, and nothing is kept for
    // later - also not the OFF of a held button (HeldRelease, tag.hpp). When the connection is lost (a timeout that
    // closes it included), what was in progress is dropped; a reconnect is a start: nothing is written before the
    // device was read, what is read is the truth, and the HMI sends nothing by itself later (issue #452, rule A). A
    // write kept for later went out minutes late - a button press, setpoints, an OFF onto what another station had
    // switched on since. Said in the log once for each time the connection is away, and on the screen ("Not sent: <tag>
    // (no connection)"). What keeps a machine safe when the HMI's connection goes is a watchdog in the PLC.
    bool accept_write(Tag& tag, const Value& v);
    // The driver's thread: a write taken from the queue was sent, was refused by the device (a Modbus exception such as
    // 06 "busy", an SLMP / FINS end code, an S7 / CIP / OPC UA status), or got no answer. Said on the screen ("Not sent:
    // <tag> (refused by the device)"); nothing is asked again. For the OFF of a held button the sign stays (the PLC may
    // still hold the ON) until a write of that tag is sent: the person at the HMI decides - presses again.
    // Not sent (refused, no answer, does not fit): a tag the device reads never showed the value (Tag::command, #483:
    // it shows what is read) and keeps it; a widget the person moved shows the tag again at once (Tag::show_again).
    // (Up to 0.11 a tag it reads had "no value" after a write without an answer until its next read - the tag had shown
    // the value that was not sent. Nothing to take back now.)
    // DoesNotFit (why: what the encode said): said as refuse_write says it - the log, "Not sent: <tag> (does not fit the
    // address)" - and never as a refusal of the device (#452 BUG-3, BUG-10); for the OFF of a held button that sign
    // stays too: whatever the reason, an OFF that was not sent is on the screen until the tag is sent or read at it.
    void write_done(const Tag& tag, const Value& v, WriteResult r, const std::string& why = "");
    // Any thread: a write that was taken (accept_write said yes) is thrown away by the driver without having been sent -
    // it waited in the queue when the connection went, or the queue is full. It is said on the screen as every other
    // write that does not reach the device ("Not sent: <tag>") - it was lost without a word.
    // (no_answer: the device did not answer a write or read before it - the connection is made again; not "no connection")
    void write_dropped(const Tag& tag, const Value& v, bool queue_full = false, bool no_answer = false);
    // A value for a PLC word that does not fit its type ("u8", "s8", "u16", "s16", "u32", "s32", "u64", "s64", "float",
    // "double"; anything else: no check): why, or "". A u16 written 70000 went out as 4464, an s16 40000 came back
    // -25536 - without a word. Every driver asks here before it writes a number (tests: "a value that does not fit").
    // (public: the tests walk the types)
public:
    static std::string raw_range_problem(const char* type, double raw)
    {
        const std::string t = type;
        if(!std::isfinite(raw)) return "not a finite number";
        // (what rounds to a value of the type fits: 65535.4 is 65535; 65535.5 is 65536 and does not)
        auto out = [&](double lo, double hi) { return raw <= lo - 0.5 || raw >= hi + 0.5 ? number_text(raw) + vformat(" does not fit %s (%.0f .. %.0f)", type, lo, hi) : std::string(); };
        if(t == "u8") return out(0, 255);
        if(t == "s8") return out(-128, 127);
        if(t == "u16") return out(0, 65535);
        if(t == "s16") return out(-32768, 32767);
        if(t == "u32") return out(0, 4294967295.0);
        if(t == "s32") return out(-2147483648.0, 2147483647.0);
        // (a double holds every whole number up to 2^53 only: the ends are the nearest ones below 2^63 / 2^64)
        if(t == "u64") return raw <= -0.5 || raw >= 18446744073709551616.0 ? number_text(raw) + vformat(" does not fit %s (0 .. 18446744073709551615)", type) : std::string();
        if(t == "s64") return raw < -9223372036854775808.0 || raw >= 9223372036854775808.0 ? number_text(raw) + vformat(" does not fit %s (-9223372036854775808 .. 9223372036854775807)", type) : std::string();
        if(t == "float") return std::fabs(raw) > 3.4028234663852886e38 ? number_text(raw) + " does not fit a float" : std::string();
        return "";
    }
    // A text for an address that holds `length` characters: why it does not fit, or "". (It was cut without a word:
    // "LOT-2026-A" in 8 characters went to the PLC as "LOT-2026".)
    static std::string text_length_problem(const std::string& text, int length)
    {
        return static_cast<int>(text.size()) > length ? vformat("the text has %d characters, the address holds %d", static_cast<int>(text.size()), length) : std::string();
    }
protected:
    // why != "": the write is not sent - said in the log and on the screen (write_watch.hpp: "Not sent: <tag> (does not
    // fit the address)"). True: do not write. (A driver asks it with its encode where a write is queued: the writers
    // that do not go through write_tag - the heartbeat - get the same answer as write_route gives the others.)
    // The OFF of a held button that is refused so (delivered now: TagStore::delivering_release) gets the lasting sign.
    bool refuse_write(const std::string& tag, const std::string& why) const;
    // The driver's thread: true for a write of the heartbeat that the device refused again - the driver does not say it
    // in the log once more (the first refusal was said: heartbeat_done).
    bool heartbeat_quiet(const Tag& tag) const { return &tag == beat_.tag && beat_.refusals.load() > 0; }
    // Any thread: the PLC says the heartbeat's address is a bit (an EtherNet/IP BOOL, an OPC UA Boolean node). Said
    // once (the log, the badge), and no beat is written any more.
    void heartbeat_on_bit();
    bool device_next(uint64_t& id, DeviceRequest& r);           // the driver's thread
    bool device_waiting() { std::lock_guard<std::mutex> lock(device_lock_); return !device_in_.empty(); }     // any thread
    // (UI thread, device_post) a request came: a driver that waits between its rounds wakes up for it (FlowDriver)
    virtual void device_posted() {}
    void device_done(uint64_t id, DeviceResult r);
    void device_fail_all(const std::string& why);               // no connection: nobody waits in vain

private:
    std::string name_;
    struct Beat {
        Tag*     tag = nullptr;                          // (set before start(), not changed after)
        uint32_t interval = 1000, next_at = 0;
        double   wrap = 32767, value = -1;               // value: the last one written (-1: none yet)
        bool     running = false;                        // (UI thread) beats are written now
        mutable std::atomic<uint32_t> refusals{ 0 };     // the beats in a row the device did not take (any thread)
        std::atomic<bool> bit{ false };                  // the PLC says the address is a bit: no beats (heartbeat_on_bit)
    } beat_;
    // write_done / refuse_write of the heartbeat's tag: said once until the device takes a beat again. True: it was one.
    bool heartbeat_done(const Tag& tag, bool taken, int why) const;      // (why: a WriteProblem)
    std::mutex  device_lock_;
    std::deque<std::pair<uint64_t, DeviceRequest>> device_in_;
    std::deque<std::pair<uint64_t, DeviceResult>>  device_out_;
    uint64_t    device_id_ = 0;
    std::atomic<int>      link_{ -1 };
    uint64_t              offline_said_ = UINT64_MAX, unread_said_ = UINT64_MAX;    // (UI thread: accept_write)
    bool                  startup_said_ = false, parked_ = false;
    DriverAddressProblem  parked_why_;
    std::atomic<uint64_t> link_epoch_{ 0 }, link_polls_{ 0 }, link_stamp_{ 0 };
    // the pass of the main loop (TagStore::passes) from which writes are taken: 0 = the device was not read on this
    // connection yet (reset whenever the connection goes or comes)
    std::atomic<uint64_t> armed_from_{ 0 };
    // ... the first such pass since the start (read_since_start: never reset)
    std::atomic<uint64_t> started_from_{ 0 };
    Tag* status_out_ = nullptr;                          // (link_status_tag)
    // the OFF of held buttons taken and not sent yet (tag, value): one that does not arrive stays on the screen (write_done)
    std::mutex releases_lock_;
    std::vector<std::pair<const Tag*, Value>> releases_;
    bool release_done(const Tag& tag, const Value* v);      // (releases_lock_ held) v: nullptr = any value
    // refuse_write; release: the value of the held button's OFF that is refused (the lasting sign), or nullptr
    bool refuse_write_as(const std::string& tag, const std::string& why, const Value* release) const;
    void arm();
};

// Returns nullptr when the configuration is unusable.
using DriverFactory = std::function<std::unique_ptr<Driver>(const json& cfg)>;

class DriverRegistry {
public:
    void register_type(std::string type, DriverFactory factory);
    void register_builtins();

    // Create and start every driver of the JSON array. Returns the number started.
    int  load(const json* array);
    // Only read the settings of every driver of the array (nothing is started, nothing connects):
    // what is wrong goes to the log, as at a real start (--check). "sim" is left out (check_drivers.cpp).
    void check(const json* array);
    // Make the drivers of the array that are switched on, under the names they run under - never started: nothing
    // connects. What a scenario asks whether a write goes (--test, write_tag.hpp set_write_memory). "sim" is left out.
    std::vector<std::unique_ptr<Driver>> make_unstarted(const json* array);
    // Stops the drivers; before that, what waits in their queues gets up to a second to go out (flush_writes) - the OFF
    // of a button held when the runtime stops or the drivers are started again (System > Driver "Apply"). What cannot
    // go out (no connection) is not handed to the drivers started next: a reconnect is a start (Driver::accept_write).
    // A write from the network that waits for the UI thread is dropped, not written (network_writes.hpp: close / open).
    void stop_all();
    // Waits until no connected driver has a write waiting, at most `ms`. True: all went out.
    bool flush_writes(uint32_t ms);
    // UI thread: the heartbeats of the drivers that have one (Driver::heartbeat_tick) - from a timer of the main loop
    // (main.cpp), so that a frozen screen stops them.
    void heartbeat_tick(uint32_t now);
    // The drivers that run, in the order of the project. Any thread (the "Not sent" notices are posted from the drivers'
    // threads); a write is checked against them on the UI thread only - the network's too (network_writes.hpp).
    std::vector<Driver*> all() const;
    // One more, already started (tests).
    void add(std::unique_ptr<Driver> d) { std::lock_guard<std::mutex> l(list_lock_); drivers_.push_back(std::move(d)); }

private:
    std::vector<std::pair<std::string, DriverFactory>> factories_;
    std::vector<std::unique_ptr<Driver>> drivers_;   // (changed on the UI thread only, under list_lock_: all() reads it from any)
    mutable std::mutex list_lock_;
};

// ---- writes that did not reach a device, for the screen (write_watch.cpp). Any thread.
// lasting: the OFF of a held button that was not sent - for ANY reason: no connection, the device not read yet on the
// connection, refused by the device, no answer, does not fit, not writable, dropped from the queue when the connection
// went (issue #452, rule A: it is not sent later, the person decides - so the person must see it). The PLC may still
// hold the ON. Shown, not only max_age_ms, until
//   - a write of the tag is sent (write_notice_settle), or
//   - the tag is READ from its device (`by`, connected and read on the connection that is up now, the read later than
//     the notice) at the value the OFF wanted (`want`): the device holds it - whoever switched it off. Only the sign
//     ends: a read never makes the HMI send anything (rule A), or
//   - no held button's on_release writes the tag any more, or no driver writes it (write_notices_prune: F5, Driver Apply)
struct WriteNotice {
    std::string driver, tag;
    WriteProblem why;
    uint32_t at;
    bool lasting = false;
    std::optional<Value> want;          // (lasting) the value of the OFF
    const Driver* by = nullptr;         // (lasting) the driver that writes the tag - compared, used only while it runs
    uint64_t stamp = 0;                 // next_stamp when it was posted
};
void write_notice_post(const std::string& driver, const std::string& tag, WriteProblem why, bool lasting = false);
// The OFF of a held button (value `want`) to the tag, through driver `by` (nullptr: not running), was not sent: lasting
void write_notice_release(const std::string& driver, const std::string& tag, WriteProblem why, const Value& want, const Driver* by);
void write_notice_settle(const std::string& tag);
std::vector<WriteNotice> write_notices(uint32_t now, uint32_t max_age_ms);     // the newest of each tag (and its lasting one), oldest first
// The lasting notices whose tag `keep` refuses go (the screens or the drivers were loaded again)
void write_notices_prune(const std::function<bool(const std::string& tag)>& keep);
void write_notices_clear();

DriverRegistry& drivers();
// A driver's name is its ID (#483): its "name", else its type ("driver" without one) - an old project with one driver of
// a type and no "name" keeps working. ONE rule for the runtime (the driver's name: its tags, its "No connection" alarm
// comm.<name>, sys.comm.lost.<name>, the badge, its System > Driver page) and for the settings the device keeps for it
// (project.local.json, keyed by the name: one driver each, the first of the name). Two of one name are a --check
// problem, and the second is not started (driver_run_names).
std::string driver_name(const json& cfg);
// driver_name of each entry of the project's "drivers" array, in its order
std::vector<std::string> driver_names(const json* drivers);
// The name each driver of the array RUNS under: its driver_name - but a driver whose name an earlier one has already (a
// --check problem; it is not started: DriverRegistry::load) the name 0.11.0 gave it, "<name>#2", "<name>#3" ... (every
// entry counted, a switched-off one too), so that what is its own - its tags' device, its "No connection" alarm,
// sys.comm.lost.<name>#2 - stays its own and never becomes the first one's (review of #486, Q5B-1).
std::vector<std::string> driver_run_names(const json* drivers);
// A driver type that talks to a device holding the values (Modbus TCP / RTU / ASCII, SLMP, FINS, S7, EtherNet/IP under
// both its names, the OPC UA client) - not MQTT, the OPC UA server or a simulation. Any letter case.
bool plc_driver_type(const std::string& type);

// ---- the numbers among a driver's settings (port, poll_ms, timeout_ms ...): what each may be. ONE table for the drivers
// (driver_number: what they use), for System > Driver (the page refuses what is outside and says the range) and for
// `--check`. Each driver had its own cast or clamp, the page none: a port 99999 typed on the device was "Applied" and
// the driver talked to port 34463 (99999 in 16 bits); a poll interval of -1 was "Applied" (review 5, U2).
//
// The table holds what the drivers of every release TOOK, not what looks sensible: a project that ran must run the same
// after an update (review 5, Q3 - "unit_id 0 .. 247" lost the PLC of a Modbus TCP project with unit 255, the usual
// unit id of a device addressed by IP alone). Two kinds of numbers:
//   address  which device is talked to (port, unit, rack / slot, network / station / node numbers). Outside its range
//            there is no "nearest": the driver is NOT started - a wrapped or clamped number is another device's - and
//            it is shown as a lost connection (DriverRegistry::load: the log, the "No connection" badge, the status
//            tag false). A problem of `--check`.
//   timing   (poll_ms, timeout_ms, keepalive_s ...) outside its range the nearest allowed value is used, as every
//            release did (a fraction is cut off, as a cast did) - said in the log at the start, advice of `--check`.
struct DriverNumberRange {
    double min, max;
    bool   whole;                        // a whole number (a port, a count)
    bool   address = false;              // names the device (see above)
    std::string text() const;            // "1 .. 65535"
    bool has(double v) const { return std::isfinite(v) && v >= min && v <= max && (!whole || v == std::floor(v)); }
    double nearest(double v) const { return std::clamp(whole ? std::trunc(v) : v, min, max); }      // (v is finite)
};
// The range of the setting `key` of a driver of `type`; nullptr: not a number with limits (a text, a switch, a key the
// table does not know).
const DriverNumberRange* driver_number_range(const std::string& type, const std::string& key);
// The setting as the driver uses it: cfg[key] (dflt when it is not there). A value outside its range is said in the log
// and the nearest allowed one is used - for an address the default (the driver is not started with it: see above).
double driver_number(const json& cfg, const char* type, const char* key, double dflt);
// An address among the settings (and, for Modbus, a "unit_id" in a row of the map) that is outside its range or no
// number: what and why ("unit_id 300 is not a whole number 0 .. 255"), or "". The driver must not be started.
// A number of an address written otherwise is read as 0.9.1 read it (the drivers take it so: jnum): a text that is a
// number as that number ("port": "502"), true / false as 1 / 0, and null, a list or an object as the default - no
// problem then (--check advises to write the number). A text that is no number ("port": "abc") names no device.
std::string driver_address_problem(const json& cfg, const std::string& type, DriverAddressProblem* what = nullptr);
// How 0.9.1 read the value of an address: Number (a number), Text (a text that is a number: n), Bool (n = 0 / 1),
// Default (null, a list, an object: the default is used), NoNumber (a text that is not a number).
enum class AddressForm { Number, Text, Bool, Default, NoNumber };
AddressForm driver_address_form(const json& v, double& n);
// The text for the badge and System > Driver of a driver that is not started (park): "unit_id is out of range (0 .. 255)",
// in the language of the system screens.
std::string driver_parked_text(const DriverAddressProblem& p);

// ---- the word order of the 32-bit rows of a driver with 16-bit words (modbus_*, slmp, fins)
// A row of the map says it: "swap_words": true / false. What a row is that does not say it: "default_swap_words" among
// the settings of the driver (false when it is not there).
// The driver's own "swap_words" is NOT that default, and is not read at all: the designer offered it on the Modbus TCP
// driver up to 0.9.1 and no runtime used it. Read as the default (for some hours of main, review 5 FR10), a project
// that had it ticked read and WROTE every 32-bit row the other way round after an update (review 5, Q2): an update
// must not change what a running project reads and writes. It is named instead - in the log when the driver is made,
// and as advice of `--check` (driver_old_swap_words: the text, "" when the key is not there or false).
bool driver_default_swap_words(const json& cfg, const char* type);
std::string driver_old_swap_words(const json& cfg);

// ---- "write_ranges" (modbus_*, slmp, fins, s7, enip): ONE reading for the five drivers, for --check and for
// --capabilities (review 5, MD1: each driver read the key on its own, and S7 took a "write_ranges" that is not a list
// for "no limit" - everything could be written, and --check passed).
//   missing                         -> not limited: every row of the map that can be written is
//   there, in whatever form         -> limited: only what its valid entries name is written. A text, a number, an
//                                      object, an empty list, a list of mistakes: NOTHING is written, and it is said.
struct WriteRangeKind {
    const char* many;                                           // "ranges" / "tag names"
    const char* one;                                            // "range" / "tag name"
    const char* like;                                           // "a range like \"D0-D999\""
    bool (*valid)(const std::string& text, std::string& err);    // one entry is a range of this driver
};
// The kind of the driver type ("s7", "MODBUS_TCP" ...), or nullptr: that driver has no "write_ranges".
const WriteRangeKind* write_range_kind(const std::string& type);
struct WriteRanges {
    bool   limited = false;                 // the key is there
    size_t valid = 0;                       // entries taken
    std::vector<std::string> problems;      // what is wrong, in words ("write_ranges is not a list ...")
    bool nothing() const { return limited && valid == 0; }      // nothing can be written
};
// Reads cfg["write_ranges"]. take(text, err): the driver keeps the entry (true) or says why it is none; without it
// kind.valid is asked (nothing is kept: --check, --capabilities). log_as: every problem is also a warning in the log,
// "<log_as>: <problem>".
WriteRanges read_write_ranges(const json& cfg, const WriteRangeKind& kind, const std::function<bool(const std::string&, std::string&)>& take = nullptr,
                              const char* log_as = nullptr);
extern const WriteRangeKind kModbusWriteRange, kSlmpWriteRange, kFinsWriteRange, kS7WriteRange, kEnipWriteRange;

// The tag's device (Tag::device_driver) has no connection now, or has not read on it yet: what the tag holds is old
// (UI thread).
bool tag_device_offline(const Tag& t);

// ---- "access" of a row of a driver's map (and of the OPC UA server's "tags"): ONE reading for the drivers and for what
// reads the project besides them (--check, --capabilities, the tags' devices). "ro", "rw" or "wo" in any case of the
// letters ("RW" is "rw"); dflt when the row has none. A value it does not know ("r0", "read", "writeonly", a number)
// never makes a row writable (#452: it was taken as "rw" - written): it is "ro". With `driver` it is said in the log
// once, where the driver reads its map: "<driver>: tag '<tag>': unknown access "r0": read only".
std::string map_access(const json& row, const char* dflt, const char* driver = nullptr, const std::string& tag = "");

// Built-in drivers
std::unique_ptr<Driver> make_sim_driver(const json& cfg);
std::unique_ptr<Driver> make_modbus_tcp_driver(const json& cfg);
std::unique_ptr<Driver> make_modbus_rtu_driver(const json& cfg);     // serial line (or through a TCP gateway)
std::unique_ptr<Driver> make_modbus_ascii_driver(const json& cfg);
std::unique_ptr<Driver> make_fins_driver(const json& cfg);          // OMRON, FINS/TCP
std::unique_ptr<Driver> make_slmp_driver(const json& cfg);          // Mitsubishi MELSEC, SLMP / MC protocol 3E / 4E over TCP
std::unique_ptr<Driver> make_s7_driver(const json& cfg);            // Siemens S7, S7comm (PUT/GET) over ISO-on-TCP
std::unique_ptr<Driver> make_enip_driver(const json& cfg);          // EtherNet/IP (CIP) tags by name: Logix, Omron NJ / NX
std::unique_ptr<Driver> make_mqtt_driver(const json& cfg);          // MQTT 3.1.1 client (TLS by default)
std::unique_ptr<Driver> make_opcua_server_driver(const json& cfg);   // returns nullptr when built without HML_OPCUA
std::unique_ptr<Driver> make_opcua_client_driver(const json& cfg);   // nodes of another OPC UA server as tags (same)

} // namespace hml
