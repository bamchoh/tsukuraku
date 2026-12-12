// System > Driver: one page per driver of the project. Its settings as they are in project.json, with words for
// their names; what is changed here is kept in the overlay (project.local.json) and the drivers are started again.
// (The parts of the system settings: see system_internal.hpp.)
#include "system_internal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include "driver.hpp"
#include "project.hpp"
#include "serial_ports.hpp"
#include "tag.hpp"
#include "util.hpp"

namespace hml {

namespace {

// ---------------------------------------------------------------- drivers

// Settings a driver type takes that are better entered on the device than kept in project.json
// (credentials): shown even when the project does not have them.
std::vector<const char*> device_only_keys(const json& cfg)
{
    const std::string type = jstr(cfg, "type", "");
    if(iequals(type, "mqtt") || iequals(type, "opcua_client") || iequals(type, "opcua_server") || iequals(type, "opcua")) return { "username", "password" };
    return {};
}

} // namespace

// The name of a setting of a driver on its page: words, not the key of project.json (review 3 U8: "poll_ms",
// "status_tag" in English). A key that is not in the list: its words ("keepalive_s" -> "Keepalive (s)").
namespace {
const std::map<std::string, std::string>& driver_labels()
{
    static const std::map<std::string, std::string> kLabels = {
        { "host", "Host" }, { "port", "Port" }, { "poll_ms", "Poll interval (ms)" }, { "timeout_ms", "Timeout (ms)" },
        { "reconnect_ms", "Reconnect after (ms)" }, { "unit_id", "Unit ID" }, { "status_tag", "Connection status tag" },
        { "namespace", "Namespace" }, { "folder", "Folder name" }, { "security", "Security" }, { "policy", "Security policy" },
        { "username", "User name" }, { "password", "Password" }, { "device", "Serial port" }, { "baud", "Baud rate" },
        { "data_bits", "Data bits" }, { "stop_bits", "Stop bits" }, { "parity", "Parity" }, { "slot", "Slot" }, { "rack", "Rack" },
        { "path", "Path" }, { "endpoint", "Endpoint" }, { "client_id", "Client ID" }, { "topic_prefix", "Topic prefix" },
        { "status_topic", "Status topic" }, { "publish_ms", "Publish interval (ms)" }, { "keepalive_s", "Keep alive (s)" },
        { "qos", "QoS" }, { "retain", "Retain" }, { "tls", "TLS" }, { "verify", "Verify the server" }, { "ca_file", "CA file" },
        { "cert_file", "Certificate file" }, { "key_file", "Key file" }, { "server_cert", "Server certificate" },
        { "application_uri", "Application URI" }, { "allow_system_write", "Allow writing system areas" },
        { "network", "Network" }, { "node", "Node" }, { "station", "Station" }, { "pc", "PC number" }, { "io", "I/O number" },
        { "frame", "Frame" }, { "dest_network", "Destination network" }, { "dest_node", "Destination node" }, { "dest_unit", "Destination unit" },
        { "payload", "Payload" },
    };
    return kLabels;
}
} // namespace

std::vector<std::string> driver_field_labels()
{
    std::vector<std::string> out;
    for(const auto& [key, label] : driver_labels()) out.push_back(label);
    return out;
}

std::string driver_field_label(const std::string& key)
{
    if(auto it = driver_labels().find(key); it != driver_labels().end()) return it->second;
    std::string k = key, unit;
    for(const char* u : { "_ms", "_s" })
        if(k.size() > std::strlen(u) && k.compare(k.size() - std::strlen(u), std::string::npos, u) == 0) { unit = u + 1; k.resize(k.size() - std::strlen(u)); break; }
    for(char& c : k) if(c == '_') c = ' ';
    if(!k.empty()) k[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(k[0])));
    return unit.empty() ? k : k + " (" + unit + ")";
}

namespace {

class DriverPage final : public SettingsPage {
public:
    DriverPage(Project& proj, std::string key, std::string title)
        : proj_(proj), key_(std::move(key)), title_(std::move(title)), overlay_(proj.local_overlay_path()) {}

    std::string id() const override
    {
        std::string s = "driver_";
        for(char c : key_) s += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : '_';
        return s;
    }
    std::string title() const override { return "Driver: " + title_; }
    bool keeps_entries_when_refused() const override { return true; }      // (apply() answers "" when it took the entries)
    std::string summary() override
    {
        const json* cfg = proj_.driver_config(key_);
        if(!cfg) return "";
        if(!jbool(*cfg, "enabled", true)) return "Off";
        for(Driver* d : drivers().all()) if(d->name() == title_ && d->parked()) return "Not started";
        const std::string host = jstr(*cfg, "host", jstr(*cfg, "device", ""));
        return host.empty() ? std::string("On") : host;
    }

