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
        { "modbus", "timeout_ms", { 10, 60000, true } },
        { "mqtt", "timeout_ms", { 200, 60000, true } },
        { "opcua_client", "timeout_ms", { 500, 60000, true } },
        { "", "timeout_ms", { 50, 60000, true } },
        { "", "port", { 1, 65535, true } },
        { "", "poll_ms", { 10, 3600000, true } },
        { "", "reconnect_ms", { 100, 30000, true } },
        { "", "publish_ms", { 50, 60000, true } },
        { "", "keepalive_s", { 5, 3600, true } },
        { "", "qos", { 0, 1, true } },
        { "modbus", "unit_id", { 0, 247, true } },
        { "modbus", "baud", { 50, 4000000, true } },
        { "modbus", "data_bits", { 7, 8, true } },
        { "modbus", "stop_bits", { 1, 2, true } },
        { "s7", "rack", { 0, 7, true } },
        { "s7", "slot", { 0, 31, true } },
        { "enip", "slot", { 0, 255, true } },
        { "ethernet_ip", "slot", { 0, 255, true } },
        { "slmp", "network", { 0, 255, true } },
        { "slmp", "pc", { 0, 255, true } },
        { "slmp", "io", { 0, 65535, true } },
        { "slmp", "station", { 0, 255, true } },
        { "fins", "dest_network", { 0, 255, true } },
        { "fins", "dest_node", { 0, 255, true } },
        { "fins", "dest_unit", { 0, 255, true } },
        { "fins", "node", { 0, 254, true } },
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
    const double use = std::string(key) == "port" || !std::isfinite(n) ? dflt : std::clamp(r->whole ? std::round(n) : n, r->min, r->max);
    HML_WARN("%s: %s %s is not %s%s: %s is used", type, key, json_text(*v).c_str(), r->whole ? "a whole number " : "", r->text().c_str(), number_text(use).c_str());
    return use;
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
    for(auto it = drivers_.rbegin(); it != drivers_.rend(); ++it) (*it)->stop();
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

void Driver::keep(Tag& tag, const Value& v, bool queued)
{
    std::lock_guard<std::mutex> lock(kept_lock_);
    // (sent again by send_kept: the same wish, its refusals count on; written anew: a new wish)
    for(Kept& k : kept_) if(k.tag == &tag) { k.value = v; k.queued = queued; k.retry_at = 0; if(!resending_) k.refused = 0; return; }
    kept_.push_back({ &tag, v, queued, 0, 0 });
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
    const bool must = resending_ || tags().delivering_must_arrive();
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
        }
        return true;
    }
    if(must) {
        keep(tag, v, false);
        HML_WARN("%s: not connected: '%s' = %s is kept and sent first when the connection is back", type(), tag.name().c_str(), v.format().c_str());
        return false;
    }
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
    bool kept = false;
    uint32_t refused = 0;                                      // (of a kept one: how often in a row, this time included)
    {
        std::lock_guard<std::mutex> lock(kept_lock_);
        for(auto k = kept_.begin(); k != kept_.end(); ++k) {
            if(k->tag != &tag || !k->queued) continue;
            if(v.is_string() != k->value.is_string() || (v.is_string() ? v.str != k->value.str : v.num != k->value.num)) continue;
            kept = true;
            refused = k->refused;
            if(r == WriteResult::Sent) { kept_.erase(k); break; }
            // no answer: again after a second. Refused: again, less and less often (driver.hpp)
            if(r == WriteResult::Refused) refused = ++k->refused;
            k->queued = false;
            k->retry_at = millis() + (r == WriteResult::Refused ? refused_pace_ms(refused) : 1000);
            if(k->retry_at == 0) k->retry_at = 1;
            break;
        }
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
    {
        std::lock_guard<std::mutex> lock(kept_lock_);
        for(Kept& k : kept_) {
            if(k.tag != &tag) continue;
            if(v.is_string() != k.value.is_string() || (v.is_string() ? v.str != k.value.str : v.num != k.value.num)) continue;
            k.queued = false;                                  // (not in the queue any more: sent when it can be)
            k.retry_at = 0;
            return;
        }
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
