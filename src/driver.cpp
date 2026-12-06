#include "driver.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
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
        { "", "qos", { 0, 1, true } },
        { "modbus", "baud", { 50, 4000000, true } },
        { "modbus", "data_bits", { 7, 8, true } },
        { "modbus", "stop_bits", { 1, 2, true } },
        // addresses
        { "", "port", { 1, 65535, true, true } },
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
        if(what) *what = { key, json_text(v), r.text() };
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

namespace {
// Two rows of a map name the same address: they are alike in everything but "tag" and "access" - area, address, bit,
// unit, and also type, scale and offset, so that the value read is the value written as the tag holds it. (Texts
// alike but for case and the spaces around them.) Rows written differently that mean the same place count as two:
// the release is then sent as for a row that is never read - as 0.9.1 did - never judged by another address.
bool same_address(const json& a, const json& b)
{
    auto text = [](const json& v) { std::string s = v.get<std::string>(); s.erase(0, s.find_first_not_of(" \t\r\n")); s.erase(s.find_last_not_of(" \t\r\n") + 1); return s; };
    auto alike = [&](const json& x, const json& y) { return x.is_string() && y.is_string() ? iequals(text(x), text(y)) : x == y; };
    auto covered = [&](const json& from, const json& in) {
        for(auto it = from.begin(); it != from.end(); ++it) {
            if(it.key() == "tag" || it.key() == "access") continue;
            const auto o = in.find(it.key());
            if(o == in.end() || !alike(it.value(), *o)) return false;
        }
        return true;
    };
    return covered(a, b) && covered(b, a);
}
}

// The tags of a driver's map whose kept release cannot be looked at, of a PLC driver that does not read a row "access":
// "wo" (the ones with "write_ranges"; opcua_client reads every row): every tag but those whose rows in the map all name
// one address, read by at least one of them. A tag that is never read (only "wo" rows) is one; so is a tag that is also
// read at another address than the one it is written to - the usual command coil + feedback input, with the command row
// "wo" or "rw": the tag's value may come from the feedback, which says what the machine does, not what the command
// holds (the PLC stopped the drive when the link dropped, the command coil is still ON), and a release judged "there
// already" by it was never sent (review 5, Y10).
static std::vector<const Tag*> write_only_tags(const json& cfg, const std::string& type)
{
    std::vector<const Tag*> wo, seen;
    const json* map = jget(cfg, "map");
    if(!write_range_kind(type) || !map || !map->is_array()) return wo;
    for(const json& row : *map) {
        if(!row.is_object()) continue;
        const Tag* t = tags().find(jstr(row, "tag", ""));
        if(!t || std::find(seen.begin(), seen.end(), t) != seen.end()) continue;
        seen.push_back(t);
        bool read = false, one = true;
        for(const json& r : *map) {
            if(!r.is_object() || tags().find(jstr(r, "tag", "")) != t) continue;
            if(!iequals(jstr(r, "access", ""), "wo")) read = true;
            if(!same_address(row, r)) one = false;
        }
        if(!read || !one) wo.push_back(t);
    }
    return wo;
}

int DriverRegistry::load(const json* array)
{
    if(!array || !array->is_array()) return 0;
    int started = 0;
    for(const json& cfg : *array) {
        auto type = jstr_opt(cfg, "type");
        if(!type) { HML_WARN("driver without \"type\" skipped"); continue; }
        if(!jbool(cfg, "enabled", true)) { HML_INFO("driver '%s' disabled", type->c_str()); continue; }

        const DriverFactory* factory = nullptr;
        for(const auto& f : factories_) {
            if(iequals(f.first, *type)) { factory = &f.second; break; }
        }
        if(!factory) { HML_WARN("unknown driver type '%s'", type->c_str()); continue; }

        std::unique_ptr<Driver> d = (*factory)(cfg);
        if(!d) { HML_WARN("driver '%s' failed to initialise", type->c_str()); continue; }
        d->set_name(jstr(cfg, "name", *type));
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
            drivers_.push_back(std::move(d));
            continue;
        }
        d->set_write_only(write_only_tags(cfg, *type));
        d->heartbeat_setup(cfg);
        if(!d->start()) { HML_WARN("driver '%s' failed to start", d->name().c_str()); continue; }
        HML_INFO("driver '%s' (%s) started", d->name().c_str(), d->type());
        drivers_.push_back(std::move(d));
        started++;
    }
    if(started && !poll_timer_ && lv_is_initialized())
        poll_timer_ = lv_timer_create([](lv_timer_t* t) { static_cast<DriverRegistry*>(lv_timer_get_user_data(t))->poll(millis()); }, 20, this);
    return started;
}