    std::vector<SettingField> fields() override
    {
        std::vector<SettingField> out;
        const json* cfg = proj_.driver_config(key_);
        SettingField en; en.key = "enabled"; en.label = "Enabled"; en.type = SettingField::Type::Bool;
        en.value = (cfg && !jbool(*cfg, "enabled", true)) ? "0" : "1";
        out.push_back(en);
        // a driver that is not started (an address that names no device): why, at the top - it looked like a cable fault (review 5, Z10)
        for(Driver* d : drivers().all())
            if(d->name() == title_ && d->parked()) {
                SettingField st; st.key = "driver_state"; st.label = "State"; st.type = SettingField::Type::Info;
                st.value = driver_parked_text(d->parked_why());
                out.push_back(st);
            }
        if(!cfg) return out;
        for(auto it = cfg->begin(); it != cfg->end(); ++it) {
            const std::string& k = it.key();
            const json& v = it.value();
            if(k == "type" || k == "name" || k == "enabled") continue;
            SettingField f;
            f.key = k;
            f.label = driver_field_label(k);
            if(k == "device" && v.is_string()) {
                // a serial port: nobody should have to type /dev/serial/by-id/usb-... on a touch keyboard
                f.type = SettingField::Type::Select;
                f.live_options = true;
                f.value = v.get<std::string>();
                std::string found;
                for(const SerialPortInfo& p : list_serial_ports()) {
                    f.options.push_back(p.device);
                    if(!p.stable.empty()) f.options.push_back(p.stable);
                    // (the description may be in the language of the OS; the built-in fonts only have Latin letters)
                    std::string desc;
                    for(unsigned char c : p.description) if(c >= 0x20 && c < 0x7f && !(c == ' ' && !desc.empty() && desc.back() == ' ')) desc += static_cast<char>(c);
                    found += (found.empty() ? "" : "\n") + p.device + (desc.empty() ? "" : "  " + desc);
                }
                if(std::find(f.options.begin(), f.options.end(), f.value) == f.options.end()) f.options.insert(f.options.begin(), f.value);   // what is set now, even if not found
                out.push_back(f);
                SettingField info;
                info.key = "device_ports"; info.label = "Ports found"; info.type = SettingField::Type::Info;
                info.value = found.empty() ? "none" : found;
                out.push_back(info);
                continue;
            }
            if(v.is_boolean()) { f.type = SettingField::Type::Bool; f.value = v.get<bool>() ? "1" : "0"; }
            else if(v.is_number()) {
                f.type = SettingField::Type::Number;
                double d = v.get<double>();
                f.decimals = (d == static_cast<double>(static_cast<long long>(d))) ? 0 : 3;
                f.value = number_text(d);
            }
            else if(v.is_string()) {
                f.type = SettingField::Type::Text; f.password = k == "password";
                // a password is never put in a tag (sys.driver_<x>.password): any script or MQTT publish of the
                // project could read it. The field shows empty; empty means "as it is".
                f.value = f.password ? "" : v.get<std::string>();
            }
            else continue;                                     // arrays / objects (map, items) are not editable here
            out.push_back(f);
        }
        for(const char* k : device_only_keys(*cfg)) {
            if(cfg->contains(k)) continue;
            SettingField f;
            f.key = k;
            f.label = driver_field_label(k);
            f.password = std::string(k) == "password";
            out.push_back(f);
        }
        return out;
    }

