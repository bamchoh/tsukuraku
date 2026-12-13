// Tag store: named, typed process variables shared between the UI and the data drivers.
//
//  - Tag::set_*() may be called from any thread.
//  - Subscribers run on the UI thread, from TagStore::dispatch().
//  - Every write carries a "source" pointer so a writer can ignore its own echo.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace hml {

enum class TagType { Bool, Int, Float, String };

// The longest text a string tag holds, in bytes (UTF-8; a longer one is cut at a whole character and that is said once
// for the tag). MQTT, the OPC UA server and recipes take 256 bytes from outside; a script and the OPC UA client had no
// limit at all, and a text of 300 000 characters froze the HMI for a minute when a label showed it (review 5 FR9).
constexpr size_t kTagStringMax = 4096;
// Does a value that comes from outside fit a tag as it is? (Tag::fit)
enum class ValueFit { Ok, NotAValue, NotWhole, OutOfRange };

TagType     type_from_name(const std::string& name, TagType dflt);
const char* type_name(TagType t);

struct Value {
    TagType     type = TagType::Float;
    double      num = 0;      // bool / int / float payload
    std::string str;          // string payload

    static Value number(double n, TagType t = TagType::Float) { Value v; v.type = t; v.num = n; return v; }
    static Value string(std::string s) { Value v; v.type = TagType::String; v.str = std::move(s); return v; }

    bool   is_string() const { return type == TagType::String; }
    double as_number() const;                              // strings are parsed with strtod
    bool   truthy() const;                                 // non-empty string / non-zero number
    // printf-style format with a single conversion (%d %x %.1f %s ...). Empty: the value itself - true / false, an
    // int as a whole number with every digit, a float as the shortest text that reads back the same (util.hpp
    // number_text: never rounded, no exponent below 1e21), a string as it is. This is the text of everything that is
    // sent, stored, compared or written.
    std::string format(const std::string& fmt = {}) const;
    // The same for a SCREEN: a float without a format is shown at 15 significant digits (util.hpp shown_number), so
    // that the noise of binary arithmetic is not read as a value. What is shown is never what is written.
    std::string shown(const std::string& fmt = {}) const;
    // Parse text into a value of the given type ("true", "12.5", ...). A number is the whole text (parse_number), else
    // nullopt.
    static std::optional<Value> parse(TagType type, const std::string& text);
};

// Subscription groups let the UI drop all of its subscriptions on hot reload
// without touching the drivers'.
enum class SubGroup { Driver, UI, Script, DataLog, Alarm, Texts, Screen, Sound, Transfer };

class TagStore;

// While one of these lives (in this thread), what is written to a tag is the OFF of a button that is ON only while it is
// pressed ("on_release"). It is sent as any other write - not kept when there is no connection - but when it is not
// sent for any reason, the screen says so until the tag is sent or read at that value (driver.hpp: WriteNotice).
class HeldRelease {
public:
    HeldRelease();
    ~HeldRelease();
    HeldRelease(const HeldRelease&) = delete;
    HeldRelease& operator=(const HeldRelease&) = delete;
};
// A HeldRelease lives now on this thread: what is written is the OFF of a held button (write_tag: one that is not sent
// for any reason gets the lasting "Not sent" sign - driver.hpp write_notice_post)
bool in_held_release();
// A number that only grows (any thread): what happened after what - a read of a device after a "Not sent" sign, after a
// connection came (Tag::device_read, write_notices)
uint64_t next_stamp();
// While one of these lives (in this thread), a widget is brought up to date with its tag: what it "writes" back while
// that is done (a text field tells that its text changed) is not a command for the device.
class TagEcho {
public:
    TagEcho();
    ~TagEcho();
    TagEcho(const TagEcho&) = delete;
    TagEcho& operator=(const TagEcho&) = delete;
};

class Tag {
public:
    using Callback = std::function<void(Tag& tag, const Value& value, const void* source)>;