void DriverRegistry::check(const json* array)
{
    if(!array || !array->is_array()) return;
    for(const json& cfg : *array) {
        auto type = jstr_opt(cfg, "type");
        if(!type || iequals(*type, "sim") || !jbool(cfg, "enabled", true)) continue;
        for(const auto& f : factories_) {
            if(!iequals(f.first, *type)) continue;
            std::unique_ptr<Driver> d = f.second(cfg);
            if(!d) HML_WARN("driver '%s' cannot be used with these settings", jstr(cfg, "name", *type).c_str());
            // the heartbeat's tag must be one this driver writes (the rest of it check_drivers.cpp says, with the place)
            else if(const std::string hb = jstr(cfg, "heartbeat_tag", ""); !hb.empty() && Driver::heartbeat_type(*type))
                if(const Tag* t = tags().find(hb); t && Driver::heartbeat_tag_problem(*t).empty() && (!d->writes_tag(*t) || d->writes_tag_as_bit(*t)))
                    HML_WARN("driver '%s' (%s): heartbeat_tag \"%s\": %s - the driver runs WITHOUT a heartbeat", jstr(cfg, "name", *type).c_str(), type->c_str(), hb.c_str(),
                             d->writes_tag(*t) ? kHeartbeatBit : kHeartbeatNotWritten);
            break;
        }
    }
    tags().unsubscribe_group(SubGroup::Driver);           // (what the drivers subscribed to is gone with them)
}

void DriverRegistry::poll(uint32_t now)
{
    for(auto& d : drivers_) {
        d->poll_writes(now);
        d->heartbeat_tick(now);                                // (the main loop counts it: driver.hpp)
    }
}

bool DriverRegistry::flush_writes(uint32_t ms)
{
    const uint32_t t0 = millis();
    for(;;) {
        bool waiting = false;
        for(auto& d : drivers_) {
            if(d->link_state() != 1) continue;               // (nothing goes out there)
            d->poll_writes(millis());
            if(d->writes_waiting()) waiting = true;
        }
        if(!waiting) return true;
        if(millis() - t0 >= ms) return false;
        sleep_ms(2);
    }
}

void DriverRegistry::stop_all(bool hand_over)
{
    // What was just written - the OFF of a button that was held when the runtime is told to stop - goes out first: the
    // queues went with the drivers, and the PLC kept the ON (review 4, S3).
    if(!drivers_.empty() && !flush_writes(1000)) HML_WARN("drivers: writes were still waiting after 1 s; they are not sent");
    if(poll_timer_) { if(lv_is_initialized()) lv_timer_delete(poll_timer_); poll_timer_ = nullptr; }
    for(auto it = drivers_.rbegin(); it != drivers_.rend(); ++it) if(!(*it)->parked()) (*it)->stop();
    // a release that did not go out (its PLC is away, or refuses it): for the driver that comes next - or said
    if(!hand_over) handed_.clear();
    for(auto& d : drivers_) {
        for(auto& k : d->take_kept()) {
            if(hand_over) handed_.push_back(std::move(k));
            else HML_WARN("%s: '%s' = %s, the release of a held button, was still waiting to be sent when the driver stopped - not sent",
                          d->name().c_str(), k.first.c_str(), k.second.format().c_str());
        }
    }
    tags().unsubscribe_group(SubGroup::Driver);
    drivers_.clear();
}