    std::string apply(const std::map<std::string, std::string>& values) override
    {
        const json* cfg = proj_.driver_config(key_);
        if(!cfg) return "driver '" + key_ + "' is no longer in the project";

        json overlay = read_overlay(overlay_);
        // Only what differs from project.json is kept: a setting that was not changed here must
        // keep following the project (a later deploy of a new project.json takes effect).
        // the status tag: a tag of the project (a typed " gv" was kept, and the PLC lamp stayed dark with no word)
        if(auto st = values.find("status_tag"); st != values.end()) {
            const std::string t = trim(st->second);
            if(!t.empty() && !tags().find(t)) return "status_tag: there is no tag \"" + t + "\"";
        }
        // Every entry is looked at before anything is kept: a number inside what the driver takes (driver_number_range -
        // the table the drivers and `--check` use), an address that is there. What is wrong is refused with the range, and
        // nothing is saved: port 99999 was "Applied" and the driver talked to port 34463, a poll interval of -1 was
        // "Applied" (review 5, U2). The page keeps what was typed (SystemSettings::apply_page).
        const std::string type = jstr(*cfg, "type", "");
        for(const auto& [k, text] : values) {
            const json* orig = jget(*cfg, k.c_str());
            if(!orig) continue;
            const std::string label = driver_field_label(k);
            if(orig->is_number()) {
                char* end = nullptr;
                const double n = std::strtod(text.c_str(), &end);
                if(text.empty() || !end || *end != '\0' || !std::isfinite(n)) return label + ": a number is needed";
                if(const DriverNumberRange* r = driver_number_range(type, k); r && !r->has(n)) return label + ": " + r->text() + (r->whole ? " (a whole number)" : "");
            }
            // (a serial Modbus line has its port in "device": its "host" is the gateway it may go through instead)
            else if((k == "host" || k == "endpoint") && orig->is_string() && !orig->get<std::string>().empty() && trim(text).empty() && jstr(*cfg, "device", "").empty())
                return label + ": an address is needed";
        }
        const json* base = proj_.driver_base_config(key_);
        if(!overlay["drivers"].is_object()) overlay["drivers"] = json::object();
        json& d = overlay["drivers"][key_];
        if(!d.is_object()) d = json::object();
        for(const auto& [k, text] : values) {
            if(k == "password" && text.empty()) continue;      // (the field shows empty: empty = unchanged)
            json v;
            bool same = false;
            if(k == "enabled") {
                v = (text == "1");
                same = base && jbool(*base, "enabled", true) == v.get<bool>();
            }
            else {
                const json* orig = jget(*cfg, k.c_str());
                const json empty_text = "";
                if(!orig) {
                    const auto extra = device_only_keys(*cfg);
                    if(std::find_if(extra.begin(), extra.end(), [&](const char* e) { return k == e; }) == extra.end()) continue;
                    orig = &empty_text;
                }
                const json* b = base ? jget(*base, k.c_str()) : nullptr;
                if(orig->is_boolean()) { v = (text == "1"); same = b && b->is_boolean() && *b == v; }
                else if(orig->is_number()) {
                    const double n = std::atof(text.c_str());
                    // a whole number stays one in the file when the project wrote one or the driver takes only whole
                    // numbers: port 48272 was saved as 48272.0 (#636)
                    const DriverNumberRange* r = driver_number_range(type, k);
                    const bool whole = orig->is_number_integer() || (r && r->whole);
                    if(whole && n == std::floor(n) && std::fabs(n) < 9.0e15) v = static_cast<long long>(n);
                    else v = n;
                    // the field shows the number as number_text gives it: the same text means "not changed"
                    same = b && b->is_number() && (*b == v || number_text(b->get<double>()) == text);
                }
                else { v = k == "status_tag" ? trim(text) : text; same = (b && b->is_string() && *b == v) || (!b && v.get<std::string>().empty()); }
            }
            if(same) d.erase(k);
            else d[k] = v;
        }
        if(d.empty()) overlay["drivers"].erase(key_);
        if(overlay["drivers"].empty()) overlay.erase("drivers");
        if(overlay.empty()) {
            std::error_code ec;
            std::filesystem::remove(std::filesystem::u8path(overlay_), ec);
            if(ec) return "cannot remove " + overlay_;
        }
        else if(std::string err; !write_file_atomic(overlay_, json_text(overlay, 2) + "\n", &err)) return err;   // (all or nothing: a power cut keeps the old file)

        int running = proj_.restart_drivers();
        HML_INFO("system: driver settings saved to %s, %d driver(s) running", overlay_.c_str(), running);
        return "";
    }

private:
    Project&    proj_;
    std::string key_, title_, overlay_;
};

} // namespace

void add_driver_pages(SystemSettings& s, Project& proj)
{
    const json* drivers = proj.drivers_config();
    // (the page's title is the driver's name: driver_name)
    // (one page a name: its settings are the first driver's of the name - a second one of the name is not started)
    std::vector<std::string> keys = driver_names(drivers);
    std::set<std::string> seen;
    for(const std::string& k : keys) if(seen.insert(k).second) s.add_page(std::make_unique<DriverPage>(proj, k, k));
}


} // namespace hml