    const std::string& name() const { return name_; }
    TagType type() const { return type_; }
    bool limits(double& min, double& max) const { min = min_; max = max_; return has_limits_; }
    // A number that comes from outside the project - typed by a person, given on the command line, scanned - and that the
    // limits of the tag do not allow: why ("120 is outside 0 .. 100"), or "". set() writes the nearest limit instead,
    // which is right for a slider and wrong for what somebody asked for: who takes such a value asks here first and
    // does not write it (review 4, SAF17).
    std::string outside_limits(double n) const;
    // A value that comes from OUTSIDE the project as it runs - typed by a person (a field, System > Tags), given on
    // the command line (--set), scanned, read from a recipe file, sent by a broker or by a client of the OPC UA
    // server, a text a transfer or a script turns into a number: does this tag take it AS IT IS? set() makes any
    // number fit (12.7 becomes 13 for an int tag, 120 the limit 100): right for a slider and for arithmetic, wrong for
    // what somebody asked for. Every such writer asks here first and writes only what is Ok - the ONE place of these
    // checks (review 5, SAF7: each earlier fix had left a neighbour open).
    //   NotAValue   a text for a number / bool tag, or what is no number (NaN, an infinity)
    //   NotWhole    a fraction for an int tag ("12.7 is not a whole number")
    //   OutOfRange  outside the limits of the tag, or beyond what an int tag holds
    // *why says it in English, for a log or a status line ("" when Ok). A string tag takes every text.
    ValueFit fit(const Value& v, std::string* why = nullptr) const;
    // The same for a text: parsed for the type of the tag (Value::parse: the whole text is the number; true / on / 1),
    // then fit(). The value to write, or nullopt (*fit and *why say what is wrong).
    std::optional<Value> from_text(const std::string& text, ValueFit* fit = nullptr, std::string* why = nullptr) const;

    Value  get() const;
    double get_number() const;
    // What the tag holds and since when (#574): microseconds since 1970 (UTC) of the last value a device reported and
    // the tag took - also when it was the same value: "last read" - or else of the last change from the HMI side.
    // The initial value: the time the tag was made.
    Value  get(int64_t* unix_us) const;

    // Set and mark dirty. The value is coerced to the tag's type (an int rounded), NOT clamped to its limits: whoever
    // writes for a person or the project goes through write_tag (write_tag.hpp), which refuses what the tag does not
    // take - or takes the nearest limit for a slider / an arc / inc / dec - before the tag changes; who calls set()
    // directly is the runtime itself (its sys.* tags, a driver's status tag, the heartbeat, the simulation) and writes
    // what it means. Returns true if the stored value changed. A guarded tag refuses (TagGuardPass).
    // What is not a number (NaN, an infinity: 0/0 in a script) is not written to a bool or an int tag: it became
    // "true", and an integer nobody chose - nor is a number beyond 64 bits to an int tag. The tag keeps its value;
    // said in the log (once per tag).
    // It is a command: the drivers that write to a device (subscribe(..., true)) are told also when the value is the one
    // the tag holds already - "set 1" to a register the PLC program clears by itself was sent once and never again.
    bool set(const Value& v, const void* source);
    // The same, but only a change is passed on (the transfers between devices: they repeat every period).
    bool set_if_changed(const Value& v, const void* source);
    // A PLC tag shows only what was read from the PLC (#483): a write of a tag its device READS is a command for that
    // device and nothing else - the value goes to the drivers (subscribe(..., true)) in the store's order of writes, the
    // tag keeps the value read last and changes at the next read. The alarms, the data log, the scripts and the screens
    // see read values only. Coerced as set() does; *sent: the value handed on. only_change: nothing when the tag holds
    // that value already (a transfer). False: nothing was handed on (nobody takes commands, or only_change).
    // A widget the person moved is shown the tag's value again once the result is known (show_again).
    bool command(const Value& v, const void* source, bool only_change = false, Value* sent = nullptr);
    // The UI subscribers (SubGroup::UI) get the tag's value again at the next dispatch, changed or not, with no source:
    // a widget the person moved shows what the tag holds. Any thread (a driver: the write was refused, got no answer,
    // was dropped). Also what a command (above) waits for: the first value its device reports after the command was
    // handed to the drivers calls it when that value is the one the tag held.
    void show_again();
    // v as the tag would hold it (its type; not clamped): what set() / command() store or hand on
    Value coerced(const Value& v) const { return coerce(v, false); }
    // A command of this tag waits to be handed on, or for the read after it (show_again is still to come)
    bool resync_pending() const;
    // A value read from a device (PLC): coerced to the tag's type but NOT clamped, so that the
    // HMI shows what the device really holds. The limits only restrict what the HMI writes.
    // The first value outside the limits is reported once per tag (warning in the log).
    // While a value written on the HMI side (set: a tag no device reads back) waits to be handed to the drivers, what a
    // device reports is dropped: it was read before that write and would undo it.
    bool set_from_device(const Value& v, const void* source);
    bool set_number_from_device(double n, const void* source) { return set_from_device(Value::number(n), source); }
    // The last value a device reported for this tag (set_from_device, taken: not one dropped for a write waiting) is `v`,
    // it came from `source` (the driver) and later than `after` (next_stamp). Any thread.
    bool device_read(const Value& v, const void* source, uint64_t after) const;
    bool set_number(double n, const void* source) { return set(Value::number(n), source); }
    bool set_string(const std::string& s, const void* source) { return set(Value::string(s), source); }

