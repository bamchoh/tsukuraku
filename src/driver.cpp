#include "driver.hpp"
#include <algorithm>
#include "tag.hpp"
#include "util.hpp"

namespace hml {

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

void DriverRegistry::stop_all()
{
    // What was just written - the OFF of a button that was held when the runtime is told to stop - goes out first: the
    // queues went with the drivers, and the PLC kept the ON (review 4, S3).
    if(!drivers_.empty() && !flush_writes(1000)) HML_WARN("drivers: writes were still waiting after 1 s; they are not sent");
    if(poll_timer_) { if(lv_is_initialized()) lv_timer_delete(poll_timer_); poll_timer_ = nullptr; }
    for(auto it = drivers_.rbegin(); it != drivers_.rend(); ++it) (*it)->stop();
    tags().unsubscribe_group(SubGroup::Driver);
    drivers_.clear();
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
    for(Kept& k : kept_) if(k.tag == &tag) { k.value = v; k.queued = queued; k.retry_at = 0; return; }
    kept_.push_back({ &tag, v, queued, 0 });
}

void Driver::send_kept(uint32_t now)
{
    std::vector<Kept> todo;
    {
        std::lock_guard<std::mutex> lock(kept_lock_);
        for(Kept& k : kept_) if(!k.queued && (k.retry_at == 0 || static_cast<int32_t>(now - k.retry_at) >= 0)) todo.push_back(k);
    }
    for(Kept& k : todo) {
        HML_INFO("%s: '%s' = %s, kept from when it could not be sent, is sent now, before anything else", type(), k.tag->name().c_str(), k.value.format().c_str());
        resending_ = true;
        requeue_write(*k.tag, k.value);
        resending_ = false;
    }
}

bool Driver::accept_write(Tag& tag, const Value& v)
{
    const bool must = resending_ || tags().delivering_must_arrive();
    const int link = link_.load();
    const uint64_t from = armed_from_.load();
    const bool up = link == 1 && from != 0 && tags().passes() >= from;
    if(up) {
        if(!resending_) send_kept(millis());                   // (those first)
        if(must) keep(tag, v, true);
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
    {
        std::lock_guard<std::mutex> lock(kept_lock_);
        for(auto k = kept_.begin(); k != kept_.end(); ++k) {
            if(k->tag != &tag || !k->queued) continue;
            if(v.is_string() != k->value.is_string() || (v.is_string() ? v.str != k->value.str : v.num != k->value.num)) continue;
            kept = true;
            if(r == WriteResult::NoAnswer) { k->queued = false; k->retry_at = millis() + 1000; if(k->retry_at == 0) k->retry_at = 1; }
            else kept_.erase(k);                               // (sent - or refused: asking again changes nothing)
            break;
        }
    }
    if(r == WriteResult::Refused) write_notice_post(name_, tag.name(), WriteProblem::Refused);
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

void Driver::poll_writes(uint32_t now)
{
    const uint64_t from = armed_from_.load();
    if(link_.load() != 1 || from == 0 || tags().passes() < from) return;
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
    for(const Kept& k : kept_) if(!k.queued || link_.load() != 1) out.push_back(k.tag->name());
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
