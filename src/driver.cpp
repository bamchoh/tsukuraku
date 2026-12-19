#include "driver.hpp"
#include <algorithm>
#include <cctype>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include "network_writes.hpp"
#include "system_i18n.hpp"
#include "tag.hpp"
#include "util.hpp"

namespace hml {

// (a heartbeat whose tag the driver does not write: DriverRegistry::check, Driver::heartbeat_setup)
static const char* const kHeartbeatNotWritten = "this driver does not write it: map it in this driver's \"map\" to a word of the PLC that is written "
                                                "(access rw or wo) and inside its \"write_ranges\"";
// (... or writes it to a bit)
static const char* const kHeartbeatBit = "the heartbeat must be a word: a bit never changes (it is 1 from the second beat on) - map it to a "
                                         "register / word (a holding register, D, DM, DBW / MW, an INT or DINT tag)";

// ---- the numbers among a driver's settings (driver.hpp)
std::string DriverNumberRange::text() const { return number_text(min) + " .. " + number_text(max); }

const DriverNumberRange* driver_number_range(const std::string& type, const std::string& key)
{
    struct Row { const char* type; const char* key; DriverNumberRange range; };     // type: its beginning ("" = every driver)
    static const Row rows[] = {
        // (the first row that fits: a type's own row comes before the general one)
        // timing: the limits every release used (0.9.1: Modbus took any timeout, every poll interval from 10 ms up)
        { "modbus", "timeout_ms", { 1, 4294967295.0, true } },
        { "mqtt", "timeout_ms", { 200, 60000, true } },
        { "opcua_client", "timeout_ms", { 500, 60000, true } },
        { "", "timeout_ms", { 50, 60000, true } },
        { "", "poll_ms", { 10, 4294967295.0, true } },
        { "", "reconnect_ms", { 100, 30000, true } },
        { "", "publish_ms", { 50, 60000, true } },
        { "", "keepalive_s", { 5, 3600, true } },
        { "", "heartbeat_ms", { 100, 60000, true } },       // (the heartbeat: driver.hpp)
        { "", "send_wait_ms", { 0, 1000, true } },          // (#579: from an answer to the next request)
        { "", "qos", { 0, 1, true } },
        { "modbus", "baud", { 50, 4000000, true } },
        { "modbus", "data_bits", { 7, 8, true } },
        { "modbus", "stop_bits", { 1, 2, true } },
        { "modbus", "read_max", { 1, 125, true } },        // (registers a read may ask for: 125 is what one Modbus read can)
        // addresses
        { "", "port", { 1, 65535, true, true } },
        { "slmp", "local_port", { 1, 65535, true, true } },       // (this side's UDP port: #715)
        { "fins", "local_port", { 1, 65535, true, true } },
        // (Modbus TCP: 0 .. 255 - 255 is the usual unit id of a device addressed by its IP alone, 248 .. 254 are used by
        // gateways; a serial line has the stations 1 .. 247 and 0 for all of them)
        { "modbus_tcp", "unit_id", { 0, 255, true, true } },
        { "modbus", "unit_id", { 0, 247, true, true } },
        { "s7", "rack", { 0, 7, true, true } },
        { "s7", "slot", { 0, 31, true, true } },
        { "enip", "slot", { 0, 255, true, true } },
        { "ethernet_ip", "slot", { 0, 255, true, true } },
        { "slmp", "network", { 0, 255, true, true } },
        { "slmp", "pc", { 0, 255, true, true } },
        { "slmp", "io", { 0, 65535, true, true } },
        { "slmp", "station", { 0, 255, true, true } },
        { "fins", "dest_network", { 0, 255, true, true } },
        { "fins", "dest_node", { 0, 255, true, true } },
        { "fins", "dest_unit", { 0, 255, true, true } },
        { "fins", "node", { 0, 254, true, true } },
    };
    for(const Row& r : rows) {
        const size_t n = std::strlen(r.type);
        if(key == r.key && type.size() >= n && iequals(type.substr(0, n), r.type)) return &r.range;
    }
    return nullptr;
}

double driver_number(const json& cfg, const char* type, const char* key, double dflt)
{
    const json* v = jget(cfg, key);
    if(!v) return dflt;
    const double n = jnum(cfg, key, dflt);
    const DriverNumberRange* r = driver_number_range(type, key);
    if(!r || r->has(n)) return n;
    // (an address: the driver is not started with it - DriverRegistry::load says so; the default keeps what is made whole)
    if(r->address) return dflt;
    const double use = !std::isfinite(n) ? dflt : r->nearest(n);
    HML_WARN("%s: %s %s is not %s%s: %s is used (a setting outside its range)", type, key, json_text(*v).c_str(), r->whole ? "a whole number " : "", r->text().c_str(), number_text(use).c_str());
    return use;
}

AddressForm driver_address_form(const json& v, double& n)
{
    n = 0;
    if(v.is_number()) { n = v.get<double>(); return AddressForm::Number; }
    if(v.is_boolean()) { n = v.get<bool>() ? 1 : 0; return AddressForm::Bool; }
    if(!v.is_string()) return AddressForm::Default;
    // (the whole text, spaces around it aside: "502" is 502, "12abc" is no number - 0.9.1 took 12 of it)
    const std::string& s = v.get_ref<const std::string&>();
    const char* p = s.c_str();
    while(*p == ' ' || *p == '\t') p++;
    char* end = nullptr;
    const double d = std::strtod(p, &end);
    if(end == p) return AddressForm::NoNumber;
    while(*end == ' ' || *end == '\t') end++;
    if(*end != '\0') return AddressForm::NoNumber;
    n = d;
    return AddressForm::Text;
}

std::string driver_address_problem(const json& cfg, const std::string& type, DriverAddressProblem* what)
{
    if(!cfg.is_object()) return "";
    auto wrong = [&](const json& v, const DriverNumberRange& r, const std::string& key, const std::string& at) {
        double n = 0;
        const AddressForm f = driver_address_form(v, n);
        if(f == AddressForm::Default || (f != AddressForm::NoNumber && r.has(n))) return std::string();      // (as 0.9.1 read it)
        if(what) *what = { key, json_text(v), r.text(), "" };
        return at + key + " " + json_text(v) + " is not " + (r.whole ? "a whole number " : "") + r.text();
    };
    for(auto k = cfg.begin(); k != cfg.end(); ++k) {
        const DriverNumberRange* r = driver_number_range(type, k.key());
        if(!r || !r->address) continue;
        if(const std::string w = wrong(k.value(), *r, k.key(), ""); !w.empty()) return w;
    }
    // Modbus: a row of the map may name its own unit
    if(const DriverNumberRange* r = driver_number_range(type, "unit_id"))
        if(const json* map = jget(cfg, "map"); map && map->is_array())
            for(size_t i = 0; i < map->size(); i++)
                if(const json* u = (*map)[i].is_object() ? jget((*map)[i], "unit_id") : nullptr)
                    if(const std::string w = wrong(*u, *r, "unit_id", "map[" + std::to_string(i) + "]: "); !w.empty()) {
                        if(what) what->key = "map[" + std::to_string(i) + "]: unit_id";
                        return w;
                    }
    return "";
}

std::string driver_parked_text(const DriverAddressProblem& p)
{
    if(p.key.empty() && !p.reason.empty() && !p.value.empty())
        return sys_text("Not started") + ": " + vformat(sys_text(p.reason).c_str(), p.value.c_str(), p.range.c_str());
    if(p.key.empty() && !p.reason.empty()) return sys_text("Not started") + ": " + sys_text(p.reason);
    if(p.key.empty()) return sys_text("Not started");
    return sys_text("Not started") + ": " + vformat(sys_text("%s is out of range (%s)").c_str(), (p.key + " " + p.value).c_str(), p.range.c_str());
}

// ---- the word order of the 32-bit rows (driver.hpp)
std::string driver_old_swap_words(const json& cfg)
{
    if(!jbool(cfg, "swap_words", false)) return "";
    // (review 5, Z8: the advice steered a project that works into swapping all its 32-bit values: taking it out is the advice)
    return "\"swap_words\" among the settings of the driver is not used, and never was (it counts in a row of the map only): the 32-bit rows are "
           "read and written as they always were - take it out, that changes nothing. Only if the 32-bit values of this device have been wrong "
           "all along: \"default_swap_words\": true reads and writes every 32-bit row without its own \"swap_words\" with the other word order";
}

bool driver_default_swap_words(const json& cfg, const char* type)
{
    if(const std::string old = driver_old_swap_words(cfg); !old.empty()) HML_WARN("%s: %s", type, old.c_str());
    return jbool(cfg, "default_swap_words", false);
}

// ---- "write_ranges": one reading for every driver that has it (driver.hpp)
const WriteRangeKind* write_range_kind(const std::string& type)
{
    if(type.size() >= 6 && iequals(type.substr(0, 6), "modbus")) return &kModbusWriteRange;
    if(iequals(type, "slmp")) return &kSlmpWriteRange;
    if(iequals(type, "fins")) return &kFinsWriteRange;
    if(iequals(type, "s7")) return &kS7WriteRange;
    if(iequals(type, "enip") || iequals(type, "ethernet_ip")) return &kEnipWriteRange;
    return nullptr;
}

WriteRanges read_write_ranges(const json& cfg, const WriteRangeKind& kind, const std::function<bool(const std::string&, std::string&)>& take, const char* log_as)
{
    WriteRanges out;
    const json* wr = jget(cfg, "write_ranges");
    if(!wr) return out;
    // A protection that somebody wrote down must not turn into "everything" by a mistake in it: from here on only
    // what a valid entry names is written.
    out.limited = true;
    if(!wr->is_array()) out.problems.push_back(std::string("write_ranges is not a list of ") + kind.many + ": nothing can be written");
    else {
        for(const json& r : *wr) {
            std::string s = r.is_string() ? r.get<std::string>() : json_text(r);
            s.erase(0, s.find_first_not_of(" \t\r\n"));
            s.erase(s.find_last_not_of(" \t\r\n") + 1);
            std::string err;
            if(r.is_string() && (take ? take(s, err) : kind.valid(s, err))) { out.valid++; continue; }
            out.problems.push_back("write_ranges: \"" + s + "\" is not " + kind.like + (err.empty() ? "" : ": " + err));
        }
        if(!out.valid) out.problems.push_back(std::string("write_ranges has no valid ") + kind.one + ": nothing can be written");
    }
    if(log_as) for(const std::string& p : out.problems) HML_WARN("%s: %s", log_as, p.c_str());
    return out;
}

void DriverRegistry::register_type(std::string type, DriverFactory factory)
{
    factories_.emplace_back(std::move(type), std::move(factory));
}

void DriverRegistry::register_builtins()
{
    register_type("sim", make_sim_driver);
    register_type("modbus_tcp", make_modbus_tcp_driver);
    register_type("modbus_rtu", make_modbus_rtu_driver);
    register_type("modbus_ascii", make_modbus_ascii_driver);
    register_type("slmp", make_slmp_driver);
    register_type("fins", make_fins_driver);
    register_type("s7", make_s7_driver);
    register_type("enip", make_enip_driver);
    register_type("ethernet_ip", make_enip_driver);
    register_type("mqtt", make_mqtt_driver);
    register_type("opcua_server", make_opcua_server_driver);
    register_type("opcua", make_opcua_server_driver);
    register_type("opcua_client", make_opcua_client_driver);
}

std::string driver_name(const json& cfg) { return jstr(cfg, "name", jstr(cfg, "type", "driver")); }

std::vector<std::string> driver_names(const json* array)
{
    std::vector<std::string> names;
    if(!array || !array->is_array()) return names;
    for(const json& cfg : *array) names.push_back(driver_name(cfg));
    return names;
}

std::vector<std::string> driver_run_names(const json* array)
{
    // (0.11.0's driver_names, as it was; the designer's Save gives the same names: model_problems.js runDriverNames)
    std::vector<std::string> names = driver_names(array);
    std::map<std::string, int> seen;
    std::set<std::string> taken(names.begin(), names.end());   // (a "x#2" written by hand is not made twice)
    for(std::string& name : names) {
        const std::string base = name;
        if(++seen[base] > 1) {
            do name = base + "#" + std::to_string(seen[base]); while(taken.count(name) && ++seen[base]);
            taken.insert(name);
        }
    }
    return names;
}

namespace {
// A driver of the project that is not running and never will be with these settings: its factory refused them, or it
// did not start (DriverRegistry::load). It stands in for it - parked: a lost connection with its reason - so that its
// tags are greyed, their alarms counted as not checked and the badge says why (review 6, Q2-3: they looked good).
class NotStartedDriver final : public Driver {
public:
    explicit NotStartedDriver(std::string type) : type_(std::move(type)) {}
    const char* type() const override { return type_.c_str(); }
    bool start() override { return true; }
    void stop() override {}
private:
    std::string type_;
};
} // namespace

int DriverRegistry::load(const json* array)
{
    if(!array || !array->is_array()) return 0;
    int started = 0;
    const std::vector<std::string> names = driver_run_names(array);
    // a driver of a type with a connection that does not run: kept, parked with the reason (NotStartedDriver)
    auto not_started = [&](const std::string& type, const std::string& name, const json& cfg, DriverAddressProblem why) {
        const bool link = plc_driver_type(type) || iequals(type, "mqtt");
        const std::string reason = why.value.empty() ? why.reason : vformat(why.reason.c_str(), why.value.c_str(), why.range.c_str());
        HML_ERROR("driver '%s' (%s): %s - the driver is NOT started%s", name.c_str(), type.c_str(), reason.c_str(), link ? "; shown as a lost connection" : "");
        if(!link) return;
        auto d = std::make_unique<NotStartedDriver>(type);
        d->set_name(name);
        d->park(std::move(why));
        if(auto st = jstr_opt(cfg, "status_tag"); st && !st->empty()) if(Tag* t = tags().find(*st)) t->set_number(0, nullptr);
        std::lock_guard<std::mutex> l(list_lock_);
        drivers_.push_back(std::move(d));
    };
    for(size_t i = 0; i < array->size(); i++) {
        const json& cfg = (*array)[i];
        const std::string& name = names[i];
        auto type = jstr_opt(cfg, "type");
        if(!type) { HML_WARN("driver without \"type\" skipped"); continue; }
        if(!jbool(cfg, "enabled", true)) { HML_INFO("driver '%s' disabled", type->c_str()); continue; }

        const DriverFactory* factory = nullptr;
        for(const auto& f : factories_) {
            if(iequals(f.first, *type)) { factory = &f.second; break; }
        }
        if(!factory) { HML_WARN("unknown driver type '%s'", type->c_str()); continue; }

        // A driver's name is its ID (#483): two of one name - two of a type without "name", a name written twice: a
        // project of 0.11.0 on an updated device - are a --check problem. The second is NOT started: under the first
        // one's name its tags went to the first one's device and the first one's settings on the device were its own (a
        // write of its tag reached the other PLC - Q5B-1, Q5B-2). It is parked under the name 0.11.0 gave it
        // (driver_run_names): its tags greyed, their alarms not checked, their writes refused, the badge says what to do.
        if(name != driver_name(cfg)) {
            DriverAddressProblem why;
            why.reason = "%s - two drivers named '%s': open the project in the designer and save it";
            why.value = *type;
            why.range = driver_name(cfg);
            not_started(*type, name, cfg, std::move(why));
            continue;
        }
        std::unique_ptr<Driver> d = (*factory)(cfg);
        if(!d) {
            not_started(*type, name, cfg, { "", "", "", "its settings cannot be used" });
            continue;
        }
        d->set_name(name);
        // An address outside its range (unit_id 300, port 99999, station 256): there is no device of that number, and
        // the number cut to its bits or moved to the nearest one is ANOTHER device's. The driver is not started; it is
        // there as one whose connection is lost - the "No connection" badge and alarm, its values greyed, its status
        // tag false - and the log says why.
        DriverAddressProblem what;
        if(const std::string why = driver_address_problem(cfg, *type, &what); !why.empty()) {
            HML_ERROR("driver '%s' (%s): %s - the driver is NOT started (a number made to fit would be another device's); shown as a lost connection",
                      d->name().c_str(), d->type(), why.c_str());
            d->park(what);
            if(auto st = jstr_opt(cfg, "status_tag"); st && !st->empty()) if(Tag* t = tags().find(*st)) t->set_number(0, nullptr);
            std::lock_guard<std::mutex> l(list_lock_);
            drivers_.push_back(std::move(d));
            continue;
        }
        d->heartbeat_setup(cfg);
        if(!d->start()) {
            not_started(*type, name, cfg, { "", "", "", "it could not be started" });
            continue;
        }
        HML_INFO("driver '%s' (%s) started", d->name().c_str(), d->type());
        std::lock_guard<std::mutex> l(list_lock_);
        drivers_.push_back(std::move(d));
        started++;
    }
    return started;
}

void DriverRegistry::check(const json* array)
{
    if(!array || !array->is_array()) return;
    const std::vector<std::string> names = driver_names(array);
    for(size_t i = 0; i < array->size(); i++) {
        const json& cfg = (*array)[i];
        auto type = jstr_opt(cfg, "type");
        if(!type || iequals(*type, "sim")) continue;
        const std::string hb = jstr(cfg, "heartbeat_tag", "");
        // a switched-off driver: its heartbeat only - as every other check of a driver's settings, it counts (System >
        // Driver switches it on, on the device; the designer says the same - review of #486, Q5B-7)
        const bool on = jbool(cfg, "enabled", true);
        if(!on && (hb.empty() || !Driver::heartbeat_type(*type))) continue;
        for(const auto& f : factories_) {
            if(!iequals(f.first, *type)) continue;
            std::unique_ptr<Driver> d = f.second(cfg);
            if(!d) { if(on) HML_WARN("driver '%s' cannot be used with these settings", names[i].c_str()); }
            // the heartbeat's tag must be one this driver writes (the rest of it check_drivers.cpp says, with the place)
            else if(!hb.empty() && Driver::heartbeat_type(*type))
                if(const Tag* t = tags().find(hb); t && Driver::heartbeat_tag_problem(*t).empty() && (!d->writes_tag(*t) || d->writes_tag_as_bit(*t)))
                    HML_WARN("driver '%s' (%s): heartbeat_tag \"%s\": %s - the driver runs WITHOUT a heartbeat%s", names[i].c_str(), type->c_str(), hb.c_str(),
                             d->writes_tag(*t) ? kHeartbeatBit : kHeartbeatNotWritten, on ? "" : " when it is switched on");
            break;
        }
    }
    tags().unsubscribe_group(SubGroup::Driver);           // (what the drivers subscribed to is gone with them)
}

std::vector<std::unique_ptr<Driver>> DriverRegistry::make_unstarted(const json* array)
{
    std::vector<std::unique_ptr<Driver>> out;
    if(!array || !array->is_array()) return out;
    const std::vector<std::string> names = driver_run_names(array);
    for(size_t i = 0; i < array->size(); i++) {
        const json& cfg = (*array)[i];
        auto type = jstr_opt(cfg, "type");
        if(!type || iequals(*type, "sim") || !jbool(cfg, "enabled", true)) continue;
        for(const auto& f : factories_) {
            if(!iequals(f.first, *type)) continue;
            if(std::unique_ptr<Driver> d = f.second(cfg)) { d->set_name(names[i]); out.push_back(std::move(d)); }
            break;
        }
    }
    tags().unsubscribe_group(SubGroup::Driver);           // (what the drivers subscribed to: they never run)
    return out;
}

void DriverRegistry::heartbeat_tick(uint32_t now)
{
    for(auto& d : drivers_) d->heartbeat_tick(now);
}

bool DriverRegistry::flush_writes(uint32_t ms)
{
    const uint32_t t0 = millis();
    for(;;) {
        bool waiting = false;
        for(auto& d : drivers_) {
            if(d->link_state() != 1) continue;               // (nothing goes out there)
            if(d->writes_waiting()) waiting = true;
        }
        if(!waiting) return true;
        if(millis() - t0 >= ms) return false;
        sleep_ms(2);
    }
}

void DriverRegistry::stop_all()
{
    // A write from the network that still waits for this thread (network_writes.hpp) is dropped, and none is taken until
    // the drivers are gone: it was not checked against these drivers and must not go to the next ones. A waiting OPC UA
    // client is answered BadTimeout now - its server is stopped below, its thread joined.
    network_writes().close();
    // What this thread committed and did not hand to the drivers yet - the tag store hands changes to them at its
    // dispatch - is handed to them now, the drivers it was checked against: a write of an action, a script or a transfer
    // earlier in the same pass of the loop as the reload or Driver Apply (it would go to the next drivers).
    if(!drivers_.empty()) tags().dispatch(false);
    // What was just written - the OFF of a button that was held when the runtime is told to stop - goes out first: the
    // queues went with the drivers, and the PLC kept the ON (review 4, S3).
    if(!drivers_.empty() && !flush_writes(1000)) HML_WARN("drivers: writes were still waiting after 1 s; they are not sent");
    for(auto it = drivers_.rbegin(); it != drivers_.rend(); ++it) if(!(*it)->parked()) (*it)->stop();
    tags().unsubscribe_group(SubGroup::Driver);
    {
        std::lock_guard<std::mutex> l(list_lock_);   // (every driver's thread has ended: none writes a tag now)
        drivers_.clear();
    }
    network_writes().open();
}

std::vector<Driver*> DriverRegistry::all() const
{
    std::lock_guard<std::mutex> l(list_lock_);
    std::vector<Driver*> out;
    for(const auto& d : drivers_) out.push_back(d.get());
    return out;
}

// ---------------------------------------------------------------- addresses without a tag

uint64_t Driver::device_post(const DeviceRequest& r)
{
    uint64_t id = 0;
    {
        std::lock_guard<std::mutex> lock(device_lock_);
        if(device_in_.size() >= 16) return 0;
        device_in_.emplace_back(id = ++device_id_, r);
    }
    device_posted();
    return id;
}

bool Driver::device_take(uint64_t id, DeviceResult& out)
{
    std::lock_guard<std::mutex> lock(device_lock_);
    for(auto it = device_out_.begin(); it != device_out_.end(); ++it) {
        if(it->first != id) continue;
        out = std::move(it->second);
        device_out_.erase(it);
        return true;
    }
    return false;
}

bool Driver::device_next(uint64_t& id, DeviceRequest& r)
{
    std::lock_guard<std::mutex> lock(device_lock_);
    if(device_in_.empty()) return false;
    id = device_in_.front().first;
    r = std::move(device_in_.front().second);
    device_in_.pop_front();
    return true;
}

void Driver::device_done(uint64_t id, DeviceResult r)
{
    // (an error may quote what was typed: never more than a screen can show)
    if(r.error.size() > 200) r.error = r.error.substr(0, 200) + " ...";
    std::lock_guard<std::mutex> lock(device_lock_);
    device_out_.emplace_back(id, std::move(r));
    while(device_out_.size() > 32) device_out_.pop_front();       // (answers nobody came for)
}

void Driver::device_fail_all(const std::string& why)
{
    std::lock_guard<std::mutex> lock(device_lock_);
    for(auto& q : device_in_) {
        DeviceResult r;
        r.error = why;
        device_out_.emplace_back(q.first, std::move(r));
    }
    device_in_.clear();
    while(device_out_.size() > 32) device_out_.pop_front();
}

bool Driver::refuse_write(const std::string& tag, const std::string& why) const
{
    if(why.empty()) return false;
    // (the drivers ask it where a write is handed to them - TagStore::dispatch, the UI thread: the value delivered is
    // the tag's)
    std::optional<Value> release;
    if(tags().delivering_release())
        if(const Tag* t = tags().find(tag)) release = t->get();
    return refuse_write_as(tag, why, release ? &*release : nullptr);
}

bool Driver::refuse_write_as(const std::string& tag, const std::string& why, const Value* release) const
{
    if(why.empty()) return false;
    if(beat_.tag && beat_.tag->name() == tag) { heartbeat_done(*beat_.tag, false, static_cast<int>(WriteProblem::DoesNotFit)); return true; }
    if(Tag* t = tags().find(tag)) t->show_again();             // (a widget the person moved shows the tag again: not sent)
    HML_WARN("%s: writing '%s': %s - not written", type(), tag.c_str(), why.c_str());
    if(release) write_notice_release(name_, tag, WriteProblem::DoesNotFit, *release, this);
    else write_notice_post(name_, tag, WriteProblem::DoesNotFit);
    return true;
}

// ---------------------------------------------------------------- writes

void Driver::link_set(bool on)
{
    if(!on) {
        // (the read of a connection that went is no read of the next one: link_read)
        link_.store(0);
        armed_from_ = 0;
        return;
    }
    if(link_.load() == 1) return;
    armed_from_ = 0;                                 // (before link_ is 1: the UI thread never sees an old read of a new connection)
    link_stamp_ = next_stamp();                      // (what is read from now on is of this connection: write_notices)
    link_.store(1);
    link_epoch_++;
    if(!link_reports_reads()) arm();                 // (a driver that does not say when it has read: the connection is the read)
}

// The one way a driver says "my map was read completely on this connection" (a round of reading; the OPC UA client: the
// values of all its nodes). Before the first one after a (re)connect nothing is written and the values are greyed.
void Driver::link_polled()
{
    link_polls_++;
    if(link_.load() == 1 && armed_from_.load() == 0) arm();
}

// The driver's thread: the device was read completely for the first time on this connection. Writes are taken from the
// next pass of the main loop - and never in its first two passes: what a start script, --set or a schedule that catches
// up wrote before the device was read is not sent, whether the PLC answered quickly or not (it was sent sometimes;
// review 4, S10).
void Driver::arm()
{
    const uint64_t p = tags().passes();
    const uint64_t from = p + 1 < 3 ? 3 : p + 1;
    armed_from_ = from;
    uint64_t none = 0;
    started_from_.compare_exchange_strong(none, from);
    if(status_out_) status_out_->set_number(1, this);      // (the status tag says "read", not "connected": link_status_tag)
}

namespace {
bool same_value(const Value& a, const Value& b) { return a.is_string() == b.is_string() && (a.is_string() ? a.str == b.str : a.num == b.num); }
}

// (releases_lock_ held) the release of `tag` with the value `v` that was taken: it is not waited for any more
bool Driver::release_done(const Tag& tag, const Value* v)
{
    for(auto it = releases_.begin(); it != releases_.end(); ++it) {
        if(it->first != &tag || (v && !same_value(it->second, *v))) continue;
        releases_.erase(it);
        return true;
    }
    return false;
}

bool Driver::accept_write(Tag& tag, const Value& v)
{
    if(takes_writes()) {
        std::lock_guard<std::mutex> lock(releases_lock_);
        release_done(tag, nullptr);                            // (a newer write of the tag: what becomes of this one counts)
        if(tags().delivering_release()) releases_.emplace_back(&tag, v);
        return true;
    }
    // Not sent, and not kept for later - also not the OFF of a held button: a reconnect is a start (driver.hpp)
    // (a beat set just before the connection went: nothing to say - heartbeat_tick says once that the beats stopped)
    if(&tag == beat_.tag) return false;
    tag.show_again();                                          // (a widget the person moved shows the tag again)
    const uint64_t e = link_epoch_.load();
    // (the OFF of a held button: whatever the reason, the sign stays - write_notice_release)
    const bool release = tags().delivering_release();
    auto say = [&](WriteProblem why) {
        if(release) write_notice_release(name_, tag.name(), why, v, this);
        else write_notice_post(name_, tag.name(), why);
    };
    // (connected, not read yet: the PLC's lamp is on - the sign says "not read yet", not "no connection"; review of #474, Q3-6)
    if(link_.load() == 1) {                                    // connected, but the device was not read on this connection yet
        if(!read_since_start()) {                              // (the start: said once, without the sign - write_tag.cpp at_start)
            if(release) say(WriteProblem::NotReadYet);         // (... but not for the OFF of a held button)
            if(!startup_said_) {
                startup_said_ = true;
                HML_WARN("%s: '%s' (and what else is written before the device was read for the first time) is not sent: "
                         "values written at the start do not go to the device", type(), tag.name().c_str());
            }
            return false;
        }
        // a reconnect is a start: what the device holds now is read first (another station may have changed it)
        if(unread_said_ != e) {
            unread_said_ = e;
            HML_WARN("%s: '%s' (and what else is written before the device is read again) is not sent: the connection is back and "
                     "the device was not read on it yet", type(), tag.name().c_str());
        }
        say(WriteProblem::NotReadYet);
        return false;
    }
    if(offline_said_ != e) { offline_said_ = e; HML_WARN("%s: not connected: '%s' (and what else is written until it is back) is not sent", type(), tag.name().c_str()); }
    say(WriteProblem::NotConnected);
    return false;
}

void Driver::write_done(const Tag& tag, const Value& v, WriteResult r, const std::string& why)
{
    if(r == WriteResult::DoesNotFit) {
        // not sent - the driver's encode said no: what refuse_write says (the heartbeat's too), never "refused by the
        // device" (#452 BUG-3); the OFF of a held button keeps that sign ("does not fit") as every OFF not sent does
        bool release;
        { std::lock_guard<std::mutex> lock(releases_lock_); release = release_done(tag, &v); }
        refuse_write_as(tag.name(), why.empty() ? std::string("the value does not fit the address") : why, release ? &v : nullptr);
        return;
    }
    // (the heartbeat: said once, nothing to settle - heartbeat_done)
    if(heartbeat_done(tag, r == WriteResult::Sent, static_cast<int>(r == WriteResult::Refused ? WriteProblem::Refused : WriteProblem::NoAnswer))) return;
    bool release;
    { std::lock_guard<std::mutex> lock(releases_lock_); release = release_done(tag, &v); }
    if(r == WriteResult::Sent) { write_notice_settle(tag.name()); return; }
    // Refused, no answer: a tag the device reads never showed the value (Tag::command - #483); a widget the person moved
    // shows the tag again now, not at the next read (no answer: the connection is made again first). (const_cast: the
    // store's tags are never const objects.)
    const_cast<Tag&>(tag).show_again();
    if(release)
        HML_WARN("%s: '%s' = %s, the release of a held button, %s - it is not sent again; the screen says so until the tag is "
                 "written anew or read at that value (the device may still hold the ON)", type(), tag.name().c_str(), v.format().c_str(),
                 r == WriteResult::Refused ? "was refused by the device" : "got no answer");
    if(release) write_notice_release(name_, tag.name(), r == WriteResult::Refused ? WriteProblem::Refused : WriteProblem::NoAnswer, v, this);
    else write_notice_post(name_, tag.name(), r == WriteResult::Refused ? WriteProblem::Refused : WriteProblem::NoAnswer);
}

void Driver::write_dropped(const Tag& tag, const Value& v, bool queue_full, bool no_answer)
{
    if(&tag == beat_.tag) return;                              // (a lost beat: the next one goes when it can - heartbeat_tick)
    bool release;
    { std::lock_guard<std::mutex> lock(releases_lock_); release = release_done(tag, &v); }
    const_cast<Tag&>(tag).show_again();                        // (a widget the person moved shows the tag again)
    HML_WARN("%s: '%s' = %s%s was waiting to be sent when %s - not sent", type(), tag.name().c_str(), v.format().c_str(),
             release ? ", the release of a held button," : "", queue_full ? "too many writes were waiting" : no_answer ? "the device did not answer" : "the connection went");
    const WriteProblem why = queue_full ? WriteProblem::QueueFull : no_answer ? WriteProblem::NoAnswer : WriteProblem::NotConnected;
    if(release) write_notice_release(name_, tag.name(), why, v, this);
    else write_notice_post(name_, tag.name(), why);
}

// ---------------------------------------------------------------- the heartbeat (driver.hpp)

bool plc_driver_type(const std::string& type)
{
    // The drivers that talk to a device holding the values (a PLC, a controller, an OPC UA server they are clients of).
    // ONE list: the hand-written copies drifted - "ethernet_ip", the other name of "enip", was missing from one of them,
    // so a project that wrote it got another behaviour than one that wrote "enip" (review of #462).
    static const char* const types[] = { "modbus_tcp", "modbus_rtu", "modbus_ascii", "slmp", "fins", "s7", "enip", "ethernet_ip", "opcua_client" };
    for(const char* t : types) if(iequals(type, t)) return true;
    return false;
}

bool Driver::heartbeat_type(const std::string& type) { return plc_driver_type(type); }

std::string Driver::heartbeat_tag_problem(const Tag& tag, double* wrap)
{
    if(tag.type() == TagType::Bool) return "a bool tag cannot be a heartbeat (it counts 0, 1, 2 ...): make it an int tag";
    if(tag.type() == TagType::String) return "a string tag cannot be a heartbeat (it counts 0, 1, 2 ...): make it an int tag";
    double w = 32767, mn = 0, mx = 0;                     // (an int16 word of the PLC holds it)
    if(tag.limits(mn, mx)) {
        if(mn > 0 || mx < 1) return "its limits (" + number_text(mn) + " .. " + number_text(mx) + ") do not take 0 and 1: the heartbeat counts 0, 1, 2 ...";
        w = std::min(w, std::floor(mx));
    }
    if(wrap) *wrap = w;
    return "";
}

bool Driver::heartbeat_setup(const json& cfg)
{
    beat_.tag = nullptr;
    beat_.running = false;
    beat_.value = -1;
    beat_.refusals = 0;
    beat_.bit = false;
    const std::string name = jstr(cfg, "heartbeat_tag", "");
    if(name.empty() || !heartbeat_type(type())) return false;
    Tag* t = tags().find(name);
    double wrap = 32767;
    std::string why = !t ? std::string("there is no such tag") : heartbeat_tag_problem(*t, &wrap);
    if(why.empty() && !writes_tag(*t)) why = kHeartbeatNotWritten;
    if(why.empty() && writes_tag_as_bit(*t)) why = kHeartbeatBit;
    if(!why.empty()) {
        HML_ERROR("driver '%s' (%s): heartbeat_tag \"%s\": %s - the driver runs WITHOUT a heartbeat", name_.c_str(), type(), name.c_str(), why.c_str());
        return false;
    }
    beat_.tag = t;
    beat_.wrap = wrap;
    beat_.interval = static_cast<uint32_t>(driver_number(cfg, type(), "heartbeat_ms", 1000));
    HML_INFO("driver '%s' (%s): heartbeat '%s' every %u ms, 0 .. %s", name_.c_str(), type(), name.c_str(), static_cast<unsigned>(beat_.interval), number_text(wrap).c_str());
    return true;
}

void Driver::heartbeat_on_bit()
{
    if(!beat_.tag || beat_.bit.exchange(true)) return;
    HML_ERROR("%s: heartbeat_tag \"%s\": the PLC holds a BOOL there - %s; no beat is written any more", name_.c_str(), beat_.tag->name().c_str(), kHeartbeatBit);
    write_notice_post(name_, beat_.tag->name(), WriteProblem::DoesNotFit);
}

void Driver::heartbeat_tick(uint32_t now)
{
    if(!beat_.tag || beat_.bit.load()) return;
    if(!takes_writes()) {
        // (the connection went: the "No connection" badge and the driver's own lines say it - this is said once)
        if(beat_.running) {
            beat_.running = false;
            HML_WARN("%s: the heartbeat '%s' stops (not connected): the PLC sees it stand still until the connection is back and the "
                     "device was read on it", name_.c_str(), beat_.tag->name().c_str());
        }
        return;
    }
    if(!beat_.running) {
        beat_.running = true;
        beat_.next_at = now;                             // (the first beat at once)
    }
    if(static_cast<int32_t>(now - beat_.next_at) < 0) return;
    // A main loop that was held up does not catch up: one beat now, the next a whole interval later.
    beat_.next_at = now + beat_.interval;
    beat_.value = beat_.value < 0 || beat_.value >= beat_.wrap ? 0 : beat_.value + 1;
    beat_.tag->set_number(beat_.value, &beat_);
}

bool Driver::heartbeat_done(const Tag& tag, bool taken, int why) const
{
    if(&tag != beat_.tag) return false;
    if(taken) {
        if(beat_.refusals.exchange(0)) HML_INFO("%s: the device takes the heartbeat '%s' again", name_.c_str(), tag.name().c_str());
        return true;
    }
    if(beat_.refusals++ == 0) {
        const WriteProblem w = static_cast<WriteProblem>(why);
        HML_WARN("%s: the heartbeat '%s' %s: the PLC sees it stand still. It is written on at every beat and not said again until the device takes it",
                 name_.c_str(), tag.name().c_str(), w == WriteProblem::Refused ? "is refused by the device" : w == WriteProblem::NoAnswer ? "gets no answer" : "does not fit the address");
        write_notice_post(name_, tag.name(), w);
    }
    return true;
}

bool Driver::read_since_start() const
{
    const uint64_t from = started_from_.load();
    return from != 0 && tags().passes() >= from;
}

bool Driver::link_read() const { return link_.load() == 1 && armed_from_.load() != 0; }

bool Driver::takes_writes() const
{
    const uint64_t from = armed_from_.load();
    return link_.load() == 1 && from != 0 && tags().passes() >= from;
}

// ---------------------------------------------------------------- writes that did not arrive, for the screen

namespace {
std::mutex s_notice_lock;
std::vector<WriteNotice> s_notices;
}

namespace {
void notice_post(WriteNotice in)
{
    std::lock_guard<std::mutex> lock(s_notice_lock);
    const std::string tag = in.tag;
    const bool lasting = in.lasting;
    // The newest notice of a tag takes the place of the one before - but a lasting one (an OFF that did not arrive: the
    // PLC may still hold the ON) stays until a write of the tag is sent (write_notice_settle): a later notice of the same
    // tag (the button pressed again while the PLC is away) is shown beside it. A newer lasting one takes its place.
    s_notices.erase(std::remove_if(s_notices.begin(), s_notices.end(), [&](const WriteNotice& n) { return n.tag == tag && (lasting || !n.lasting); }),
                    s_notices.end());
    // At most 16: the oldest that is not lasting goes. Lasting ones are never pushed out - there is at most one per tag a
    // held button writes, so when all are lasting they are all kept.
    if(s_notices.size() >= 16) {
        auto oldest = std::find_if(s_notices.begin(), s_notices.end(), [](const WriteNotice& n) { return !n.lasting; });
        if(oldest != s_notices.end()) s_notices.erase(oldest);
    }
    in.at = millis();
    in.stamp = next_stamp();
    s_notices.push_back(std::move(in));
}
} // namespace

void write_notice_post(const std::string& driver, const std::string& tag, WriteProblem why, bool lasting)
{
    WriteNotice n{ driver, tag, why, 0, lasting };
    notice_post(std::move(n));
}

void write_notice_release(const std::string& driver, const std::string& tag, WriteProblem why, const Value& want, const Driver* by)
{
    WriteNotice n{ driver, tag, why, 0, true };
    n.want = want;
    n.by = by;
    notice_post(std::move(n));
}

void write_notice_settle(const std::string& tag)
{
    std::lock_guard<std::mutex> lock(s_notice_lock);
    s_notices.erase(std::remove_if(s_notices.begin(), s_notices.end(), [&](const WriteNotice& n) { return n.lasting && n.tag == tag; }), s_notices.end());
}

std::vector<WriteNotice> write_notices(uint32_t now, uint32_t max_age_ms)
{
    std::vector<WriteNotice> all;
    {
        std::lock_guard<std::mutex> lock(s_notice_lock);
        s_notices.erase(std::remove_if(s_notices.begin(), s_notices.end(), [&](const WriteNotice& n) { return !n.lasting && now - n.at > max_age_ms; }), s_notices.end());
        all = s_notices;
    }
    // The lasting sign of an OFF ends when its device was read at that value (WriteNotice) - asked without the lock (the
    // tags and the drivers have their own)
    std::vector<uint64_t> held;
    for(const WriteNotice& n : all) {
        if(!n.lasting || !n.want || !n.by) continue;
        const Driver* d = nullptr;
        for(const Driver* x : drivers().all()) if(x == n.by) d = x;      // (only while it runs: never a driver that is gone)
        const Tag* t = d ? tags().find(n.tag) : nullptr;
        if(!t || !d->link_read() || !t->device_read(*n.want, d, std::max(n.stamp, d->link_stamp()))) continue;
        held.push_back(n.stamp);
        HML_INFO("'%s': the device holds %s, the value of the release that was not sent - its \"Not sent\" sign goes", n.tag.c_str(), n.want->format().c_str());
    }
    if(held.empty()) return all;
    std::lock_guard<std::mutex> lock(s_notice_lock);
    s_notices.erase(std::remove_if(s_notices.begin(), s_notices.end(), [&](const WriteNotice& n) { return n.lasting && std::find(held.begin(), held.end(), n.stamp) != held.end(); }), s_notices.end());
    return s_notices;
}

void write_notices_prune(const std::function<bool(const std::string& tag)>& keep)
{
    std::vector<std::string> lasting;
    {
        std::lock_guard<std::mutex> lock(s_notice_lock);
        for(const WriteNotice& n : s_notices) if(n.lasting) lasting.push_back(n.tag);
    }
    std::vector<std::string> gone;
    for(const std::string& t : lasting) if(!keep(t)) gone.push_back(t);
    if(gone.empty()) return;
    for(const std::string& t : gone)
        HML_INFO("'%s': no held button or driver writes it any more - its lasting \"Not sent\" sign goes", t.c_str());
    std::lock_guard<std::mutex> lock(s_notice_lock);
    s_notices.erase(std::remove_if(s_notices.begin(), s_notices.end(), [&](const WriteNotice& n) { return n.lasting && std::find(gone.begin(), gone.end(), n.tag) != gone.end(); }), s_notices.end());
}

void write_notices_clear()
{
    std::lock_guard<std::mutex> lock(s_notice_lock);
    s_notices.clear();
}

const char* write_problem_text(WriteProblem why)
{
    switch(why) {
        case WriteProblem::Refused: return "refused by the device";
        case WriteProblem::NoAnswer: return "no answer";
        case WriteProblem::DoesNotFit: return "does not fit the address";
        case WriteProblem::NotAllowed: return "not in write_ranges";
        case WriteProblem::QueueFull: return "too many writes waiting";
        case WriteProblem::NotWritable: return "not writable";
        case WriteProblem::BadValue: return "invalid value";
        case WriteProblem::NotReadYet: return "not read yet";
        case WriteProblem::SourcesOld: return "made from values that are not current";
        default: return "no connection";
    }
}

static bool device_offline(const Tag& t, int depth)
{
    // (connected but not read on that connection yet: its values are the ones from before - as greyed as without one)
    const std::string name = t.device_driver();
    if(!name.empty())
        for(Driver* d : drivers().all())
            if(d->name() == name && (d->link_state() == 0 || (d->link_state() == 1 && !d->link_read()))) return true;
    // (a tag made from others - "from": as they are)
    if(depth < 8) for(const Tag* s : t.sources()) if(device_offline(*s, depth + 1)) return true;
    return false;
}
bool tag_device_offline(const Tag& t) { return device_offline(t, 0); }

std::string map_access(const json& row, const char* dflt, const char* driver, const std::string& tag)
{
    const json* a = row.is_object() ? jget(row, "access") : nullptr;
    if(!a || a->is_null()) return dflt;
    std::string v = a->is_string() ? a->get<std::string>() : json_text(*a);
    for(char& ch : v) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if(a->is_string() && (v == "ro" || v == "rw" || v == "wo")) return v;
    if(driver) HML_WARN("%s: tag '%s': unknown access %s: read only (access is ro, rw or wo)", driver, tag.c_str(), json_text(*a).c_str());
    return "ro";
}

DriverRegistry& drivers()
{
    static DriverRegistry registry;
    return registry;
}

} // namespace hml