size_t DriverRegistry::adopt_kept()
{
    size_t n = 0;
    for(auto& [name, value] : handed_) {
        Tag* t = tags().find(name);
        Driver* to = nullptr;
        if(t && !t->device_driver().empty())
            for(auto& d : drivers_) if(d->name() == t->device_driver()) { to = d.get(); break; }
        if(!to) {
            HML_WARN("drivers: '%s' = %s, the release of a held button, was waiting to be sent: no driver has that tag any more - not sent",
                     name.c_str(), value.format().c_str());
            write_notice_post(t ? t->device_driver() : "", name, WriteProblem::NotConnected);
            continue;
        }
        HML_INFO("%s: '%s' = %s, the release of a held button that was waiting to be sent, is taken over by the driver started now",
                 to->name().c_str(), name.c_str(), value.format().c_str());
        to->adopt_kept(*t, value);
        n++;
    }
    handed_.clear();
    return n;
}

std::vector<Driver*> DriverRegistry::all() const
{
    std::vector<Driver*> out;
    for(const auto& d : drivers_) out.push_back(d.get());
    return out;
}

// ---------------------------------------------------------------- addresses without a tag

uint64_t Driver::device_post(const DeviceRequest& r)
{
    std::lock_guard<std::mutex> lock(device_lock_);
    if(device_in_.size() >= 16) return 0;
    device_in_.emplace_back(++device_id_, r);
    return device_id_;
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
    if(beat_.tag && beat_.tag->name() == tag) { heartbeat_done(*beat_.tag, false, static_cast<int>(WriteProblem::DoesNotFit)); return true; }
    HML_WARN("%s: writing '%s': %s - not written", type(), tag.c_str(), why.c_str());
    write_notice_post(name_, tag, WriteProblem::DoesNotFit);
    if(const Tag* t = tags().find(tag)) { std::lock_guard<std::mutex> lock(kept_lock_); set_untaken(*t, true); }
    return true;
}

// ---------------------------------------------------------------- writes

void Driver::link_set(bool on)
{
    if(link_.exchange(on ? 1 : 0) != 1 && on) {
        link_epoch_++;
        if(!link_polls_cyclically()) arm();
    }
    if(!on) {
        // what was in the queue is gone with the connection: the kept ones wait for it again - and for a read of the
        // device after it is back (wait_for_read)
        std::lock_guard<std::mutex> lock(kept_lock_);
        for(Kept& k : kept_) { k.queued = false; k.retry_at = 0; if(!k.refused) wait_for_read(k); }
    }
    else {
        std::lock_guard<std::mutex> lock(kept_lock_);
        for(Kept& k : kept_) if(k.recheck) k.polls0 = link_polls_.load();
    }
}

void Driver::link_polled()
{
    if(link_polls_++ == 0) arm();
}

// The driver's thread: the device was read completely for the first time. Writes are taken from the next pass of the
// main loop - and never in its first two passes: what a start script, --set or a schedule that catches up wrote before
// the device was read is not sent, whether the PLC answered quickly or not (it was sent sometimes; review 4, S10).
void Driver::arm()
{
    if(armed_from_.load() != 0) return;
    const uint64_t p = tags().passes();
    armed_from_ = p + 1 < 3 ? 3 : p + 1;
}

bool Driver::untaken(const Tag& tag) const
{
    return std::find(untaken_.begin(), untaken_.end(), &tag) != untaken_.end();
}

void Driver::set_untaken(const Tag& tag, bool on) const
{
    const auto it = std::find(untaken_.begin(), untaken_.end(), &tag);
    if(on && it == untaken_.end()) untaken_.push_back(&tag);
    else if(!on && it != untaken_.end()) untaken_.erase(it);
}

void Driver::keep(Tag& tag, const Value& v, bool queued)
{
    std::lock_guard<std::mutex> lock(kept_lock_);
    // (sent again by send_kept: the same wish, its refusals count on; written anew: a new wish)
    for(Kept& k : kept_)
        if(k.tag == &tag) {
            k.value = v; k.queued = queued; k.retry_at = 0;
            if(!resending_) { k.refused = 0; k.armed = false; }
            if(queued) k.recheck = false;
            else wait_for_read(k);
            return;
        }
    kept_.push_back({ &tag, v, queued, 0, 0 });
    if(!queued) wait_for_read(kept_.back());
}