    // commands: also called for a write of the HMI side that did not change the value (see set())
    void subscribe(SubGroup group, Callback cb, bool commands = false);

    // A guarded tag is written only while a TagGuardPass is open on this thread, or when the store's guard says so
    // (TagStore::set_guard): the fields and the status lines of the system settings pages. Every
    // other write - a script, an action or a binding of the project, a schedule, a transfer, a recipe, a client of
    // the OPC UA server, a broker, a device - is refused: the value stays, set() returns false.
    void set_guarded(bool on) { guarded_ = on; }
    bool guarded() const { return guarded_; }
    // A write with this source now (on this thread) would be refused by the guard (write_tag asks before it writes)
    bool guard_refuses(const void* source) const { return refused(source); }

    // Read from a PLC by a driver: until the first value comes (set_from_device), what the tag holds is its initial value,
    // not the machine's - alarms wait for it (an alarm raised or cleared on that value was false).
    // Also a tag made from such tags ("from", below) while one of them waits, and a tag a script wrote in a run that read
    // such a value (set_from_initial): its value is computed from initial values, not the machine's (#718).
    void set_device_fed(bool on) { device_fed_ = on; }
    bool waiting_for_device() const;
    bool device_fed() const { return device_fed_; }
    // The device refuses to give this tag's value (a Modbus exception, an address / a name the PLC does not have): what
    // the tag holds is not the machine's. Set by the driver at every refused read, taken back by the next value
    // (set_from_device). The display greys such a tag as it does an offline one (comm_watch.hpp). Any thread.
    void set_device_refused(bool on) { device_refused_ = on; }
    bool device_refused() const { return device_refused_; }
    // The ONE device of the tag (#483: one tag, one device - a tag in the tables of two is a --check problem), set from the
    // project's drivers (project.cpp; data_transfer.hpp tag_devices): the driver whose table has it - a PLC-type map row,
    // else an MQTT subscribe. "" = none: a tag of the HMI (written freely, never stale; an MQTT publish of it changes nothing).
    // - writes: a write of the tag goes to it (a PLC row; one that is read only refuses it: "not writable") - write_tag.hpp,
    //   steps 4 and 5. An MQTT subscribe never: the broker gives the value, a write of the HMI side stays in the HMI.
    // - reads: it reads the value into the tag (a ro / rw row, a subscribe) - not a "wo" row: what such a tag shows is what
    //   the HMI wrote to the PLC. While the device is away the value is old either way: greyed, alarms on it not checked
    //   (driver.hpp: tag_device_offline).
    // Any thread: one immutable value, replaced as a whole (set on the UI thread at a load / Driver Apply while the MQTT
    // and OPC UA server threads read the write driver in write_tag) - a reader gets a copy, the old or the new.
    struct Device {
        std::string name;
        bool writes = false;
        bool reads = false;
    };
    std::shared_ptr<const Device> device() const
    {
        std::lock_guard<std::mutex> lock(device_lock_);
        return device_;
    }
    void set_device(Device d)
    {
        auto next = std::make_shared<const Device>(std::move(d));
        std::lock_guard<std::mutex> lock(device_lock_);
        device_ = std::move(next);
    }
    // the driver of the tag ("" = none)
    std::string device_driver() const { return device()->name; }
    // the driver a WRITE of it goes to ("" = none: written freely)
    std::string write_driver() const
    {
        const auto d = device();
        return d->writes ? d->name : std::string();
    }
    bool fed() const { return !device()->name.empty(); }
    // The driver READS this tag (a ro / rw row of its map, an MQTT subscribe) - not a PLC that only writes it
    bool read_by(const std::string& driver) const
    {
        const auto d = device();
        return d->reads && d->name == driver;
    }
    // A tag one PLC driver reads and writes (the common case; "" = neither)
    void set_device_driver(const std::string& name) { set_device({ name, !name.empty(), !name.empty() }); }

