#include "capabilities.hpp"
#include "check.hpp"
#include "data_transfer.hpp"
#include "driver.hpp"
#include <algorithm>
#include <cctype>
#include <set>

#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include "mbedtls/sha256.h"
#include "json_safe.hpp"
#include "device_state.hpp"
#include "project_archive.hpp"

namespace fs = std::filesystem;

namespace hml {
namespace {

bool read_text(const fs::path& p, std::string& out)
{
    std::ifstream f(p, std::ios::binary);
    if(!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    if(out.compare(0, 3, "\xEF\xBB\xBF") == 0) out.erase(0, 3);
    return true;
}

// "a, b, c ... (12)": the first few names and how many there are
std::string some(const std::vector<std::string>& names, size_t show = 4)
{
    std::string out;
    for(size_t i = 0; i < names.size() && i < show; i++) out += (i ? ", " : "") + names[i];
    if(names.size() > show) out += " ...";
    return out;
}

// where a driver connects to: "192.168.0.10:502", "COM3", "opc.tcp://..."
std::string endpoint(const json& d)
{
    for(const char* k : { "endpoint", "url" }) if(const std::string v = jstr(d, k, ""); !v.empty()) return v;
    std::string host = jstr(d, "host", "");
    if(host.empty()) host = jstr(d, "device", "");
    if(host.empty()) return "(no address)";
    if(const json* p = jget(d, "port"); p && p->is_number()) host += ":" + std::to_string(static_cast<int>(jnum(d, "port", 0)));
    return host;
}

std::string lower(std::string s)
{
    for(char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

// how many scripts the actions in a piece of a project carry ({ "action": "script", "code": ... }), their code
// added to *code
int inline_scripts(const json& w, std::string* code = nullptr)
{
    int n = 0;
    for_each_action(w, [&](const std::string& kind, const json& a) {
        if(kind != "script" || !a.contains("code")) return;
        n++;
        if(code) *code += a["code"].dump() + "\n";
    });
    return n;
}

// the names of the tags a piece of settings speaks of ("tag": "x", "tags": ["x", { "tag": "y" }])
void tags_named(const json& j, std::set<std::string>& out)
{
    std::vector<const json*> todo{ &j };
    while(!todo.empty()) {
        const json* w = todo.back();
        todo.pop_back();
        if(w->is_array()) { for(const json& c : *w) if(c.is_structured()) todo.push_back(&c); continue; }
        if(!w->is_object()) continue;
        for(auto it = w->begin(); it != w->end(); ++it) {
            if(it.key() == "tag" && it.value().is_string()) out.insert(it.value().get<std::string>());
            if(it.key() == "tags" && it.value().is_array()) for(const json& t : it.value()) if(t.is_string()) out.insert(t.get<std::string>());
            if(it.value().is_structured()) todo.push_back(&it.value());
        }
    }
}

std::string what_action_does(const json& a)
{
    if(a.is_array()) {
        std::string out;
        std::set<std::string> said;
        for(const json& one : a) {
            const std::string s = what_action_does(one);
            if(!s.empty() && said.insert(s).second) out += (out.empty() ? "" : ", ") + s;
        }
        return out;
    }
    if(!a.is_object()) return "";
    const std::string kind = lower(jstr(a, "action", ""));        // (the runtime takes "Script" for "script": ui_action.cpp)
    if(kind == "set" || kind == "toggle" || kind == "inc" || kind == "dec") return "writes " + jstr(a, "tag", "?");
    if(kind == "script") return a.contains("name") ? "runs the script " + jstr(a, "name", "?") : "runs a script";
    if(kind == "call") return "calls " + jstr(a, "fn", "?");
    return kind;
}

} // namespace

void for_each_action(const json& piece, const std::function<void(const std::string& kind, const json& action)>& fn)
{
    // (not by calling itself: a screen may be nested as deep as its file is long)
    std::vector<const json*> todo{ &piece };
    while(!todo.empty()) {
        const json* w = todo.back();
        todo.pop_back();
        if(w->is_object())
            if(const json* a = jget(*w, "action"); a && a->is_string()) fn(lower(a->get<std::string>()), *w);
        if(w->is_structured()) for(const json& c : *w) if(c.is_structured()) todo.push_back(&c);
    }
}

ScriptFile project_script_text(const std::string& dir, const std::string& file, std::string& text)
{
    std::string rel;
    if(!project_rel_path(file, &rel)) return ScriptFile::Outside;
    return read_text(fs::u8path(dir) / fs::u8path(rel), text) ? ScriptFile::Ok : ScriptFile::Unreadable;
}

ProjectCapabilities project_capabilities(const json& given, const std::string& dir)
{
    ProjectCapabilities c;
    if(!given.is_object()) return c;
    // (as the designer saves it: a Save that only writes "hr" as "holding" or "ethernet_ip" as "enip" changes nothing the
    // project does, and must not ask again - #630)
    const json root = official_spellings(given);
    // ---- who may do what on the device (access.hpp)
    for(const char* k : { "users", "system_access" }) if(const json* s = jget(root, k)) c.access_source[k] = *s;
    // ---- settings that came with the folder: a project.local.json this device did not write (device_state.hpp)
    if(!dir.empty())
        if(const std::string note = local_file_info((fs::u8path(dir) / "project.local.json").u8string()).note(); !note.empty()) c.local.push_back(note);
    std::set<std::string> driver_tags;          // the tags the drivers below speak of: their limits are part of what is agreed to
    bool all_tags = false;
    std::set<std::string> tag_names;
    if(const json* tl = jget(root, "tags"); tl && tl->is_array())
        for(const json& t : *tl) tag_names.insert(t.is_string() ? t.get<std::string>() : jstr(t, "name", ""));

    // ---- drivers: devices written to, brokers, servers
    if(const json* dl = jget(root, "drivers"); dl && dl->is_array()) {
        for(const json& d : *dl) {
            if(!d.is_object() || !jbool(d, "enabled", true)) continue;
            // (as the runtime looks a driver up - src/driver.cpp: "OPCUA_SERVER" and "MQTT" are started, and were not in the list)
            const std::string type = lower(jstr(d, "type", ""));
            if(type.empty() || type == "sim") continue;
            // All its settings are part of the fingerprint: the unit of a Modbus line, the topics of a broker, the node
            // ids, what its rows are scaled by - another device, or another value on it, is another project to agree to.
            c.settings["drivers"].push_back(d);
            tags_named(d, driver_tags);
            if(type == "opcua_server" || type == "opcua") {         // ("opcua": the server too - src/driver.cpp)
                if(!jget(d, "tags")) all_tags = true;               // (no list: every tag is offered)
                const int port = static_cast<int>(jnum(d, "port", 4840));
                const std::string sec = lower(jstr(d, "security", "sign_encrypt"));     // ("NONE" is none: driver_opcua.cpp)
                c.listens.push_back("OPC UA server on port " + std::to_string(port) + (sec == "none" ? (jbool(d, "allow_insecure_write", false) ? ": anybody on the network can read and change the values (no security)"
                                                                                                                                                                : ": anybody on the network can read the values (no security; writing is refused)")
                                                                                                      : ": the clients the device trusts can read and change the values"));
                continue;
            }
            if(type == "mqtt") {
                std::vector<std::string> pub, sub;
                if(const json* p = jget(d, "publish"); p && p->is_array())
                    for(const json& x : *p) pub.push_back(x.is_object() ? jstr(x, "topic", "?") : "?");
                if(const json* s = jget(d, "subscribe"); s && s->is_array())
                    for(const json& x : *s) {
                        const std::string topic = x.is_object() ? jstr(x, "topic", "") : "";
                        if(topic.find_first_of("+#") == std::string::npos) sub.push_back(topic);      // (the driver refuses + and #)
                    }
                if(!pub.empty()) c.sends.push_back("MQTT broker " + endpoint(d) + ": publishes " + std::to_string(pub.size()) + " topic(s) with values of tags (" + some(pub) + ")");
                if(!sub.empty()) c.devices.push_back("MQTT broker " + endpoint(d) + ": takes values for tags from " + std::to_string(sub.size()) + " topic(s) (" + some(sub) + ")");
                continue;
            }
            // a device driver: the rows the driver really writes - not read-only ones, not the inputs
            // of a Modbus device, not a bit of a word on SLMP (review 3 SAF-9: input registers were counted)
            // (a "write_ranges" that names nothing valid - a text, a number, an empty list, only mistakes - lets nothing
            // be written: read as the drivers read it, driver.hpp)
            const WriteRangeKind* kind = write_range_kind(type);
            const bool nothing = kind && read_write_ranges(d, *kind).nothing();
            auto can_write = [&type, nothing](const json& row) {
                if(nothing || !row.is_object() || map_access(row, "rw") == "ro") return false;
                if(type.rfind("modbus", 0) == 0) {
                    const std::string area = lower(jstr(row, "area", "holding"));
                    if(area == "input" || area == "ir" || area == "discrete" || area == "di") return false;
                }
                if(type == "slmp" && jstr(row, "addr", "").find('.') != std::string::npos) return false;
                return true;
            };
            std::vector<std::string> writable;
            size_t rows = 0;
            if(const json* map = jget(d, "map"); map && map->is_array())
                for(const json& row : *map) {
                    if(!row.is_object()) continue;
                    rows++;
                    if(can_write(row)) writable.push_back(jstr(row, "tag", "?"));
                }
            if(!writable.empty())
                c.devices.push_back(type + " " + endpoint(d) + ": can write " + std::to_string(writable.size()) + " of " + std::to_string(rows) + " value(s) (" + some(writable) + ")");
            if(!writable.empty()) {
                json w{ { "driver", type + " " + endpoint(d) }, { "rows", json::array() } };
                if(const json* map = jget(d, "map"); map && map->is_array())
                    for(const json& row : *map) if(can_write(row)) w["rows"].push_back(row);
                if(const json* r = jget(d, "write_ranges")) w["write_ranges"] = *r;
                if(const json* a = jget(d, "allow_system_write")) w["allow_system_write"] = *a;
                c.writes.push_back(std::move(w));
            }
        }
    }

    // ---- sending on its own
    if(const json* ml = jget(root, "mail"); ml && ml->is_object() && jbool(*ml, "enabled", true) && !jstr(*ml, "host", "").empty()) {
        c.settings["mail"] = *ml;                                  // (the list below names four receivers; all of them count)
        std::vector<std::string> to;
        if(const json* t = jget(*ml, "to")) {
            if(t->is_string()) to.push_back(t->get<std::string>());
            else if(t->is_array()) for(const json& a : *t) if(a.is_string()) to.push_back(a.get<std::string>());
        }
        c.sends.push_back("mail through " + jstr(*ml, "host", "") + " to " + (to.empty() ? std::string("(set on the device)") : some(to)) +
                          (jget(*ml, "alarms") ? ": alarms, with values of tags" : ""));
    }
    if(const json* up = jget(root, "uploads"); up && up->is_array())
        for(const json& u : *up) {
            if(!u.is_object() || !jbool(u, "enabled", true)) continue;
            c.settings["uploads"].push_back(u);
            std::vector<std::string> logs;
            if(const json* l = jget(u, "logs"); l && l->is_array()) for(const json& x : *l) if(x.is_string()) logs.push_back(x.get<std::string>());
            c.sends.push_back("uploads the recorded logs to " + jstr(u, "url", "(no address)") + (logs.empty() ? "" : " (" + some(logs) + ")"));
        }

    // ---- ports for others
    if(const json* rm = jget(root, "remote"); rm && rm->is_object() && jbool(*rm, "enabled", false)) c.settings["remote"] = *rm;
    if(const json* rm = jget(root, "remote"); rm && rm->is_object() && jbool(*rm, "enabled", false))
        c.listens.push_back("VNC on port " + std::to_string(static_cast<int>(jnum(*rm, "port", 5900))) + (jbool(*rm, "view_only", false) ? " (view only)" : ": the screen can be operated") +
                            ", from other machines once a password is set on the device");

    // ---- the code itself (all scripts, also those run by a button, and the files they come from)
    if(const json* sc = jget(root, "scripts"); sc && sc->is_array()) {
        c.code += sc->dump() + "\n";
        if(!dir.empty())
            for(const json& s : *sc) {
                // (read by the function the runtime runs it from: script.cpp)
                const std::string f = jstr(s, "file", "");
                std::string text;
                if(!f.empty() && project_script_text(dir, f, text) == ScriptFile::Ok) c.code += f + "\n" + text + "\n";
            }
    }

    // ---- what runs by itself
    if(const json* sc = jget(root, "scripts"); sc && sc->is_array()) {
        std::vector<std::string> names;
        for(const json& s : *sc) {
            if(!s.is_object() || !jbool(s, "enabled", true)) continue;
            const std::string trig = lower(jstr(s, "trigger", "manual"));
            if(trig == "manual" || trig == "none") continue;      // (run by a button: not by itself)
            if(trig == "tag") {                                    // (on tags the project does not have: it never runs)
                bool any = false;
                if(const json* tg = jget(s, "tags"); tg && tg->is_array()) for(const json& x : *tg) any = any || (x.is_string() && tag_names.count(x.get<std::string>()));
                if(const std::string one = jstr(s, "tag", ""); !one.empty()) any = any || tag_names.count(one) > 0;
                if(!any && !tag_names.empty()) continue;
            }
            names.push_back(jstr(s, "name", "?") + " (" + (trig == "interval" ? "every " + std::to_string(static_cast<int>(jnum(s, "interval_ms", 1000))) + " ms" : trig) + ")");
        }
        if(!names.empty()) c.automatic.push_back(std::to_string(names.size()) + " script(s) run by themselves and can write any tag: " + some(names));
    }
    if(const json* sl = jget(root, "schedules"); sl && sl->is_array())
        for(const json& s : *sl) {
            if(!s.is_object() || !jbool(s, "enabled", true)) continue;
            c.settings["schedules"].push_back(s);                  // (when, on which days, and all it does)
            const std::string does = what_action_does(s.contains("do") ? s["do"] : json());
            std::string days;
            if(const json* d = jget(s, "days")) {
                if(d->is_string()) days = " (" + d->get<std::string>() + ")";
                else if(d->is_array()) { for(const json& x : *d) if(x.is_string()) days += (days.empty() ? " (" : " ") + x.get<std::string>(); if(!days.empty()) days += ")"; }
            }
            c.automatic.push_back("schedule " + jstr(s, "name", "?") + " at " + jstr(s, "at", "?") + days + (does.empty() ? "" : ": " + does));
        }
    if(const json* tr = jget(root, "transfers"); tr && tr->is_array() && !tr->empty()) {
        std::vector<std::string> names;
        std::vector<TransferItem> items;
        for(const json& t : *tr) { TransferItem it; if(t.is_object() && jbool(t, "enabled", true) && transfer_parse(t, it)) { items.push_back(it); c.settings["transfers"].push_back(t); } }
        const std::vector<std::string> ring = transfer_rings(items);
        for(const TransferItem& it : items) {
            if(std::find(ring.begin(), ring.end(), it.name) != ring.end()) continue;          // (a ring is not run)
            if(!tag_names.empty() && (!tag_names.count(it.from) || !tag_names.count(it.to))) continue;                 // (nor one with a tag that is not there)
            names.push_back(it.from + " > " + it.to);
        }
        if(!names.empty()) c.automatic.push_back(std::to_string(names.size()) + " transfer(s) copy values from tag to tag: " + some(names));
    }
    // values moved without a device: the "simulation" section and "sim" drivers write tags on a timer
    {
        std::vector<std::string> names;
        const json* sim = jget(root, "simulation");
        if(sim && sim->is_object() && jbool(*sim, "enabled", true))
            if(const json* it = jget(*sim, "items"); it && it->is_array()) for(const json& x : *it) if(x.is_object()) names.push_back(jstr(x, "tag", "?"));
        if(const json* dl = jget(root, "drivers"); dl && dl->is_array())
            for(const json& d : *dl) if(d.is_object() && lower(jstr(d, "type", "")) == "sim" && jbool(d, "enabled", true))
                for(const char* k : { "items", "tags" }) if(const json* it = jget(d, k); it && it->is_array())
                    for(const json& x : *it) names.push_back(x.is_string() ? x.get<std::string>() : jstr(x, "tag", "?"));
        if(!names.empty()) c.automatic.push_back(std::to_string(names.size()) + " simulated value(s) change by themselves: " + some(names));
        // (the line names four of them: which tags are moved, and how far, is part of what is agreed to - review 5)
        if(!names.empty()) {
            if(sim && sim->is_object() && jbool(*sim, "enabled", true)) c.settings["simulation"].push_back(*sim);
            if(const json* dl = jget(root, "drivers"); dl && dl->is_array())
                for(const json& d : *dl) if(d.is_object() && lower(jstr(d, "type", "")) == "sim" && jbool(d, "enabled", true)) c.settings["simulation"].push_back(d);
        }
    }

    // ---- what a scan does (a reader on the device: nobody has to be at the screen)
    if(const json* sc = jget(root, "scanner"); sc && sc->is_object() && jbool(*sc, "enabled", true))
        if(const json* a = jget(*sc, "on_scan")) {
            c.settings["scanner"] = *sc;
            const std::string does = what_action_does(*a);
            if(!does.empty()) c.automatic.push_back("a scanned code (barcode, card): " + does);
        }

    // ---- the scripts the actions carry: of a button, of a schedule, of the scanner - every action anywhere in the
    // project, found as the runtime finds it (they are code, too; a schedule's { "action": "Script", "code": ... }
    // was run and neither listed nor in the fingerprint: review 4 SEC11)
    {
        int n = inline_scripts(root, &c.code);
        if(!dir.empty())
            if(const json* screens = jget(root, "screens"); screens && screens->is_array())
                for(const json& s : *screens) {
                    if(!s.is_string() || !project_rel_path(s.get<std::string>())) continue;     // (nothing outside the project is read)
                    std::string text;
                    if(!read_text(fs::u8path(dir) / fs::u8path(s.get<std::string>()), text)) continue;
                    const json def = parse_json_text(text);
                    if(!def.is_discarded()) n += inline_scripts(def, &c.code);
                }
        if(n) c.automatic.push_back(std::to_string(n) + " script(s) in actions (of a button, a schedule, a scan) run with them and can write any tag");
    }

    // ---- how far a value may go: the limits of the tags the drivers above speak of (max 100 made 10000 is
    // another project for the machine)
    if(const json* tl = jget(root, "tags"); tl && tl->is_array() && c.settings.contains("drivers"))
        for(const json& t : *tl) {
            if(!t.is_object() || (!t.contains("min") && !t.contains("max"))) continue;
            const std::string name = jstr(t, "name", "");
            if(!all_tags && !driver_tags.count(name)) continue;
            c.settings["limits"].push_back(json{ { "tag", name }, { "min", t.contains("min") ? t["min"] : json() }, { "max", t.contains("max") ? t["max"] : json() } });
        }
    return c;
}

bool project_capabilities_of(const std::string& project_json, ProjectCapabilities& out, std::string* error)
{
    std::string text;
    const fs::path p = fs::u8path(project_json);
    if(!read_text(p, text)) { if(error) *error = "cannot read " + project_json; return false; }
    const json root = parse_json_text(text);
    if(root.is_discarded() || !root.is_object()) { if(error) *error = project_json + " is not valid JSON"; return false; }
    // (a project named without a folder - "project.json" in the current one: its folder is ".", not none - the screens
    // and a project.local.json were not looked at)
    out = project_capabilities(root, p.has_parent_path() ? p.parent_path().u8string() : std::string("."));
    return true;
}

std::vector<AccessChange> install_access_changes(const std::string& running_project_json, const ProjectCapabilities& next, bool clear_local)
{
    const fs::path p = fs::u8path(running_project_json);
    std::string text;
    json root = json::object();
    if(read_text(p, text)) if(json r = parse_json_text(text); r.is_object()) root = std::move(r);
    json local_users;
    if(read_text((p.has_parent_path() ? p.parent_path() : fs::path(".")) / "project.local.json", text))
        if(const json overlay = parse_json_text(text); overlay.is_object()) if(const json* lu = jget(overlay, "users")) local_users = *lu;
    const json* local = local_users.is_null() ? nullptr : &local_users;
    return access_changes(ProjectAccess::of(root, local), next.access(clear_local ? nullptr : local));
}

std::string access_question(const std::vector<AccessChange>& changes, size_t show)
{
    std::string out;
    size_t n = 0;
    for(const AccessChange& c : changes) {
        if(!c.wider) continue;
        if(n++ < show) out += (out.empty() ? "" : "\n") + c.text;
    }
    if(n > show) out += "\n... (+" + std::to_string(n - show) + " more)";
    return out;
}

json ProjectCapabilities::to_json() const
{
    return json{ { "devices", devices }, { "sends", sends }, { "listens", listens }, { "automatic", automatic },
                 { "local", local }, { "access", access().lines() }, { "unattended_writes", unattended_writes() }, { "fingerprint", fingerprint() } };
}

std::string ProjectCapabilities::fingerprint() const
{
    json j{ { "devices", devices }, { "sends", sends }, { "listens", listens }, { "automatic", automatic } };
    if(!code.empty()) j["code"] = code;                          // (no code: the fingerprint of earlier versions stays)
    if(!writes.empty()) j["writes"] = writes;
    if(!settings.empty()) j["settings"] = settings;
    if(!local.empty()) j["local"] = local;                       // (asked about again when such a file appears)
    const std::string s = json_text(j);                          // (a script file that is not UTF-8: dump() throws)
    unsigned char h[32];
    mbedtls_sha256(reinterpret_cast<const unsigned char*>(s.data()), s.size(), h, 0);
    static const char* hex = "0123456789abcdef";
    std::string out;
    for(unsigned char b : h) { out += hex[b >> 4]; out += hex[b & 15]; }
    return out;
}

std::string ProjectCapabilities::text() const
{
    std::string out;
    auto section = [&](const char* title, const std::vector<std::string>& items) {
        out += std::string(title) + "\n";
        if(items.empty()) out += "  (nothing)\n";
        for(const std::string& i : items) out += "  - " + i + "\n";
    };
    section("Writes to devices", devices);
    section("Sends data out", sends);
    section("Opens ports for others", listens);
    section("Runs by itself", automatic);
    if(!local.empty()) section("Settings that came with the folder", local);
    section("Who may operate the device", access().lines());
    if(unattended_writes()) out += "! It writes to devices and runs things by itself: values can reach a device without anybody at the screen.\n";
    if(empty() && local.empty()) out += "This project only draws screens: it writes to no device, sends nothing, opens no port and runs nothing by itself.\n";
    out += "fingerprint " + fingerprint().substr(0, 16) + "\n";
    return out;
}

std::string ProjectCapabilities::brief() const
{
    if(empty()) return "It only draws screens.";
    std::string out;
    auto line = [&](const char* title, const std::vector<std::string>& items) {
        if(items.empty()) return;
        out += std::string(title) + ": " + items[0] + (items.size() > 1 ? " (+" + std::to_string(items.size() - 1) + " more)" : "") + "\n";
    };
    line("Writes to", devices);
    line("Sends", sends);
    line("Opens", listens);
    line("By itself", automatic);
    if(!out.empty() && out.back() == '\n') out.pop_back();
    return out;
}

} // namespace hml
