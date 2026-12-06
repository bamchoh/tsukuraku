#include "driver.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include "tag.hpp"
#include "util.hpp"

namespace hml {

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

std::string driver_address_problem(const json& cfg, const std::string& type)
{
    if(!cfg.is_object()) return "";
    auto wrong = [](const json& v, const DriverNumberRange& r, const std::string& key) {
        if(v.is_number() && r.has(v.get<double>())) return std::string();
        return key + " " + json_text(v) + " is not " + (r.whole ? "a whole number " : "") + r.text();
    };
    for(auto k = cfg.begin(); k != cfg.end(); ++k) {
        const DriverNumberRange* r = driver_number_range(type, k.key());
        if(!r || !r->address) continue;
        if(const std::string w = wrong(k.value(), *r, k.key()); !w.empty()) return w;
    }
    // Modbus: a row of the map may name its own unit
    if(const DriverNumberRange* r = driver_number_range(type, "unit_id"))
        if(const json* map = jget(cfg, "map"); map && map->is_array())
            for(size_t i = 0; i < map->size(); i++)
                if(const json* u = (*map)[i].is_object() ? jget((*map)[i], "unit_id") : nullptr)
                    if(const std::string w = wrong(*u, *r, "map[" + std::to_string(i) + "]: unit_id"); !w.empty()) return w;
    return "";
}

// ---- the word order of the 32-bit rows (driver.hpp)
std::string driver_old_swap_words(const json& cfg)
{
    if(!jbool(cfg, "swap_words", false)) return "";
    return "\"swap_words\" among the settings of the driver is not used, and never was (it counts in a row of the map only): the 32-bit rows are "
           "read and written as before. If every 32-bit value of this device has the other word order, write \"default_swap_words\": true "
           "instead (the designer: one click in the settings of the driver); if not, take \"swap_words\" out";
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
        if(const std::string why = driver_address_problem(cfg, *type); !why.empty()) {
            HML_ERROR("driver '%s' (%s): %s - the driver is NOT started (a number made to fit would be another device's); shown as a lost connection",
                      d->name().c_str(), d->type(), why.c_str());
            d->park();
            if(auto st = jstr_opt(cfg, "status_tag"); st && !st->empty()) if(Tag* t = tags().find(*st)) t->set_number(0, nullptr);
            drivers_.push_back(std::move(d));
            continue;
        }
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
            if(!f.second(cfg)) HML_WARN("driver '%s' cannot be used with these settings", jstr(cfg, "name", *type).c_str());
            break;
        }
    }
    tags().unsubscribe_group(SubGroup::Driver);           // (what the drivers subscribed to is gone with them)
}

void DriverRegistry::poll(uint32_t now)
{
    for(auto& d : drivers_) d->poll_writes(now);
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
        // what was in the queue is gone with the connection: the kept ones wait for it again
        std::lock_guard<std::mutex> lock(kept_lock_);
        for(Kept& k : kept_) { k.queued = false; k.retry_at = 0; }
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
    for(Kept& k : kept_) if(k.tag == &tag) { k.value = v; k.queued = queued; k.retry_at = 0; if(!resending_) { k.refused = 0; k.armed = false; } return; }
    kept_.push_back({ &tag, v, queued, 0, 0 });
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
}

void Driver::send_kept(uint32_t now)
{
    std::vector<Kept> todo;
    {
        std::lock_guard<std::mutex> lock(kept_lock_);
        for(Kept& k : kept_) if(!k.queued && (k.retry_at == 0 || static_cast<int32_t>(now - k.retry_at) >= 0)) todo.push_back(k);
    }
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
    bool kept = false, no_press = false;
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
        if(!kept && !no_press && r != WriteResult::NoAnswer) set_untaken(tag, r == WriteResult::Refused);
        else if(kept && r == WriteResult::Sent) set_untaken(tag, false);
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