// A release kept while the connection is away is not sent blind when it is back: the device is read once first, and
// if it holds the release's value by then (the PLC program reset the bit, another station did - while this HMI could
// not see it), the release is over: sent, the stale OFF landed on what somebody did after it (review 5, Z6). Not for a
// row that is never read ("access": "wo") nor for a driver that does not read in rounds (opcua_client gets changes
// sent): those are sent at once, as in 0.9.1.
void Driver::wait_for_read(Kept& k)
{
    k.recheck = link_polls_cyclically() && reads_back(*k.tag);
    if(!k.recheck) return;
    Value seen;
    k.reports0 = k.tag->device_report(seen);
    k.polls0 = link_polls_.load();
}

namespace {
// what the device reports is what the release wants (as the tag holds both; a float32 of the PLC is not the double)
bool same_value(const Value& a, const Value& b)
{
    if(a.is_string() != b.is_string()) return false;
    if(a.is_string()) return a.str == b.str;
    return std::fabs(a.num - b.num) <= 1e-6 * std::max({ 1.0, std::fabs(a.num), std::fabs(b.num) });
}
}

// UI thread, every pass: a refused release whose wish the device fulfils by now is over (driver.hpp: write_done).
void Driver::end_fulfilled(uint32_t now)
{
    struct Done { std::string tag; Value value; uint32_t refused; };
    std::vector<Done> done;
    {
        std::lock_guard<std::mutex> lock(kept_lock_);
        const bool rounds = link_polls_cyclically();
        const uint64_t polls = link_polls_.load();
        for(auto k = kept_.begin(); k != kept_.end();) {
            // (one that is on the wire now: its answer first - taken away here, the answer were an ordinary write's)
            if(!k->refused || k->queued) { ++k; continue; }
            Value seen;
            const uint64_t n = k->tag->device_report(seen);
            bool judge = false;
            if(!k->armed) {
                if(rounds ? polls >= k->polls0 + 1 : static_cast<int32_t>(now - k->refused_at) >= static_cast<int32_t>(report_lag_ms())) {
                    k->armed = true;
                    judge = !rounds && n != k->reports0;        // (rounds: the reports from here on were read after the refusal)
                    k->reports0 = n;
                }
            }
            else if(n != k->reports0) { judge = true; k->reports0 = n; }
            if(judge && same_value(seen, k->value)) {
                done.push_back({ k->tag->name(), k->value, k->refused });
                k = kept_.erase(k);
                continue;
            }
            ++k;
        }
    }
    for(const Done& d : done)
        HML_WARN("%s: '%s' = %s, the release of a held button that the device refused (%u time(s)): the device holds that value now "
                 "(read back) - the release is over and not asked again; what changes the value from here on is not undone",
                 type(), d.tag.c_str(), d.value.format().c_str(), static_cast<unsigned>(d.refused));
}

std::vector<std::pair<std::string, Value>> Driver::take_kept()
{
    std::vector<std::pair<std::string, Value>> out;
    std::lock_guard<std::mutex> lock(kept_lock_);
    for(const Kept& k : kept_) out.emplace_back(k.tag->name(), k.value);
    kept_.clear();
    return out;
}

void Driver::adopt_kept(Tag& tag, const Value& v)
{
    std::lock_guard<std::mutex> lock(kept_lock_);
    for(Kept& k : kept_) if(k.tag == &tag) return;              // (a newer one is there already)
    kept_.push_back({ &tag, v, false, 0, 0 });
    wait_for_read(kept_.back());
}