    // "from": the tags this one is made from - a script's result (flow_total = flow * 60), of tags a device reads (#718).
    // It counts as they do: greyed while one of them is (no connection, no value, old values), its alarms not checked
    // then, and waiting for their first values. A tag of the HMI had none of that: an alarm on flow_total was raised from
    // the initial value of flow at every start, and the screen showed it bright while the PLC was away. Set at a load,
    // before the drivers start; read on any thread after that. A chain (a from b from c) is followed 8 deep.
    void set_sources(std::vector<const Tag*> s) { sources_ = std::move(s); }
    const std::vector<const Tag*>& sources() const { return sources_; }
    // what greys it: a device, or tags it is made from
    bool follows_device() const { return fed() || !sources_.empty(); }
    // A script wrote this tag (of the HMI) in a run that had read a value its device had not given yet (an initial
    // value): the alarms on it wait as they wait for the device, until a run that read only values of the machine
    // writes it again (script.cpp; #718). With or without "from".
    void set_from_initial(bool on) { from_initial_ = on; }

private:
    friend class TagStore;
    struct Subscriber { SubGroup group; Callback cb; bool commands = false; };

    Tag(TagStore& store, std::string name, TagType type, bool has_limits, double min, double max);
    Value coerce(const Value& in, bool clamp = true) const;
    mutable std::atomic<bool> text_cut_said_{ false };       // "a text ... is cut" is said once for a tag
    bool  not_a_number(const Value& in);         // for a bool / int tag (said once)
    bool  refused(const void* source) const;      // a guarded tag, and this write is not let through
    bool  store(Value nv, const void* source, bool from_device = false, bool command = true);

    TagStore&   store_;
    std::string name_;
    TagType     type_;
    Value       value_;
    bool        has_limits_;
    double      min_, max_;
    std::atomic<bool> range_reported_{ false };   // set_from_device: out-of-limits warning given
    std::atomic<bool> device_fed_{ false }, device_seen_{ false };   // see waiting_for_device()
    std::atomic<bool> device_refused_{ false };                      // see set_device_refused()
    std::atomic<bool> from_initial_{ false };                        // see set_from_initial()
    std::vector<const Tag*> sources_;                                // see set_sources()
    bool waiting(int depth) const;
    std::atomic<bool> nan_reported_{ false };                        // set(): "not a number" said once
    mutable std::mutex device_lock_;                                 // (guards the pointer only: what it points at never changes)
    std::shared_ptr<const Device> device_ = std::make_shared<const Device>();
    std::atomic<bool> guarded_{ false };
    bool        dirty_ = false;          // initial values are pulled by the UI, never pushed to drivers
    const void* last_source_ = nullptr;
    bool        last_from_device_ = false;   // the pending change is what a device reported (not a write of the HMI side)
    bool        command_ = false;            // a write of the HMI side waits to be handed to the drivers (changed or not)
    bool        release_ = false;            // ... and it was made under HeldRelease
    Value       cmd_value_;                  // ... the value it hands on (the tag's own, or a command's: command())
    const void* cmd_source_ = nullptr;       // ... and who wrote it
    bool        cmd_detached_ = false;       // ... it is a command() that did not change the tag
    enum class Resync : uint8_t { None, Waiting, Handed };
    Resync      resync_ = Resync::None;      // command(): waits for dispatch, then for the next device value
    bool        again_ = false;              // show_again: the UI gets the value at the next dispatch
    bool        command_subs_ = false;       // somebody subscribed with "commands"
    uint64_t    seq_ = 0;                    // the place of its newest pending write in the store's order (TagStore::order_)
    uint64_t    visited_ = 0;                // the dispatch that delivered it last (each tag once in a dispatch)
    Value       device_value_;               // the last value a device reported and the tag took (device_read) ...
    const void* device_source_ = nullptr;    // ... who reported it ...
    uint64_t    device_stamp_ = 0;           // ... and when (next_stamp; 0: never)
    int64_t     value_time_ = 0;             // the time of value_ (get(int64_t*))
    std::vector<Subscriber> subs_;
};

class TagStore {
public:
    Tag* create(const std::string& name, TagType type, const Value* init, bool has_limits, double min, double max);
    Tag* find(const std::string& name) const;
    size_t count() const;
    std::vector<Tag*> all() const;      // in creation order

