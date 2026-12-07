// Transfers: values of one device copied to another through the tags (the HMI as a gateway).
//
//   "transfers": [
//     { "name": "speed", "from": "plc1_speed", "to": "plc2_speed" },                       // when the source changes
//     { "name": "temp",  "from": "plc1_temp",  "to": "plc2_temp", "trigger": "cyclic", "every_ms": 1000,
//       "scale": 0.1, "offset": 0, "when": { "tag": "run", "eq": 1 }, "out_of_range": "clamp", "enabled": true }
//   ]
//
// What is written is the value of the tag "from", times "scale" plus "offset", converted to the
// type of the tag "to". A value that is not a number, not finite or outside the limits of "to" is
// not written ("out_of_range": "clamp" writes the nearest limit instead).
//
// Nothing is written while the driver of either tag has no connection. After a connection comes
// back the transfer waits until the values were read again, then goes on with the newest value:
// what was read before the break is never written afterwards. Transfers that form a ring
// (a -> b -> a) are not run.
//
// The decisions are made in poll(now_ms), on the UI thread; tests hand in the clock and drivers
// that only say whether they are connected.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "jsonutil.hpp"

namespace hml {

class Driver;
class DriverRegistry;
class Tag;

constexpr size_t kTransferMax = 500;
constexpr uint32_t kTransferSettleMs = 2000;    // drivers that do not read in cycles: the wait after a reconnect

enum class TransferState { Ok, Disabled, Ring, NoTag, SourceOffline, SourceWait, DestOffline, DestWait, ConditionFalse, BadValue, OutOfRange, NotWritable };
const char* transfer_state_text(TransferState s);

struct TransferCond {
    enum class Op { None, Truthy, Eq, Ne, Gt, Lt, Ge, Le };
    Op op = Op::None;
    std::string tag, other_tag, text;       // compared with another tag, a text, or a number
    double number = 0;
    bool is_text = false;
};

struct TransferItem {
    std::string name, from, to;
    bool     cyclic = false;
    uint32_t every_ms = 1000;
    bool     enabled = true, clamp = false;
    double   scale = 1, offset = 0;
    TransferCond when;

    // ---- while it runs
    TransferState state = TransferState::Ok;
    uint64_t written = 0;                   // how often the destination got another value
    std::string from_driver, to_driver;     // the drivers the tags belong to ("" = none: a tag of the HMI)
};

// One entry of "transfers". False with a reason for what is none.
bool transfer_parse(const json& j, TransferItem& out, std::string* err = nullptr);
// The names of the transfers that are part of a ring.
std::vector<std::string> transfer_rings(const std::vector<TransferItem>& items);
// tag -> the driver a WRITE of it goes to: the PLC-type driver (Modbus, SLMP, FINS, S7, EtherNet/IP, OPC UA client) whose
// "map" reads or writes it, one per tag - mapped by two, the one that writes it, else the first (whose row then refuses
// the write: "not writable"). MQTT and the OPC UA server never make a tag a device's. The one source of
// Tag::write_driver (project.cpp), of --check's "tags of a PLC" and of a transfer's destination driver; mqtt_too (the
// transfers): a tag with no device gets the MQTT driver that publishes / subscribes it (its value travels over that
// connection - a transfer waits for it).
std::vector<std::pair<std::string, std::string>> transfer_tag_drivers(const json* drivers, bool mqtt_too = false);
// tag -> the drivers that FEED its value (not the one a write goes to): every PLC-type driver whose "map" reads it (ro /
// rw rows) and every MQTT driver that subscribes it (a tag, a field of a message). An MQTT "publish" and the OPC UA
// server never feed a tag. A tag a PLC only writes ("wo") is fed by that PLC (what it shows is what the HMI asked of it).
// The one source of Tag::feed_drivers (project.cpp): the stale look, "Alarms not checked", recipe verification, the
// source of a transfer. written_only (if given) gets those tags whose feed is only the PLC that writes them (nothing
// reads them: Tag::read_by).
std::vector<std::pair<std::string, std::vector<std::string>>> tag_feed_drivers(const json* drivers, std::set<std::string>* written_only = nullptr);

class Transfers {
public:
    Transfers();
    ~Transfers();
    // Returns how many transfers are defined. The tags and the drivers must exist already.
    int  load(const json* section, const json* drivers_cfg, DriverRegistry& registry);
    void clear();
    void start();                           // the look ten times a second (after LVGL is up)
    size_t count() const;
    const std::vector<TransferItem>& items() const;
    // Decide and write. Returns how many values were written.
    int  poll(uint32_t now_ms);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

Transfers& transfers();

class SettingsPage;
std::unique_ptr<SettingsPage> make_transfers_page();    // System > Transfers: what runs, what waits and why

} // namespace hml