void Driver::send_kept(uint32_t now)
{
    std::vector<Kept> todo, over;
    {
        std::lock_guard<std::mutex> lock(kept_lock_);
        const uint64_t polls = link_polls_.load();
        for(auto k = kept_.begin(); k != kept_.end();) {
            if(k->queued || (k->retry_at != 0 && static_cast<int32_t>(now - k->retry_at) < 0)) { ++k; continue; }
            if(k->recheck) {
                // (wait_for_read) a round of reading that ended after the connection came back
                if(polls < k->polls0 + 1) { ++k; continue; }
                k->recheck = false;
                Value seen;
                if(k->tag->device_report(seen) != k->reports0 && same_value(seen, k->value)) { over.push_back(*k); k = kept_.erase(k); continue; }
            }
            todo.push_back(*k);
            ++k;
        }
    }
    for(const Kept& k : over)
        HML_WARN("%s: '%s' = %s, the release of a held button kept while the connection was away, is not sent: the device was read when it was "
                 "back and holds that value already - what changes it from here on is not undone", type(), k.tag->name().c_str(), k.value.format().c_str());
    for(Kept& k : todo) {
        // (not a line for every time a refused one is asked again)
        if(!k.refused) HML_INFO("%s: '%s' = %s, kept from when it could not be sent, is sent now, before anything else", type(), k.tag->name().c_str(), k.value.format().c_str());
        resending_ = true;
        requeue_write(*k.tag, k.value);
        resending_ = false;
        // The driver did not take it (accept_write was not reached: the tag is not this driver's any more - an Apply
        // changed its map): it would be offered again on every pass of the main loop, for ever.
        bool gone = false;
        {
            std::lock_guard<std::mutex> lock(kept_lock_);
            for(auto it = kept_.begin(); it != kept_.end(); ++it) {
                if(it->tag != k.tag || it->queued) continue;
                kept_.erase(it);
                gone = true;
                break;
            }
        }
        if(gone) {
            HML_WARN("%s: '%s' = %s, the release of a held button that was waiting to be sent, is not this driver's to write - not sent", type(), k.tag->name().c_str(), k.value.format().c_str());
            write_notice_post(name_, k.tag->name(), WriteProblem::NotConnected);
        }
    }
}

bool Driver::accept_write(Tag& tag, const Value& v)
{
    bool must = resending_ || tags().delivering_must_arrive();
    if(must && !resending_) {
        // the release of a press that the device did not take: there is no ON of this HMI to take back (driver.hpp)
        std::lock_guard<std::mutex> lock(kept_lock_);
        if(untaken(tag)) {
            must = false;
            HML_INFO("%s: '%s' = %s is the release of a press that the device did not take: it is written as any other value and not kept",
                     type(), tag.name().c_str(), v.format().c_str());
        }
    }
    const int link = link_.load();
    const bool up = takes_writes();
    if(up) {
        if(!resending_) send_kept(millis());                   // (those first)
        if(must) keep(tag, v, true);
        else {
            // a newer wish for the tag goes out: the release kept for it (refused, waiting to be asked again) is not
            // the newest any more - asked again later, it took the new value back
            std::lock_guard<std::mutex> lock(kept_lock_);
            kept_.erase(std::remove_if(kept_.begin(), kept_.end(), [&](const Kept& k) { return k.tag == &tag; }), kept_.end());
            set_untaken(tag, false);                           // (what becomes of this one is open)
        }
        return true;
    }
    if(must) {
        keep(tag, v, false);
        HML_WARN("%s: not connected: '%s' = %s is kept and sent first when the connection is back", type(), tag.name().c_str(), v.format().c_str());
        return false;
    }
    { std::lock_guard<std::mutex> lock(kept_lock_); set_untaken(tag, true); }
    if(link == 1) {                                            // connected, but the device was not read yet: the start
        if(!startup_said_) {
            startup_said_ = true;
            HML_WARN("%s: '%s' (and what else is written before the device was read for the first time) is not sent: "
                     "values written at the start do not go to the device", type(), tag.name().c_str());
        }
        return false;
    }
    const uint64_t e = link_epoch_.load();
    if(offline_said_ != e) { offline_said_ = e; HML_WARN("%s: not connected: '%s' (and what else is written until it is back) is not sent", type(), tag.name().c_str()); }
    write_notice_post(name_, tag.name(), WriteProblem::NotConnected);
    return false;
}

