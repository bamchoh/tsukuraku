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
struct DriverAddressProblem { std::string key, value, range; };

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
    // A tag written now is sent: connected, the device read completely once since the start, and the main loop has
    // passed since (accept_write). UI thread.
    bool     takes_writes() const;

    // ---- the heartbeat (a PLC driver whose settings name "heartbeat_tag"; README "Heartbeat")
    // A number the HMI counts up - 0, 1, 2 ... up to heartbeat_wrap(), then 0 again - every "heartbeat_ms" (default
    // 1000), written to the tag's address of THIS driver through its normal write path. The PLC watches it: when it
    // stops changing, the HMI is gone or frozen, and the PLC drops what only the HMI may hold ON (a jog).
    //   - Counted by the main loop (DriverRegistry::poll, a timer of the UI thread), never by the driver's thread: a
    //     screen that freezes stops the heartbeat too.
    //   - Written only while the driver takes writes (takes_writes: connected, read once): nothing is written at the
    //     start nor kept for when the connection is back. Not an operation of a person (not in the operation log).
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
    // UI thread, at every pass of the timer of the main loop (DriverRegistry::poll): the next beat when it is time.
    void heartbeat_tick(uint32_t now);

    // ---- writes (UI thread unless said otherwise)
    // Called on every pass of the main loop (DriverRegistry::poll): what was kept for when the connection is back goes out.
    void poll_writes(uint32_t now);
    // True while a write waits in the driver's queue or is on the wire (to let them go out before the driver stops).
    virtual bool writes_waiting() { return false; }
    enum class WriteResult { Sent, Refused, NoAnswer };          // (what became of a write: write_done)
    // The tags whose "must arrive" write (MustArrive, tag.hpp) could not be sent yet.
    std::vector<std::string> kept_writes();
    // ... and of those, the ones that wait because the device refused them (asked again: see write_done).
    std::vector<std::string> kept_refused();
    // The "must arrive" writes that are not confirmed yet are taken out of this driver, which stops (tag name, value),
    // and given to the one that takes its place (DriverRegistry::stop_all / adopt_kept): sent first when it can.
    std::vector<std::pair<std::string, Value>> take_kept();
    void adopt_kept(Tag& tag, const Value& v);
    // The tags whose written address this driver does not read back: only rows "access": "wo", or a tag that is also
    // read at another address than the one it is written to (a feedback row, review 5 Y10), of a driver that does not
    // read a "wo" row (DriverRegistry::load). What the device holds for them cannot be looked at (write_done).
    void set_write_only(std::vector<const Tag*> tags) { std::lock_guard<std::mutex> lock(kept_lock_); write_only_ = std::move(tags); }
    // How long after the n-th refusal in a row a refused "must arrive" write is asked again: 1, 2, 4, 8, 16 s, then
    // every 30 s (write_done).
    static uint32_t refused_pace_ms(uint32_t n) { return n >= 6 ? 30000u : 1000u << (n ? n - 1 : 0); }

