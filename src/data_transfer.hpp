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
// The ONE device of each tag (#483: one tag, one device): the PLC-type driver (Modbus, SLMP, FINS, S7, EtherNet/IP, OPC
// UA client) whose "map" has it - writes: a write of it goes there (a read-only row refuses it: "not writable"); reads:
// the row is not "wo" - else the MQTT driver that subscribes it (a tag, a field of a message: reads, never writes).
// Enabled drivers, in the order of the project. MQTT "publish" and the OPC UA server never make a tag a device's: they
// pass it on to others (telemetry, outside access) - a PLC tag that is also published stays the PLC's, a tag of the HMI
// that is only published stays the HMI's. A tag in two tables (two drivers, two rows of one map, a subscribe and a row)
// is a --check problem (check_drivers.cpp, tag_table_entries); the runtime then takes the first PLC row, else the first
// subscribe. The one source of Tag::device (project.cpp), of --check's "tags of a PLC" and of a transfer's drivers.
struct TagDevice {
    std::string tag, driver;
    bool writes = false, reads = false;
};
std::vector<TagDevice> tag_devices(const json* drivers);
// Every place a driver's table names a tag that makes it a device's (a PLC map row, an MQTT subscribe entry), every
// driver - switched off ones too: System > Driver switches them on, on the device - in the order of the project. For
// --check (one tag, one device) and the designer's problems (model_problems.js tagTableEntries, the same).
struct TagTableEntry {
    std::string tag;
    size_t driver = 0;                      // its index in "drivers"
    std::string table;                      // "map" or "subscribe"
    size_t row = 0;
    std::string access;                     // a map row: ro / rw / wo, as the driver takes it; a subscribe: ""
};
std::vector<TagTableEntry> tag_table_entries(const json* drivers);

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