void Driver::write_done(const Tag& tag, const Value& v, WriteResult r)
{
    // (the heartbeat: said once, nothing kept - heartbeat_done)
    if(heartbeat_done(tag, r == WriteResult::Sent, static_cast<int>(r == WriteResult::Refused ? WriteProblem::Refused : WriteProblem::NoAnswer))) return;
    bool kept = false, no_press = false, unread = false;
    uint32_t refused = 0;                                      // (of a kept one: how often in a row, this time included)
    {
        std::lock_guard<std::mutex> lock(kept_lock_);
        for(auto k = kept_.begin(); k != kept_.end(); ++k) {
            if(k->tag != &tag || !k->queued) continue;
            if(v.is_string() != k->value.is_string() || (v.is_string() ? v.str != k->value.str : v.num != k->value.num)) continue;
            kept = true;
            refused = k->refused;
            if(r == WriteResult::Sent) { kept_.erase(k); break; }
            // refused, and so was the press before it (its answer came after the release was taken): nothing to take back
            if(r == WriteResult::Refused && untaken(tag)) { kept_.erase(k); kept = false; no_press = true; break; }
            // refused, and the address is not read back ("wo", or the tag is also read elsewhere): whether the device holds it by now cannot be seen - asked again, it
            // switched off what another station switched on meanwhile (review 5, Z5). Not kept, as 0.9.1 did not
            if(r == WriteResult::Refused && !reads_back(tag)) { kept_.erase(k); kept = false; unread = true; break; }
            // no answer: again after a second. Refused: again, less and less often (driver.hpp)
            if(r == WriteResult::Refused) {
                refused = ++k->refused;
                if(refused == 1) {                              // from here on the reports of the device are looked at (end_fulfilled)
                    Value seen;
                    k->armed = false;
                    k->polls0 = link_polls_.load();
                    k->reports0 = tag.device_report(seen);
                    k->refused_at = millis();
                }
            }
            k->queued = false;
            k->retry_at = millis() + (r == WriteResult::Refused ? refused_pace_ms(refused) : 1000);
            if(k->retry_at == 0) k->retry_at = 1;
            break;
        }
        // the newest ordinary write of the tag: did the device get it? (no answer: it may have)
        if(!kept && !no_press && !unread && r != WriteResult::NoAnswer) set_untaken(tag, r == WriteResult::Refused);
        else if(kept && r == WriteResult::Sent) set_untaken(tag, false);
    }
    if(unread) {
        HML_WARN("%s: the device refused '%s' = %s, the release of a held button. The address it is written to is not read back (a row \"access\": \"wo\", "
                 "or the tag is also read at another address): whether the device holds that value by now cannot be seen, and asked again it could undo what another station did - it is not asked again",
                 type(), tag.name().c_str(), v.format().c_str());
        write_notice_post(name_, tag.name(), WriteProblem::Refused);
        return;
    }
    if(no_press) {
        HML_WARN("%s: the device refused '%s' = %s, the release of a held button, and it had refused the press too: there is nothing to "
                 "take back - not kept", type(), tag.name().c_str(), v.format().c_str());
        write_notice_post(name_, tag.name(), WriteProblem::Refused);
        return;
    }
    if(kept && r == WriteResult::Refused) {
        if(refused == 1)
            HML_WARN("%s: the device refused '%s' = %s, the release of a held button: it is kept and asked again (after 1 s, then less often) "
                     "until the device takes it or the tag is written anew", type(), tag.name().c_str(), v.format().c_str());
        else if(refused == 6)
            HML_WARN("%s: the device still refuses '%s' = %s (%u times: does the address exist, may it be written?) - it is asked every 30 s "
                     "from now on, and not said again", type(), tag.name().c_str(), v.format().c_str(), static_cast<unsigned>(refused));
    }
    else if(kept && r == WriteResult::Sent && refused)
        HML_WARN("%s: the device took '%s' = %s now, after it had refused it %u time(s)", type(), tag.name().c_str(), v.format().c_str(), static_cast<unsigned>(refused));
    else if(r == WriteResult::Refused) write_notice_post(name_, tag.name(), WriteProblem::Refused);
    else if(r == WriteResult::NoAnswer && !kept) write_notice_post(name_, tag.name(), WriteProblem::NoAnswer);
}

