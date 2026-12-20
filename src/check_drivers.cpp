// `hml_runtime --check`, the "drivers" of a project: the tags their tables name, the OPC UA server, MQTT messages,
// the settings the runtime took silently and the risky ones, the maps of device drivers (an address
// twice, a type that cannot fit), one tag one device, simulated values, and scripts that write what a device gives.
// (The parts of the check: see check_internal.hpp.)
#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <set>
#include "check_internal.hpp"
#include "alarm.hpp"
#include "data_transfer.hpp"
#include "driver.hpp"

namespace hml {
inline namespace check_detail {

// ---- drivers: the tags of their tables ("map", "items", "publish" ...) and the status tag
void check_driver_tags(Checker& c, const json& root)
{
    if(const json* dl = jget(root, "drivers"); dl && dl->is_array()) {
        for(size_t i = 0; i < dl->size(); i++) {
            const json& d = (*dl)[i];
            if(!d.is_object()) continue;
            const std::string where = "drivers[" + std::to_string(i) + "] (" + jstr(d, "name", jstr(d, "type", "?")) + ")";
            if(const json* st = jget(d, "status_tag"); st && st->is_string() && !st->get<std::string>().empty()) c.need_tag(where, "status_tag", *st);
            if(const json* hb = jget(d, "heartbeat_tag"); hb && hb->is_string() && !hb->get<std::string>().empty()) c.need_tag(where, "heartbeat_tag", *hb, true);
            for(auto it = d.begin(); it != d.end(); ++it) {
                if(!it.value().is_array()) continue;
                for(const json& row : it.value()) {
                    if(row.is_object() && row.contains("tag")) c.need_tag(where, it.key(), row["tag"]);
                    else if(row.is_string() && (it.key() == "tags" || it.key() == "publish" || it.key() == "subscribe")) c.need_tag(where, it.key(), row);
                }
            }
        }
    }
}

// ---- the OPC UA server: security, its certificate, the clients it trusts, no password in the file
void check_opcua_server(Checker& c, const json& root)
{
    if(const json* dl = jget(root, "drivers"); dl && dl->is_array()) {
        for(size_t i = 0; i < dl->size(); i++) {
            const json& d = (*dl)[i];
            const std::string type = jstr(d, "type", "");
            if(!d.is_object() || (type != "opcua_server" && type != "opcua")) continue;
            const std::string w = "drivers[" + std::to_string(i) + "] (" + jstr(d, "name", type) + ")";
            const std::string sec = jstr(d, "security", "sign_encrypt");        // (one of sign_encrypt, sign, none: check_driver_settings)
            // a risky setting (review 4 SEC6): said, as the designer's problem list says it
            if(sec == "none" && jbool(d, "allow_insecure_write", false))
                c.add(w, "allow_insecure_write with \"security\": \"none\": anybody on the network can change the values, and with them what the PLC gets");
            if(jstr(d, "cert_file", "").empty() != jstr(d, "key_file", "").empty()) c.add(w, "cert_file and key_file go together");
            auto need_file = [&](const std::string& what, const std::string& f) {
                std::error_code ec;
                if(!f.empty() && c.inside(f) && !fs::is_regular_file(c.dir / fs::u8path(f), ec)) c.add(w, what + ": no file \"" + f + "\"");
            };
            need_file("cert_file", jstr(d, "cert_file", ""));
            need_file("key_file", jstr(d, "key_file", ""));
            if(const json* cc = jget(d, "client_certs"); cc && cc->is_array()) for(const json& f : *cc) if(f.is_string()) need_file("client_certs", f.get<std::string>());
            if(!jstr(d, "password", "").empty()) c.add(w, "the password is in the project file: everybody who gets the project can read it. Better: leave it out and set it on the device (System > Driver; kept in project.local.json)");
        }
    }
}

// ---- MQTT JSON messages: "fields": { "<JSON pointer>": "<tag>" }, an exact topic
void check_mqtt_messages(Checker& c, const json& root)
{
    if(const json* dl = jget(root, "drivers"); dl && dl->is_array()) {
        for(size_t i = 0; i < dl->size(); i++) {
            const json& d = (*dl)[i];
            if(!d.is_object() || jstr(d, "type", "") != "mqtt") continue;
            for(const char* key : { "publish", "subscribe" }) {
                const json* rows = jget(d, key);
                if(!rows || !rows->is_array()) continue;
                for(size_t r = 0; r < rows->size(); r++) {
                    const json& row = (*rows)[r];
                    const std::string w = "drivers[" + std::to_string(i) + "] (" + jstr(d, "name", "mqtt") + "): " + key + "[" + std::to_string(r) + "]";
                    c.check_values(w, row, std::string("drv:mqtt.") + key);
                    const json* f = row.is_object() ? jget(row, "fields") : nullptr;
                    if(!f) continue;
                    if(row.contains("tag")) c.add(w, "a message has \"fields\", not \"tag\"");
                    const std::string topic = jstr(row, "topic", "");
                    if(topic.empty()) c.add(w, "a message needs a \"topic\"");
                    else if(topic.find_first_of("+#") != std::string::npos) c.add(w, "\"" + topic + "\": wildcards (+ #) are not allowed");
                    if(!f->is_object() || f->empty()) { c.add(w, "\"fields\" is { \"/place/in/the/message\": \"tag\", ... }"); continue; }
                    for(auto it = f->begin(); it != f->end(); ++it) {
                        const std::string& ptr = it.key();
                        if(ptr.empty() || ptr[0] != '/') c.add(w, "fields: \"" + ptr + "\" is not a JSON pointer (it starts with /: \"/oven/temp\", \"/list/0\")");
                        c.need_tag(w, "fields \"" + ptr + "\"", it.value());
                    }
                    for(const char* pk : { "ts" })
                        if(const std::string v = jstr(row, pk, ""); !v.empty() && v[0] != '/') c.add(w, std::string(pk) + ": \"" + v + "\" is not a JSON pointer");
                }
            }
        }
    }
}

// ---- the settings of the drivers: what the runtime took silently (a bug hunt found each one)
static bool known_has_default_swap_words(const std::string& type)
{
    const std::set<std::string>* known = driver_known_keys(type);
    return known && known->count("default_swap_words");
}

void check_driver_settings(Checker& c, const json& root)
{
    if(const json* dl = jget(root, "drivers"); dl && dl->is_array()) {
        static const std::set<std::string> types{ "sim", "modbus_tcp", "modbus_rtu", "modbus_ascii", "slmp", "fins", "s7", "enip", "ethernet_ip",
                                                  "mqtt", "opcua_server", "opcua", "opcua_client" };
        const std::vector<std::string> names = driver_names(dl);
        for(size_t i = 0; i < dl->size(); i++) {
            const json& d = (*dl)[i];
            if(!d.is_object()) continue;
            const std::string type = jstr(d, "type", "");
            const std::string where = "drivers[" + std::to_string(i) + "] (" + jstr(d, "name", type.empty() ? "?" : type) + ")";
            if(!types.count(type)) { c.add(where, type.empty() ? "no \"type\"" : "unknown type \"" + type + "\" (the driver is not started)"); continue; }
            // a driver's name is its ID (#483): a name a driver before it has (two of a type without "name", a name written
            // twice; a switched-off one counts - System > Driver switches it on) is a problem: its tags, its "No connection"
            // alarm, its settings on the device would be the other one's
            if(const auto first = std::find(names.begin(), names.begin() + static_cast<std::ptrdiff_t>(i), names[i]); first != names.begin() + static_cast<std::ptrdiff_t>(i))
                c.add(where, std::string(jstr_opt(d, "name") ? "\"name\": \"" + names[i] + "\" is also the name of " : "no \"name\", and its type is also the name of ") +
                             "drivers[" + std::to_string(first - names.begin()) + "] - a driver's name is its ID (its tags, its \"No connection\" alarm, sys.comm.lost." +
                             names[i] + ", its settings on the device): give each driver its own \"name\"");
            // another name of a type ("ethernet_ip", "opcua") and the "sim" driver: taken for ever, the official way named (#452)
            // (a driver without a name is named by its type - its alarm "No connection", its sys.comm tags, the settings the
            // device keeps for it: written with the other type it keeps that name, as the designer's Save does)
            if(const json* da = jget(schema(), "driver_alias"); da && da->contains(type))
                c.advise(where, "type \"" + type + "\": write \"" + (*da)[type].get<std::string>() + "\" (another name of it)" +
                                (d.contains("name") ? "" : ", with \"name\": \"" + type + "\" (the name it has now)"));
            if(type == "sim") c.advise(where, "a driver of type \"sim\": write its items under \"simulation\" (the same items)");
            // this side's UDP port (#715): for UDP only; SLMP with it needs 4E (3E has no serial number: a late answer, on
            // the same port now, is taken for the next request)
            if((type == "slmp" || type == "fins") && d.contains("local_port")) {
                if(!iequals(jstr(d, "transport", "tcp"), "udp")) c.advise(where, "\"local_port\" is for \"transport\": \"udp\" only: it is not used");
                else if(type == "slmp" && !iequals(jstr(d, "frame", "3e"), "4e"))
                    c.advise(where, "\"local_port\" with \"frame\": \"3e\": an answer that comes late can be taken for the next request - use \"4e\"");
            }
            // every setting of the driver, and (below) every key of a row of its tables: the designer's fields and columns
            // of that type (check_schema.inc "drivers"). "acess": "ro" on a row of slmp / fins / s7 / enip - the row stayed
            // writable - was said for Modbus only; a driver's own settings were not looked at (review 5, FR11).
            if(const std::set<std::string>* known = driver_known_keys(type)) c.unknown_keys(where, d, *known);
            // the values of its settings that the table checks (an OPC UA server's "security" ...); the numbers below
            c.check_values(where, d, "drv:" + type, "", false);
            for(auto t = d.begin(); t != d.end(); ++t) {
                const std::set<std::string>* cols = t.value().is_array() ? driver_known_keys(type, t.key()) : nullptr;
                if(!cols) continue;
                for(size_t r = 0; r < t.value().size(); r++)
                    c.unknown_keys(where + ": " + t.key() + "[" + std::to_string(r) + "]", t.value()[r], *cols);       // (a row may be just a tag's name)
            }
            // the driver's own "swap_words": offered by the designer up to 0.9.1, used by no runtime - advice (the
            // project reads and writes as it always did; a device must go on installing it)
            if(const std::string old = driver_old_swap_words(d); !old.empty() && known_has_default_swap_words(type)) c.advise(where, old);
            // (an empty "host" is not a mistake: the address may be set on the device, System > Driver)
            // the numbers among the settings: what the drivers themselves take (driver_number_range, one table)
            //  - an address (port, unit, rack / slot, station ...): a problem - the driver is not started with it
            //  - a time, a count: advice - the runtime uses the nearest allowed value, as every release did (a project
            //    that ran with "poll_ms": 5 or "qos": 2 is still installed); 0 or less for poll_ms / timeout_ms was a
            //    problem before and stays one
            static const std::set<std::string> nearest_used{ "poll_ms", "timeout_ms", "reconnect_ms", "publish_ms", "keepalive_s", "heartbeat_ms", "send_wait_ms" };
            auto number_problem = [&](const std::string& at, const std::string& key, const json& v, const DriverNumberRange& r) {
                if(v.is_number() && r.has(v.get<double>())) return;
                // an address written otherwise is read as 0.9.1 read it - the driver starts (driver_address_problem): advice
                if(r.address) {
                    double n = 0;
                    const AddressForm f = driver_address_form(v, n);
                    const std::string as = key + " " + json_text(v);
                    if(f == AddressForm::Default) { c.advise(at, as + " is not a number: the default is used, as 0.9.1 did - write the number"); return; }
                    if(f == AddressForm::Text && r.has(n)) { c.advise(at, as + " is a text: it is read as " + number_text(n) + " - write it as a number"); return; }
                    if(f == AddressForm::Bool && r.has(n)) { c.advise(at, as + " is read as " + number_text(n) + ", as 0.9.1 did - write the number"); return; }
                }
                const std::string range = key + " " + json_text(v) + ": " + r.text() + (r.whole ? " (a whole number)" : "");
                if(r.address) c.add(at, range + " - the driver is not started (a number made to fit would be another device's)");
                else if((key == "poll_ms" || key == "timeout_ms") && (!v.is_number() || v.get<double>() <= 0)) c.add(at, key + ": more than 0 ms");
                else c.advise(at, range + (v.is_number() && std::isfinite(v.get<double>()) && nearest_used.count(key) ? " - " + number_text(r.nearest(v.get<double>())) + " is used" : ""));
            };
            for(auto k = d.begin(); k != d.end(); ++k)
                if(const DriverNumberRange* r = driver_number_range(type, k.key())) number_problem(where, k.key(), k.value(), *r);
            // (Modbus: a row may name its own unit)
            if(const DriverNumberRange* r = driver_number_range(type, "unit_id"))
                if(const json* map = jget(d, "map"); map && map->is_array())
                    for(size_t m = 0; m < map->size(); m++)
                        if(const json* u = (*map)[m].is_object() ? jget((*map)[m], "unit_id") : nullptr) number_problem(where + ": map[" + std::to_string(m) + "]", "unit_id", *u, *r);
            if(const json* pw = jget(d, "password"); pw && pw->is_string() && !pw->get<std::string>().empty())
                c.add(where, "a password in project.json goes with every copy of the project: set it on the device (System > Driver), where it stays");
            if(const json* st = jget(d, "status_tag"); st && st->is_string())
                if(auto t = c.tag_types.find(st->get<std::string>()); t != c.tag_types.end() && t->second != "bool")
                    c.add(where, "status_tag \"" + t->first + "\" is " + t->second + " (it is set to 1 / 0: a bool tag)");
            // the heartbeat (driver.hpp): a number tag that counts 0, 1, 2 ... - that this driver writes it (its map, its
            // "write_ranges") the driver's own reading says (DriverRegistry::check)
            if(Driver::heartbeat_type(type)) {
                const json* hb = jget(d, "heartbeat_tag");
                if(hb && !hb->is_string()) c.add(where, "heartbeat_tag: the name of an int tag");
                else if(hb && !hb->get<std::string>().empty()) {
                    const std::string n = hb->get<std::string>();
                    if(auto t = c.tag_types.find(n); t != c.tag_types.end() && (t->second == "bool" || t->second == "string"))
                        c.add(where, "heartbeat_tag \"" + n + "\" is a " + t->second + " tag: the heartbeat counts 0, 1, 2 ... (an int tag)");
                    else if(auto r = c.tag_range.find(n); r != c.tag_range.end() && (r->second.first > 0 || r->second.second < 1))
                        c.add(where, "heartbeat_tag \"" + n + "\": its limits (min / max) do not take 0 and 1 - the heartbeat counts 0, 1, 2 ...");
                }
                else if(jget(d, "heartbeat_ms")) c.advise(where, "heartbeat_ms without heartbeat_tag: there is no heartbeat (name the tag it is written to)");
            }
            // the "No connection" alarm of the driver (alarm.hpp)
            if(const json* ca = jget(d, "comm_alarm")) {
                if(!driver_type_has_link(type)) c.add(where, "comm_alarm: this driver has no connection to lose (ignored by the runtime)");
                else if(!ca->is_boolean() && !ca->is_object()) c.add(where, "comm_alarm: true, false, or an object (severity, message, delay_ms, clear_delay_ms, ack, shelvable, equipment, first_out, procedure)");
                else if(ca->is_object()) {
                    c.unknown_keys(where, *ca, "comm_alarm", "comm_alarm");
                    c.check_values(where, *ca, "comm_alarm", "comm_alarm");      // (delay_ms, clear_delay_ms: 0 or more)
                }
            }
            // nothing says that the connection is lost (review 4, SAF16): the badge is switched off, and there is no alarm
            if(driver_type_has_link(type) && jbool(d, "enabled", true)) {
                const json* cw = jget(root, "comm_warning");
                const json* al = jget(root, "alarms");
                const json* ca = jget(d, "comm_alarm");
                const bool badge = !(cw && cw->is_boolean() && !cw->get<bool>());
                const bool alarm = al && al->is_object() && !(ca && ca->is_boolean() && !ca->get<bool>());
                if(!badge && !alarm)
                    c.add(where, std::string("a lost connection is said nowhere: \"comm_warning\" is false and ") +
                                 (al && al->is_object() ? "\"comm_alarm\" is false" : "the project has no \"alarms\" (the \"No connection\" alarm needs the section)"));
            }
            // risky settings (review 3 SAF-4): said, as the designer's problem list says them
            if(jbool(d, "allow_system_write", false))
                c.add(where, "allow_system_write: the system areas of the PLC (SM / SD ...) can be written");
            // (Modbus too - review 4 SEC18; there the rows that can write are the coils and holding registers)
            const bool modbus = type.rfind("modbus", 0) == 0;
            // "write_ranges", as the drivers read it (driver.hpp: one reading for all of them - S7 took one that is not a
            // list for "no limit" and this check passed: review 5, MD1)
            if(const WriteRangeKind* kind = write_range_kind(type)) {
                const WriteRanges wr = read_write_ranges(d, *kind);
                if(!wr.limited) {
                    if(const json* m = jget(d, "map"); m && m->is_array() && std::any_of(m->begin(), m->end(), [&](const json& r) {
                           if(!r.is_object() || map_access(r, "rw") == "ro") return false;
                           const std::string area = Checker::table_value("drv:" + type + ".map", "area", jstr(r, "area", "holding"));
                           return !modbus || !(area == "input" || area == "discrete");
                       }))
                        c.add(where, "no write_ranges: a wrong address in the map writes anywhere in the PLC (give the ranges the HMI may write)");
                }
                for(const std::string& p : wr.problems) c.add(where, p);
            }
            // "access" of a row, as the drivers read it (driver.hpp map_access): one it does not know is read only (#452: it
            // was taken as rw - written); "RW" is "rw"
            auto access_of = [&c](const std::string& w, const json& row) {
                const std::string access = map_access(row, "");
                if(const json* a = jget(row, "access"); a && !a->is_null()) {
                    const std::string raw = a->is_string() ? a->get<std::string>() : "";
                    if(!iequals(raw, "ro") && !iequals(raw, "rw") && !iequals(raw, "wo"))
                        c.add(w, "access " + a->dump() + " is not ro, rw or wo (it is taken as ro: the value is not written)");
                    else if(raw != access) c.advise(w, "access " + a->dump() + ": write it in small letters (\"" + access + "\")");
                }
                return access;
            };
            if(const json* tl = (type == "opcua_server" || type == "opcua") ? jget(d, "tags") : nullptr; tl && tl->is_array())
                for(size_t r = 0; r < tl->size(); r++)
                    if((*tl)[r].is_object()) access_of(where + ": tags[" + std::to_string(r) + "]", (*tl)[r]);
            const json* map = jget(d, "map");
            if(!map || !map->is_array()) continue;
            for(size_t r = 0; r < map->size(); r++) {
                const json& row = (*map)[r];
                if(!row.is_object()) continue;
                const std::string w = where + ": map[" + std::to_string(r) + "]";
                // a Modbus area (holding, input, coil, discrete): the table - another name ("hr", "ir", "di") or another case the
                // driver takes too is advice (D7); the rest is said in the official spelling the driver reads it as. (access:
                // access_of above, map_access's rules)
                const std::string place = "drv:" + type + ".map";
                c.check_values(w, row, place, "", false);          // (a row's unit_id: with the numbers above)
                const std::string access = access_of(w, row);
                if(type.rfind("modbus", 0) == 0) {
                    const std::string area = Checker::table_value(place, "area", jstr(row, "area", "holding"));
                    if((area == "input" || area == "discrete") && (access == "rw" || access == "wo"))
                        c.add(w, "a" + std::string(area == "input" ? "n input register" : " discrete input") + " cannot be written (access " + access + ")");
                    if(!row.contains("addr")) c.add(w, "no \"addr\"");
                }
            }
        }
    }
}

// A Modbus RTU / ASCII driver on a serial port reads each row with a request of its own: the time the line takes for a
// round, the characters alone at the baud rate (the device's own answer time comes on top), against the time after which
// the values count as old (FlowDriver T14: 5 x poll_ms, at least 2 s). Longer: advice - the values would be greyed.
static void modbus_serial_round(Checker& c, const json& d, const json& map, const std::string& type, const std::string& where)
{
    const bool rtu = type == "modbus_rtu", ascii = type == "modbus_ascii";
    if((!rtu && !ascii) || jstr(d, "device", "").empty()) return;
    const double baud = jnum(d, "baud", 9600);
    if(baud <= 0) return;
    const std::string parity = jstr(d, "parity", ascii ? "even" : "none");
    const bool none = iequals(parity, "none") || iequals(parity, "n");
    const double bits = 1 + jnum(d, "data_bits", ascii ? 7 : 8) + (none ? 0 : 1) + (jnum(d, "stop_bits", 1) == 2 ? 2 : 1);
    static const std::set<std::string> wide{ "int32", "uint32", "s32", "u32", "float" };
    double chars = 0;
    int rows = 0;
    for(const json& row : map) {
        if(!row.is_object() || jstr(row, "access", "") == "wo") continue;
        const std::string area = jstr(row, "area", "holding");
        const bool bit = area == "coil" || area == "discrete" || area == "discrete_input";
        const std::string dt = jstr(row, "dtype", "");
        const double regs = bit ? 0.5 : wide.count(dt) ? 2 : dt == "string" ? std::max(1.0, std::ceil(jnum(row, "length", 2) / 2)) : 1;
        // request 8 bytes, answer 5 + data, 3.5 characters of silence after each (RTU); ASCII: two characters a byte, ":" CR LF
        chars += rtu ? 8 + 5 + 2 * regs + 7 : 17 + 11 + 4 * regs;
        rows++;
    }
    // (and the wait the driver keeps before each request: #579)
    const double ms = chars * bits * 1000.0 / baud + rows * std::clamp(jnum(d, "send_wait_ms", 0), 0.0, 1000.0);
    const double poll = jnum(d, "poll_ms", 200);
    const double limit = std::max(5 * poll, 2000.0);
    if(rows == 0 || ms <= limit) return;
    c.advise(where, vformat("a round of reading takes at least %.1f s (%d rows, one request each, at %.0f baud - the device's answer time comes on top), "
                            "longer than the %.1f s after which the values are shown as old: raise poll_ms (the limit is 5 x poll_ms) or read fewer rows",
                            ms / 1000, rows, baud, limit / 1000));
}

// ---- the maps of device drivers: an address twice, a type that cannot fit
// (the form of each address is checked by the driver itself, when the project is loaded: run_check)
void check_driver_maps(Checker& c, const json& root, std::map<std::string, FromDevice>& from_device)
{
    if(const json* dl = jget(root, "drivers"); dl && dl->is_array()) {
        for(size_t i = 0; i < dl->size(); i++) {
            const json& d = (*dl)[i];
            const json* map = jget(d, "map");
            if(!d.is_object() || !map || !map->is_array()) continue;
            const std::string type = jstr(d, "type", "");
            const std::string where = "drivers[" + std::to_string(i) + "] (" + jstr(d, "name", type.empty() ? "?" : type) + ")";
            std::map<std::string, size_t> by_addr;
            modbus_serial_round(c, d, *map, type, where);
            for(size_t r = 0; r < map->size(); r++) {
                const json& row = (*map)[r];
                if(!row.is_object()) continue;
                const std::string w = where + ": map[" + std::to_string(r) + "]";
                const std::string tag = jstr(row, "tag", "");
                std::string addr = row.contains("addr") ? (row["addr"].is_string() ? row["addr"].get<std::string>() : row["addr"].dump()) : "";
                for(char& ch : addr) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                if(!addr.empty()) {
                    const std::string key = jstr(row, "area", "") + "/" + addr + "/" + (row.contains("unit_id") ? row["unit_id"].dump() : "");
                    if(!by_addr.emplace(key, r).second)
                        c.add(w, "address " + jstr(row, "area", "") + (row.contains("area") ? " " : "") + addr + " is already in map[" + std::to_string(by_addr[key]) + "] (two tags on one address: a write of one changes the other)");
                }
                if(type.rfind("modbus", 0) == 0 && row.contains("addr")) {
                    const json& a = row["addr"];
                    static const std::set<std::string> wide_types{ "int32", "uint32", "s32", "u32", "float" };
                    const bool wide = wide_types.count(jstr(row, "dtype", "")) > 0;
                    if(!a.is_number_integer() || a.get<long long>() < 0 || a.get<long long>() > (wide ? 65534 : 65535))
                        c.add(w, "addr " + a.dump() + ": a Modbus address is a number 0 .. 65535 (a 32-bit value takes two)");
                }
                auto tt = c.tag_types.find(tag);
                const std::string dtype = jstr(row, "dtype", "");
                // (EtherNet/IP: the PLC says the type of each value; a "dtype" is optional, and says it in the PLC's words)
                const bool enip = type == "enip" || type == "ethernet_ip";
                const bool real_dt = dtype == "float" || (enip && (iequals(dtype, "real") || iequals(dtype, "lreal") || iequals(dtype, "double") ||
                                                                   iequals(dtype, "f32") || iequals(dtype, "f64")));
                if(!tag.empty() && !from_device.count(tag)) from_device[tag] = { w, map_access(row, "") };
                if(tt != c.tag_types.end() && !addr.empty() && tt->second == "int") {
                    const double scale = jnum(row, "scale", 1), offset = jnum(row, "offset", 0);
                    if(real_dt) c.add(w, "tag \"" + tag + "\" is int, the address holds a real number (its fraction is lost: make the tag float)");
                    else if(scale != std::floor(scale) || offset != std::floor(offset)) c.add(w, "tag \"" + tag + "\" is int, \"scale\" / \"offset\" make a fraction (make the tag float)");
                }
                // (round 6 H3) a tag made float on purpose, on a Modbus register read as a 16-bit integer (no "dtype": uint16)
                // and no scale: a real number of the PLC (two registers) is read wrong, a written 12.5 becomes 12. Advice - the
                // register may hold a whole number on purpose; the default stays uint16 (old projects work as before)
                if(type.rfind("modbus", 0) == 0 && c.float_said.count(tag)) {
                    const std::string area = jstr(row, "area", "holding");
                    const bool word16 = dtype.empty() || iequals(dtype, "uint16") || iequals(dtype, "u16") || iequals(dtype, "int16") || iequals(dtype, "s16");
                    const bool bit = iequals(area, "coil") || iequals(area, "discrete") || iequals(area, "di");   // (as the driver reads it)
                    if(!bit && word16 && jnum(row, "scale", 1) == 1 && jnum(row, "offset", 0) == 0)
                        c.advise(w, "tag \"" + tag + "\" is float, the register is read as a 16-bit integer (" + (dtype.empty() ? std::string("no \"dtype\": uint16") : "\"dtype\": " + dtype)
                                    + "): a real number of the PLC needs \"dtype\": \"float\" (two registers); a value in tenths needs a \"scale\"");
                }
                if(tt != c.tag_types.end() && !addr.empty()) {
                    const bool text_tag = tt->second == "string", text_dt = iequals(dtype, "string");
                    if(text_dt && !text_tag) c.add(w, "tag \"" + tag + "\" is " + tt->second + ", the address holds a text (\"dtype\": \"string\" needs a string tag)");
                    if(enip) { if(text_tag && !text_dt && !dtype.empty()) c.add(w, "tag \"" + tag + "\" is a string, \"dtype\": \"" + dtype + "\" is a number"); }
                    else if(text_tag && !text_dt) c.add(w, "tag \"" + tag + "\" is a string, the address holds a number (a text needs \"dtype\": \"string\" and a \"length\")");
                    const std::string area = jstr(row, "area", "");
                    if((area == "coil" || area == "discrete") && tt->second != "bool")
                        c.add(w, "tag \"" + tag + "\" is " + tt->second + ", a " + area + " is one bit (use a bool tag)");
                }
            }
        }
    }
}

// ---- one tag, one device (#483): a tag in the tables of two drivers - read by two, read by one and written by another, an
// MQTT subscribe and a PLC row - or in two rows of one table. (An MQTT "publish" and the OPC UA server pass a tag on:
// not here.) Every driver counts, a switched off one too: System > Driver switches it on, on the device. The designer
// says the same in the same words (model_problems.js tagTableEntries).
void check_tag_devices(Checker& c, const json& root)
{
    const json* dl = jget(root, "drivers");
    if(!dl || !dl->is_array()) return;
    auto drv = [&](size_t i) { const json& d = (*dl)[i]; return "drivers[" + std::to_string(i) + "] (" + jstr(d, "name", jstr(d, "type", "?")) + ")"; };
    std::map<std::string, const TagTableEntry*> first;
    const std::vector<TagTableEntry> entries = tag_table_entries(dl);
    for(const TagTableEntry& e : entries) {
        auto [it, fresh] = first.emplace(e.tag, &e);
        if(fresh) continue;
        const TagTableEntry& f = *it->second;
        const std::string w = drv(e.driver) + ": " + e.table + "[" + std::to_string(e.row) + "]";
        if(f.driver == e.driver)
            c.add(w, "tag \"" + e.tag + "\" is already in " + f.table + "[" + std::to_string(f.row) + "] (one tag, one row: give the other row its own tag)");
        else
            c.add(w, "tag \"" + e.tag + "\" is also in " + drv(f.driver) + ": " + f.table + "[" + std::to_string(f.row) + "] - one tag, one device: give each "
                     "its own tag (a transfer or a script copies a value from one to the other)");
    }
}

// ---- simulated values: the "simulation" section and "sim" drivers (driver_sim.cpp)
void check_simulation(Checker& c, const json& root, const std::map<std::string, FromDevice>& from_device)
{
    auto check_sim = [&](const std::string& where, const json* items) {
        if(!items || !items->is_array()) { c.add(where, "no \"items\""); return; }
        const std::string place = where == "simulation" ? "simulation.items" : "drv:sim.items";
        for(size_t i = 0; i < items->size(); i++) {
            const json& it = (*items)[i];
            const std::string w = where + ": items[" + std::to_string(i) + "]";
            if(!it.is_object()) { c.add(w, "not an object"); continue; }
            if(where == "simulation") c.unknown_keys(w, it, "simulation.items");          // (a "sim" driver: with the rows of every driver, check_driver_settings)
            // (the mode: one of the table's - "sawtooth" and "toggle" are other names of ramp and square, any case is taken)
            c.check_values(w, it, place);
            const std::string mode = Checker::table_value(place, "mode", jstr(it, "mode", "sine"));
            // a value the PLC gives must not be made up as well: it would fight the real one (and a
            // "follow" item writes its idle value even while "when" is false)
            if(auto fd = from_device.find(jstr(it, "tag", "")); fd != from_device.end())
                c.add(w, "\"" + fd->first + "\" is read from the device (" + fd->second.where + "): leave it out of the simulation");
            if(it.contains("min") && it.contains("max") && jnum(it, "min", 0) > jnum(it, "max", 100)) c.add(w, "min is above max");
            if(it.contains("period_ms") && jnum(it, "period_ms", 1000) <= 0) c.add(w, "period_ms: more than 0");
            if(mode != "cycle") if(auto t = c.tag_types.find(jstr(it, "tag", "")); t != c.tag_types.end() && t->second == "string")
                c.add(w, "mode \"" + mode + "\" writes numbers, \"" + t->first + "\" is a text tag (use \"cycle\" with \"values\")");
            if(it.contains("noise") && it.contains("min") && it.contains("max") && jnum(it, "noise", 0) > (jnum(it, "max", 0) - jnum(it, "min", 0)))
                c.add(w, "noise is larger than the whole range min .. max");
            if(const json* wh = jget(it, "when")) c.need_tag(w, "when", wh->is_object() ? wh->value("tag", json("")) : *wh);
            if(mode == "follow") {
                const json* t = jget(it, "target");
                if(!t || !(t->is_string() || t->is_number())) c.add(w, "mode \"follow\" needs \"target\" (a tag or a number)");
                else if(t->is_string()) c.need_tag(w, "target", *t);
            }
        }
    };
    if(const json* sim = jget(root, "simulation")) {
        if(!sim->is_object()) c.add("simulation", "not an object");
        else check_sim("simulation", jget(*sim, "items"));
    }
    if(const json* dl = jget(root, "drivers"); dl && dl->is_array())
        for(size_t i = 0; i < dl->size(); i++)
            if((*dl)[i].is_object() && jstr((*dl)[i], "type", "") == "sim") check_sim("drivers[" + std::to_string(i) + "] (sim)", jget((*dl)[i], "items"));
}

// ---- scripts that write a value the device gives (read-only rows): the PLC's value would
// come back at the next read, the screen flickers between the two. (Lua is only searched for
// "tag.<name> =": what a script builds by other means is not found.)
// the Lua code of a script: "code" (a text or lines), else its "file" inside the project
static std::string script_code(Checker& c, const json& s)
{
    std::string code;
    if(const json* cd = jget(s, "code")) {
        if(cd->is_string()) code = cd->get<std::string>();
        else if(cd->is_array()) for(const json& l : *cd) if(l.is_string()) code += l.get<std::string>() + "\n";
    }
    else if(const std::string f = jstr(s, "file", ""); !f.empty() && c.inside(f)) {      // (nothing outside the project is read)
        if(auto t = read_file((c.dir / fs::u8path(f)).generic_u8string(), 1u << 20)) code = *t;
    }
    return code;
}

void check_script_writes(Checker& c, const json& root, const std::map<std::string, FromDevice>& from_device)
{
    if(const json* sc = jget(root, "scripts"); sc && sc->is_array() && !from_device.empty()) {
        for(size_t i = 0; i < sc->size(); i++) {
            const json& s = (*sc)[i];
            const std::string code = script_code(c, s);
            for(const auto& [tag, fd] : from_device) {
                if(fd.access != "ro") continue;
                for(size_t at = code.find("tag." + tag); at != std::string::npos; at = code.find("tag." + tag, at + 1)) {
                    size_t e = at + 4 + tag.size();
                    if(e < code.size() && (std::isalnum(static_cast<unsigned char>(code[e])) || code[e] == '_')) continue;
                    while(e < code.size() && code[e] == ' ') e++;
                    if(e + 1 < code.size() && code[e] == '=' && code[e + 1] != '=') {
                        c.add("scripts[" + std::to_string(i) + "] (" + jstr(s, "name", "?") + ")", "writes \"" + tag + "\", which is read from the device (" + fd.where + ", read-only): the script's value is overwritten at the next read");
                        break;
                    }
                }
            }
        }
    }
}

// ---- "from" of a tag (#718): the tags it is made from - they are tags, not itself, not in a ring. And a tag of the HMI a
// script writes in a script that reads tags a device gives, without "from": advice (it stays bright while they are
// greyed, its alarms are checked on a value made from old ones). Lua is only searched for tag.<name> and tag["<name>"]:
// a read that only decides (if tag.auto then ...) is found too - the advice says "if it is made from them".
void check_tag_from(Checker& c, const json& root, const std::map<std::string, FromDevice>& from_device)
{
    const json* tl = jget(root, "tags");
    if(!tl || !tl->is_array()) return;
    std::map<std::string, std::vector<std::string>> from;       // tag -> its "from"
    std::map<std::string, size_t> index;                         // tag -> its place in "tags"
    std::map<std::string, std::string> subscribed;               // tag -> the MQTT driver that subscribes it ("retain")
    if(const json* dl = jget(root, "drivers"); dl && dl->is_array())
        for(size_t d = 0; d < dl->size(); d++)
            if(const json* sub = (*dl)[d].is_object() ? jget((*dl)[d], "subscribe") : nullptr; sub && sub->is_array())
                for(const json& r : *sub)
                    if(r.is_object() && r.contains("tag") && r["tag"].is_string())
                        subscribed.emplace(r["tag"].get<std::string>(), "drivers[" + std::to_string(d) + "] subscribe");
    for(size_t i = 0; i < tl->size(); i++) {
        const json& t = (*tl)[i];
        if(!t.is_object()) continue;
        const std::string name = jstr(t, "name", "");
        index[name] = i;
        const std::string where = "tags[" + std::to_string(i) + "] (" + name + ")";
        // "retain" (#794): kept by the HMI over a restart - not a tag of a device, which holds it itself (the runtime keeps
        // none of those)
        if(const json* r = jget(t, "retain")) {
            if(!r->is_boolean()) c.add(where, "\"retain\" is true or false");
            else if(r->get<bool>()) {
                const auto d = from_device.find(name);
                const auto m = subscribed.find(name);
                if(d != from_device.end() || m != subscribed.end())
                    c.add(where, "\"retain\" on a tag of a device (" + (d != from_device.end() ? d->second.where : m->second) +
                                     "): the device keeps its value, the HMI does not - leave \"retain\" out");
            }
        }
        const json* f = jget(t, "from");
        if(!f) continue;
        if(!f->is_array()) { c.add(where, "\"from\" is a list of tags: [\"flow\"]"); continue; }
        for(const json& s : *f) {
            if(!s.is_string()) { c.add(where, "\"from\": " + json_text(s) + " is not a tag name"); continue; }
            const std::string n = s.get<std::string>();
            if(n == name) c.add(where, "\"from\" names the tag itself");
            else if(!c.tags.count(n)) c.add(where, "\"from\": no tag \"" + n + "\"");
            else from[name].push_back(n);
        }
    }
    // a ring (a from b, b from a): followed as far as 8 tags - said once, at the first tag of it
    std::set<std::string> said;
    for(const auto& [name, _] : from) {
        std::vector<std::string> path{ name };
        std::function<bool(const std::string&)> ring = [&](const std::string& n) -> bool {
            auto it = from.find(n);
            if(it == from.end() || path.size() > 8) return false;
            for(const std::string& s : it->second) {
                if(s == name) return true;
                if(std::find(path.begin(), path.end(), s) != path.end()) continue;
                path.push_back(s);
                if(ring(s)) return true;
                path.pop_back();
            }
            return false;
        };
        if(!ring(name) || std::any_of(path.begin(), path.end(), [&](const std::string& p) { return said.count(p) > 0; })) continue;
        said.insert(path.begin(), path.end());
        std::string chain;
        for(const std::string& p : path) chain += p + " <- ";
        c.add("tags[" + std::to_string(index[name]) + "] (" + name + ")", "\"from\" goes round: " + chain + name);
    }
    // the scripts: what each reads of the devices, what it writes of the HMI
    const json* sc = jget(root, "scripts");
    if(!sc || !sc->is_array() || from_device.empty()) return;
    std::map<std::string, std::set<std::string>> made_from;      // HMI tag -> the device tags read by the scripts that write it
    std::map<std::string, std::string> by;                       // HMI tag -> the first script that writes it
    for(const json& s : *sc) {
        if(!s.is_object()) continue;
        const std::string code = script_code(c, s);
        std::set<std::string> reads, writes;
        for(size_t at = code.find("tag"); at != std::string::npos; at = code.find("tag", at + 1)) {
            if(at > 0 && (std::isalnum(static_cast<unsigned char>(code[at - 1])) || code[at - 1] == '_' || code[at - 1] == '.')) continue;
            size_t e = at + 3;
            std::string n;
            if(e < code.size() && code[e] == '.') {
                for(e++; e < code.size() && (std::isalnum(static_cast<unsigned char>(code[e])) || code[e] == '_'); e++) n += code[e];
            }
            else if(e + 1 < code.size() && code[e] == '[' && (code[e + 1] == '"' || code[e + 1] == '\'')) {
                const char q = code[e + 1];
                const size_t end = code.find(q, e + 2);
                if(end == std::string::npos) continue;
                n = code.substr(e + 2, end - e - 2);
                e = code.find(']', end);
                if(e == std::string::npos) continue;
                e++;
            }
            if(n.empty() || !c.tags.count(n)) continue;
            while(e < code.size() && code[e] == ' ') e++;
            const bool assign = e + 1 < code.size() && code[e] == '=' && code[e + 1] != '=';
            const auto fd = from_device.find(n);
            // (a tag of a device the script writes to it: "from" holds the write while they are old - #749)
            if(assign) { if(fd == from_device.end() || fd->second.access != "ro") writes.insert(n); }
            else if(fd != from_device.end() && fd->second.access != "wo") reads.insert(n);
        }
        if(reads.empty()) continue;
        for(const std::string& w : writes) {
            for(const std::string& r : reads) if(r != w) made_from[w].insert(r);     // (tag.n = tag.n + 1: not made from itself)
            if(made_from[w].empty()) { made_from.erase(w); continue; }
            by.emplace(w, jstr(s, "name", "?"));
        }
    }
    for(const auto& [w, reads] : made_from) {
        auto i = index.find(w);
        if(i == index.end() || jget((*tl)[i->second], "from")) continue;
        std::string list, json_list;
        for(const std::string& r : reads) {
            list += (list.empty() ? "" : ", ") + r;
            json_list += std::string(json_list.empty() ? "" : ", ") + "\"" + r + "\"";
        }
        if(from_device.count(w))
            c.advise("tags[" + std::to_string(i->second) + "] (" + w + ")",
                     "the script \"" + by[w] + "\" writes it to its device and reads " + list + " of a device: if its value is made from them, add \"from\": [" +
                     json_list + "] - then it is not written while their values are not current (no connection, not read yet, no value), and the device keeps the last one");
        else
            c.advise("tags[" + std::to_string(i->second) + "] (" + w + ")",
                     "the script \"" + by[w] + "\" writes it and reads " + list + " of a device: if its value is made from them, add \"from\": [" + json_list +
                     "] - it is greyed while they are (no connection, no value), and its alarms are not checked then");
    }
}

// ---- MQTT on 1883 with TLS on by default: it never connects
void check_mqtt_tls(Checker& c, const json& root)
{
    if(const json* dl = jget(root, "drivers"); dl && dl->is_array())
        for(size_t i = 0; i < dl->size(); i++) {
            const json& d = (*dl)[i];
            if(!d.is_object() || jstr(d, "type", "") != "mqtt" || d.contains("tls")) continue;
            if(jnum(d, "port", 8883) == 1883)
                c.add("drivers[" + std::to_string(i) + "] (mqtt)", "port 1883 is MQTT without TLS, but \"tls\" is on unless written: add \"tls\": false (or use 8883)");
        }
}

} // namespace check_detail
} // namespace hml
