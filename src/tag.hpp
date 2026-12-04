// Tag store: named, typed process variables shared between the UI and the data drivers.
//
//  - Tag::set_*() may be called from any thread.
//  - Subscribers run on the UI thread, from TagStore::dispatch().
//  - Every write carries a "source" pointer so a writer can ignore its own echo.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace hml {

enum class TagType { Bool, Int, Float, String };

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
    // printf-style format with a single conversion (%d %x %.1f %s ...). Empty = sensible default.
    std::string format(const std::string& fmt = {}) const;
    // Parse text into a value of the given type ("true", "12.5", ...).
    static std::optional<Value> parse(TagType type, const std::string& text);
};

// Subscription groups let the UI drop all of its subscriptions on hot reload
// without touching the drivers'.
enum class SubGroup { Driver, UI, Script, DataLog, Alarm, Texts, Screen, Sound, Transfer };

class TagStore;

class Tag {
public:
    using Callback = std::function<void(Tag& tag, const Value& value, const void* source)>;

    const std::string& name() const { return name_; }
    TagType type() const { return type_; }
    bool limits(double& min, double& max) const { min = min_; max = max_; return has_limits_; }

    Value  get() const;
    double get_number() const;

    // Set and mark dirty. The value is coerced to the tag's type and clamped to its limits.
    // Returns true if the stored value changed. This is the write path of everything on the
    // HMI side: widgets, actions, scripts, clients of the OPC UA server.
    bool set(const Value& v, const void* source);
    // A value read from a device (PLC): coerced to the tag's type but NOT clamped, so that the
    // HMI shows what the device really holds. The limits only restrict what the HMI writes.
    // The first value outside the limits is reported once per tag (warning in the log).
    // While a value written on the HMI side waits to be handed to the drivers, what a device
    // reports is dropped: it was read before that write and would undo it.
    bool set_from_device(const Value& v, const void* source);
    bool set_number_from_device(double n, const void* source) { return set_from_device(Value::number(n), source); }
    bool set_number(double n, const void* source) { return set(Value::number(n), source); }
    bool set_string(const std::string& s, const void* source) { return set(Value::string(s), source); }

    void subscribe(SubGroup group, Callback cb);

    // A guarded tag is written only while a TagGuardPass is open on this thread, or when the store's guard says so
    // (TagStore::set_guard): the fields of the system settings pages that decide who may change the device. Every
    // other write - a script, an action or a binding of the project, a schedule, a transfer, a recipe, a client of
    // the OPC UA server, a broker, a device - is refused: the value stays, set() returns false.
    void set_guarded(bool on) { guarded_ = on; }
    bool guarded() const { return guarded_; }

    // Read from a PLC by a driver: until the first value comes (set_from_device), what the tag holds is its initial value,
    // not the machine's - alarms wait for it (an alarm raised or cleared on that value was false).
    void set_device_fed(bool on) { device_fed_ = on; }
    bool waiting_for_device() const { return device_fed_ && !device_seen_; }
    bool device_fed() const { return device_fed_; }
    // The name of the driver that reads / writes this tag ("" = none): to tell whether a write can reach the device now
    // (driver.hpp: tag_device_offline)
    void set_device_driver(const std::string& name) { device_driver_ = name; }
    const std::string& device_driver() const { return device_driver_; }

private:
    friend class TagStore;
    struct Subscriber { SubGroup group; Callback cb; };

    Tag(TagStore& store, std::string name, TagType type, bool has_limits, double min, double max);
    Value coerce(const Value& in, bool clamp = true) const;
    bool  refused(const void* source) const;      // a guarded tag, and this write is not let through
    bool  store(Value nv, const void* source, bool from_device = false);

    TagStore&   store_;
    std::string name_;
    TagType     type_;
    Value       value_;
    bool        has_limits_;
    double      min_, max_;
    std::atomic<bool> range_reported_{ false };   // set_from_device: out-of-limits warning given
    std::atomic<bool> device_fed_{ false }, device_seen_{ false };   // see waiting_for_device()
    std::string       device_driver_;                                // (UI thread)
    std::atomic<bool> guarded_{ false };
    bool        dirty_ = false;          // initial values are pulled by the UI, never pushed to drivers
    const void* last_source_ = nullptr;
    bool        last_from_device_ = false;   // the pending change is what a device reported (not a write of the HMI side)
    std::vector<Subscriber> subs_;
};

class TagStore {
public:
    Tag* create(const std::string& name, TagType type, const Value* init, bool has_limits, double min, double max);
    Tag* find(const std::string& name) const;
    size_t count() const;
    std::vector<Tag*> all() const;      // in creation order

    void unsubscribe_group(SubGroup group);

    // UI thread: deliver pending changes. With force_ui every tag is delivered to UI
    // subscribers only (used right after screens are (re)built); pending driver
    // notifications are kept for the next normal dispatch.
    void dispatch(bool force_ui);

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
};

// While one lives, this thread writes guarded tags (the runtime itself: the page that owns the fields).
struct TagGuardPass {
    TagGuardPass();
    ~TagGuardPass();
    TagGuardPass(const TagGuardPass&) = delete;
    TagGuardPass& operator=(const TagGuardPass&) = delete;
};

TagStore& tags();

} // namespace hml