    void unsubscribe_group(SubGroup group);
    // Called at the end of every dispatch(false), after the subscribers: for who has to do something once after all
    // the tags of a pass (the alarms count themselves once, not after each one). Removed by unsubscribe_group().
    void on_pass_end(SubGroup group, std::function<void()> fn);

    // UI thread: deliver pending changes. With force_ui every tag is delivered to UI
    // subscribers only (used right after screens are (re)built); pending driver
    // notifications are kept for the next normal dispatch.
    // The changes are delivered in the order they were made, across tags (not in the order of the tags): "set sp, then
    // set go" reaches a driver as sp, then go - a handshake "write the setpoint, then start" starts on the new setpoint.
    // A tag written twice before a dispatch is delivered once, with its newest value, at the place of its newest write
    // (set 1 then set 0 in one action list: only the 0 is delivered - a pulse within one dispatch is not one). Every
    // subscriber of a tag is called once for it in a dispatch; what a subscriber writes meanwhile comes in the same
    // dispatch after it, a tag delivered already in the next one.
    void dispatch(bool force_ui);
    // UI thread: `fn` runs in dispatch(false) at this place of the order of the writes - after what was written before
    // it, before what is written after it. Never merged with anything. inc / dec / toggle of a tag its device reads
    // (#531, write_tag.cpp): the request goes to the driver's queue in the order pressed. It is a barrier for `barrier`:
    // a command of that tag waiting before it is kept at its place with its value - a later write of the tag does not
    // supersede it across the barrier ([set 5, inc, set 7]: 5, the inc, 7 - not the inc, 7).
    void post_in_order(Tag* barrier, std::function<void()> fn);
    // UI thread, inside a subscriber called by dispatch(): the write that is delivered now was made under HeldRelease
    bool delivering_release() const { return delivering_release_; }
    // how many times dispatch(false) ran since the tags were made (the passes of the main loop): any thread
    uint64_t passes() const { return passes_.load(); }

    void clear();

    // Who may write a guarded tag when no TagGuardPass is open: asked on the writing thread, with the source of the
    // write. It also notes what it refuses. None set: nobody.
    using Guard = std::function<bool(const Tag& tag, const void* source)>;
    void set_guard(Guard g);

private:
    friend class Tag;
    mutable std::mutex mutex_;
    std::vector<std::unique_ptr<Tag>> tags_;
    std::unordered_map<std::string, Tag*> index_;      // by name: find() is used for every binding and every script access
    Guard guard_;
    bool delivering_release_ = false;
    std::vector<std::pair<SubGroup, std::function<void()>>> pass_end_;      // (UI thread)
    // The pending changes in the order they were made (mutex_): a tag has an entry for each write since its last
    // delivery, the one whose seq is the tag's seq_ counts (the others were superseded and are skipped). Consecutive
    // writes of one tag (a slider dragged, a loop) share one entry; the superseded ones are thrown out when they pile up.
    struct Pending {
        Tag* tag; uint64_t seq;
        std::shared_ptr<const std::function<void()>> run;     // (post_in_order, tag nullptr)
        // a command held at its place by a barrier behind it (post_in_order): delivered with this value, whatever the tag
        // is written later
        bool frozen = false; Value cmd; const void* cmd_source = nullptr; bool release = false;
    };
    std::deque<Pending> order_;
    uint64_t seq_ = 0, dispatches_ = 0;
    void queue_change(Tag* t);                         // (mutex_ held) t's newest write goes to the end of order_
    std::atomic<uint64_t> passes_{ 0 };
};

// While one lives, this thread writes guarded tags (the runtime itself: the page that owns the fields).
struct TagGuardPass {
    TagGuardPass();
    ~TagGuardPass();
    TagGuardPass(const TagGuardPass&) = delete;
    TagGuardPass& operator=(const TagGuardPass&) = delete;
};
// While one lives, the passes open on this thread do not count: what runs inside is not the runtime's own write
// (the actions of a project that a page's command started - a schedule run from its page, a project installed).
struct TagGuardSuspend {
    TagGuardSuspend();
    ~TagGuardSuspend();
    TagGuardSuspend(const TagGuardSuspend&) = delete;
    TagGuardSuspend& operator=(const TagGuardSuspend&) = delete;
private:
    int was_;
};

TagStore& tags();

} // namespace hml
