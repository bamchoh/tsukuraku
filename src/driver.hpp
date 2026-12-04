// Data drivers: pluggable sources/sinks that move values between the tag store and
// the outside world (PLC, simulation, ...). Each driver is created from one object of
// the project's "drivers" array, keyed by its "type".
#pragma once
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
#include "util.hpp"

namespace hml {

class Driver {
public:
    virtual ~Driver() = default;
    virtual const char* type() const = 0;
    virtual bool start() = 0;    // UI thread, LVGL is initialised
    virtual void stop() = 0;     // UI thread, LVGL still alive

    const std::string& name() const { return name_; }
    void set_name(std::string n) { name_ = std::move(n); }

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

protected:
    void link_set(bool on) { if(link_.exchange(on ? 1 : 0) != 1 && on) link_epoch_++; }      // any thread
    // A write made while there is no connection is not kept for later: it went out when the link came
    // back - a button press 13 s late, setpoints from minutes ago, in order. (The OPC UA client and the
    // transfers did so already.) The value comes back from the device at the next read. True: drop it;
    // said once for each time the connection is away.
    // A value for a PLC word that does not fit its type ("u16", "s16", "u32", "s32", "float"; anything else: no check):
    // why, or "". A u16 written 70000 went out as 4464, an s16 40000 came back -25536 - without a word.
    static std::string raw_range_problem(const char* type, double raw)
    {
        const std::string t = type;
        if(!std::isfinite(raw)) return "not a finite number";
        auto out = [&](double lo, double hi) { return raw < lo - 0.5 || raw > hi + 0.5 ? vformat("%g does not fit %s (%.0f .. %.0f)", raw, type, lo, hi) : std::string(); };
        if(t == "u16") return out(0, 65535);
        if(t == "s16") return out(-32768, 32767);
        if(t == "u32") return out(0, 4294967295.0);
        if(t == "s32") return out(-2147483648.0, 2147483647.0);
        if(t == "float") return std::fabs(raw) > 3.4028234663852886e38 ? vformat("%g does not fit a float", raw) : std::string();
        return "";
    }
    bool drop_while_offline(const char* who, const std::string& tag)
    {
        if(link_.load() == 1) return false;
        const uint64_t e = link_epoch_.load();
        if(offline_said_ != e) { offline_said_ = e; HML_WARN("%s: not connected: '%s' (and what else is written until it is back) is not sent", who, tag.c_str()); }
        return true;
    }
    void link_polled() { link_polls_++; }
    bool device_next(uint64_t& id, DeviceRequest& r);           // the driver's thread
    void device_done(uint64_t id, DeviceResult r);
    void device_fail_all(const std::string& why);               // no connection: nobody waits in vain

private:
    std::string name_;
    std::mutex  device_lock_;
    std::deque<std::pair<uint64_t, DeviceRequest>> device_in_;
    std::deque<std::pair<uint64_t, DeviceResult>>  device_out_;
    uint64_t    device_id_ = 0;
    std::atomic<int>      link_{ -1 };
    uint64_t              offline_said_ = UINT64_MAX;    // (UI thread: drop_while_offline)
    std::atomic<uint64_t> link_epoch_{ 0 }, link_polls_{ 0 };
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
    void stop_all();
    // The drivers that run, in the order of the project.
    std::vector<Driver*> all() const;
    // One more, already started (tests).
    void add(std::unique_ptr<Driver> d) { drivers_.push_back(std::move(d)); }

private:
    std::vector<std::pair<std::string, DriverFactory>> factories_;
    std::vector<std::unique_ptr<Driver>> drivers_;
};

DriverRegistry& drivers();

// The tag belongs to a driver whose connection is down now: what is written to it is not sent (UI thread).
class Tag;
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