protected:
    void link_set(bool on);                                      // any thread
    // A mapped tag was written on the HMI side: true = put it in the queue.
    //  - No connection, or the device has not been read completely once since the start: false. A write made then is not
    //    kept for later: it went out when the link came back - a button press 13 s late, setpoints from minutes ago, in
    //    order. The value comes back from the device at the next read. Said in the log once for each time the connection
    //    is away, and on the screen (write_notice_post).
    //  - But a write made under MustArrive - the OFF of a button that is ON only while it is pressed - is kept, the newest
    //    value of each tag, and sent before anything else when the connection is back: without it the PLC kept the ON
    //    the press had written (review 4, S1).
    bool accept_write(Tag& tag, const Value& v);
    // The driver's thread: a write taken from the queue was sent, was refused by the device, or got no answer.
    // A "must arrive" write (the OFF of a held button) that the device REFUSES - a Modbus exception such as 06 "busy", an
    // SLMP / FINS end code, an S7 / CIP / OPC UA status - is not given up: the PLC kept the ON (review 5, SAF3). One rule
    // for every driver: it stays kept, the screen goes on saying "Release waiting to be sent: <tag> (refused by the
    // device)", and it is asked again after 1, 2, 4, 8, 16 s and then every 30 s - for as long as it is the newest wish
    // for that tag (a newer write of the tag that is sent takes its place) and the driver runs. A device that refuses
    // for good (an address it does not have, a protected area) is asked for ever at that pace: one small request in
    // 30 s is nothing on the wire, the sign stays on the screen as long as the PLC may hold the ON, and the log gets
    // three lines in all (the first refusal, "still refused" when the pace has reached 30 s, and when it is taken).
    //
    // It ENDS when the wish is fulfilled, by whoever: the tag is read from the device at the value the release wants
    // (the PLC program reset the bit, another station did). From then on a change of that bit is somebody else's and
    // not this HMI's to undo: asked again later, the stale OFF switched off what another station had just switched on
    // (review 5, Q1). The read must have STARTED after the refusal - one that was on its way then may hold what was
    // there before the press: with a driver that reads in rounds, a report that comes after the round that was running
    // at the refusal is over; with one that gets changes sent (opcua_client), the newest report once report_lag_ms()
    // have passed, if one came since the refusal. The value is compared as the tag holds it (after "scale" / "offset",
    // the bit of a word as 0 / 1; numbers to 1 part in a million: a float32 in the PLC). A row that is written and
    // never read ("access": "wo"), or a tag also read at another address, cannot be looked at: its refused release is NOT kept (as in 0.9.1) - said once in the
    // log and on the screen ("Not sent: <tag> (refused by the device)"); asked again, it switched off what another
    // station had switched on meanwhile (review 5, Z5).
    //
    // A release kept because the connection was away is sent when it is back only after a round of reading: if the
    // device holds its value by then, it is over and not sent (wait_for_read, review 5 Z6). A row that is never read
    // (or a tag also read at another address), and a driver that does not read in rounds (opcua_client), send it at once, as 0.9.1 did.
    //
    // And NO release is kept for a press that the device did not take - it refused it, the write was dropped (no
    // connection, a full queue), it did not fit: there is no ON of this HMI in the PLC, and an OFF sent minutes later
    // would undo somebody else's. Such a release is written once, as any other write (said on the screen when it does
    // not arrive). A press that got no answer may have been taken: its release is kept.
    void write_done(const Tag& tag, const Value& v, WriteResult r);
    // Any thread: a write that was taken (accept_write said yes) is thrown away by the driver without having been sent -
    // it waited in the queue when the connection went, or the queue is full. It is said on the screen as every other
    // write that does not reach the device ("Not sent: <tag>") - it was lost without a word. A kept one (MustArrive) is
    // not lost: it waits for the connection again.
    void write_dropped(const Tag& tag, const Value& v, bool queue_full = false);
    // Put a write that was kept into the queue now (accept_write is asked again and says yes).
    virtual void requeue_write(Tag& tag, const Value& v) { (void)tag; (void)v; }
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
    // why != "": the write is not sent - said in the log and on the screen (write_watch.hpp: "Not sent: <tag> (does not fit the address)"). True: do not write.
    bool refuse_write(const std::string& tag, const std::string& why) const;
    // A driver that does not read in rounds: how long after a refusal the newest report of the device is one that was
    // made after it (see write_done).
    virtual uint32_t report_lag_ms() const { return 2000; }
    void link_polled();
    // The driver's thread: true for a write of the heartbeat that the device refused again - the driver does not say it
    // in the log once more (the first refusal was said: heartbeat_done).
    bool heartbeat_quiet(const Tag& tag) const { return &tag == beat_.tag && beat_.refusals.load() > 0; }
    // Any thread: the PLC says the heartbeat's address is a bit (an EtherNet/IP BOOL, an OPC UA Boolean node). Said
    // once (the log, the badge), and no beat is written any more.
    void heartbeat_on_bit();
    bool device_next(uint64_t& id, DeviceRequest& r);           // the driver's thread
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
    uint64_t              offline_said_ = UINT64_MAX;    // (UI thread: accept_write)
    bool                  startup_said_ = false, resending_ = false, parked_ = false;
    DriverAddressProblem  parked_why_;
    std::atomic<uint64_t> link_epoch_{ 0 }, link_polls_{ 0 };
    // the pass of the main loop (TagStore::passes) from which writes are taken: 0 = the device was not read yet
    std::atomic<uint64_t> armed_from_{ 0 };
    struct Kept {
        Tag* tag; Value value; bool queued; uint32_t retry_at; uint32_t refused;      // refused: times in a row
        // since the first refusal: what the device reports for the tag is looked at (end_fulfilled)
        bool armed = false; uint64_t polls0 = 0, reports0 = 0; uint32_t refused_at = 0;
        // kept while the connection was away: before it is sent, the device is read once (send_kept, review 5 Z6) -
        // reports0 is then the count of the reports before the connection came back, polls0 the rounds when it came
        bool recheck = false;
    };
    std::vector<const Tag*> write_only_;                 // (under kept_lock_) set_write_only
    bool reads_back(const Tag& tag) const { return std::find(write_only_.begin(), write_only_.end(), &tag) == write_only_.end(); }   // (kept_lock_ held)
    void wait_for_read(Kept& k);                         // (kept_lock_ held) k waits for a round of reading before it is sent
    mutable std::mutex    kept_lock_;
    std::vector<Kept>     kept_;                         // must-arrive writes that are not confirmed yet, one for each tag
    // the tags whose newest ordinary write of this HMI the device did not get (refused, dropped, did not fit, no
    // connection): their release is not kept (under kept_lock_)
    mutable std::vector<const Tag*> untaken_;
    bool untaken(const Tag& tag) const;                  // (kept_lock_ held)
    void set_untaken(const Tag& tag, bool on) const;     // (kept_lock_ held)
    void end_fulfilled(uint32_t now);
    void keep(Tag& tag, const Value& v, bool queued);
    void send_kept(uint32_t now);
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
    // Stops the drivers; before that, what waits in their queues gets up to a second to go out (flush_writes).
    // hand_over: they are started again right away (System > Driver "Apply"): the "must arrive" writes that did not go
    // out - the OFF of a held button whose PLC is away - are held here for the new drivers (adopt_kept). They went with
    // the old ones, and the PLC kept the ON after it was back (review 5, SAF4). Without it (the runtime ends) each is
    // said in the log.
    void stop_all(bool hand_over = false);
    // After load(): every write held by stop_all(true) goes to the driver that has its tag now (Tag::device_driver) - also
    // when the Apply changed that driver's address or the tag's: the release is for the tag, wherever it lives now.
    // A tag no driver has any more: said in the log and on the screen ("Not sent"). Returns how many were handed on.
    size_t adopt_kept();
    // UI thread, every pass of the main loop (a timer does it once load() started a driver): Driver::poll_writes
    void poll(uint32_t now);
    // Waits until no connected driver has a write waiting, at most `ms`. True: all went out.
    bool flush_writes(uint32_t ms);
    // The drivers that run, in the order of the project.
    std::vector<Driver*> all() const;
    // One more, already started (tests).
    void add(std::unique_ptr<Driver> d) { drivers_.push_back(std::move(d)); }

private:
    std::vector<std::pair<std::string, DriverFactory>> factories_;
    std::vector<std::unique_ptr<Driver>> drivers_;
    lv_timer_t* poll_timer_ = nullptr;
    std::vector<std::pair<std::string, Value>> handed_;         // (stop_all(true) ... adopt_kept)
};

// ---- writes that did not reach a device, for the screen (write_watch.cpp). Any thread.
// (NotAllowed: outside the driver's "write_ranges"; DoesNotFit: the driver did not send it - Driver::refuse_write;
// QueueFull: too many writes were waiting and this one gave its place - Driver::write_dropped)
enum class WriteProblem { NotConnected, Refused, NoAnswer, NotAllowed, DoesNotFit, QueueFull };
struct WriteNotice { std::string driver, tag; WriteProblem why; uint32_t at; };
void write_notice_post(const std::string& driver, const std::string& tag, WriteProblem why);
std::vector<WriteNotice> write_notices(uint32_t now, uint32_t max_age_ms);     // the newest of each tag, oldest first
void write_notices_clear();

DriverRegistry& drivers();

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

// The tag belongs to a driver whose connection is down now: what is written to it is not sent (UI thread).
bool tag_device_offline(const Tag& t);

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