void Driver::write_dropped(const Tag& tag, const Value& v, bool queue_full)
{
    if(&tag == beat_.tag) return;                              // (a lost beat: the next one goes when it can - heartbeat_tick)
    bool no_press = false;
    {
        std::lock_guard<std::mutex> lock(kept_lock_);
        for(auto k = kept_.begin(); k != kept_.end(); ++k) {
            if(k->tag != &tag) continue;
            if(v.is_string() != k->value.is_string() || (v.is_string() ? v.str != k->value.str : v.num != k->value.num)) continue;
            // (its press was dropped with it, or refused: the device has no ON of ours)
            if(untaken(tag)) { kept_.erase(k); no_press = true; break; }
            k->queued = false;                                 // (not in the queue any more: sent when it can be)
            k->retry_at = 0;
            return;
        }
        if(!no_press) set_untaken(tag, true);
    }
    if(no_press) {
        HML_WARN("%s: '%s' = %s, the release of a held button, was waiting to be sent when %s, and its press did not reach the device "
                 "either: there is nothing to take back - not kept", type(), tag.name().c_str(), v.format().c_str(),
                 queue_full ? "too many writes were waiting" : "the connection went");
        return;
    }
    HML_WARN("%s: '%s' = %s was waiting to be sent when %s - not sent", type(), tag.name().c_str(), v.format().c_str(),
             queue_full ? "too many writes were waiting" : "the connection went");
    write_notice_post(name_, tag.name(), queue_full ? WriteProblem::QueueFull : WriteProblem::NotConnected);
}

// ---------------------------------------------------------------- the heartbeat (driver.hpp)

bool Driver::heartbeat_type(const std::string& type)
{
    static const char* const types[] = { "modbus_tcp", "modbus_rtu", "modbus_ascii", "slmp", "fins", "s7", "enip", "ethernet_ip", "opcua_client" };
    for(const char* t : types) if(iequals(type, t)) return true;
    return false;
}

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
            HML_WARN("%s: the heartbeat '%s' stops (not connected): the PLC sees it stand still until the connection is back", name_.c_str(), beat_.tag->name().c_str());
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

bool Driver::takes_writes() const
{
    const uint64_t from = armed_from_.load();
    return link_.load() == 1 && from != 0 && tags().passes() >= from;
}

void Driver::poll_writes(uint32_t now)
{
    if(!takes_writes()) return;
    end_fulfilled(now);
    send_kept(now);
    // a kept write that is neither in the queue nor on the wire any more (the driver did not take it: a value that does
    // not fit): it is not waiting for anything
    if(!writes_waiting()) {
        std::lock_guard<std::mutex> lock(kept_lock_);
        kept_.erase(std::remove_if(kept_.begin(), kept_.end(), [](const Kept& k) { return k.queued; }), kept_.end());
    }
}

std::vector<std::string> Driver::kept_writes()
{
    std::vector<std::string> out;
    std::lock_guard<std::mutex> lock(kept_lock_);
    for(const Kept& k : kept_) if(!k.queued || link_.load() != 1 || k.refused) out.push_back(k.tag->name());
    return out;
}

std::vector<std::string> Driver::kept_refused()
{
    std::vector<std::string> out;
    std::lock_guard<std::mutex> lock(kept_lock_);
    for(const Kept& k : kept_) if(k.refused) out.push_back(k.tag->name());
    return out;
}

// ---------------------------------------------------------------- writes that did not arrive, for the screen

namespace {
std::mutex s_notice_lock;
std::vector<WriteNotice> s_notices;
}

void write_notice_post(const std::string& driver, const std::string& tag, WriteProblem why)
{
    std::lock_guard<std::mutex> lock(s_notice_lock);
    s_notices.erase(std::remove_if(s_notices.begin(), s_notices.end(), [&](const WriteNotice& n) { return n.tag == tag; }), s_notices.end());
    if(s_notices.size() >= 16) s_notices.erase(s_notices.begin());
    s_notices.push_back({ driver, tag, why, millis() });
}

std::vector<WriteNotice> write_notices(uint32_t now, uint32_t max_age_ms)
{
    std::lock_guard<std::mutex> lock(s_notice_lock);
    s_notices.erase(std::remove_if(s_notices.begin(), s_notices.end(), [&](const WriteNotice& n) { return now - n.at > max_age_ms; }), s_notices.end());
    return s_notices;
}

void write_notices_clear()
{
    std::lock_guard<std::mutex> lock(s_notice_lock);
    s_notices.clear();
}

bool tag_device_offline(const Tag& t)
{
    const std::string& name = t.device_driver();
    if(name.empty()) return false;
    for(Driver* d : drivers().all()) if(d->name() == name) return d->link_state() == 0;
    return false;
}

DriverRegistry& drivers()
{
    static DriverRegistry registry;
    return registry;
}

} // namespace hml
