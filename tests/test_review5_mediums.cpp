// Review 5 (issue #434), the medium findings that were each "one place forgot": "write_ranges" read by every driver on
// its own (MD1), the known keys of `--check` in a list per part - or none (FR11), the runtime's own tags made after
// those who name them (FR11), the widgets a template adds not counted (FR12), System > Driver taking any number (U2),
// the "No connection" alarm in the language of the start (U3), PINs that are tried first (MD5), the scanner writing a
// tag of a PLC that is away. Each test walks all the places of its kind.
#include <doctest.h>
#include "alarm_view.hpp"
#include "capabilities.hpp"
#include "check.hpp"
#include "check_internal.hpp"
#include "driver.hpp"
#include "jsonutil.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "scanner.hpp"
#include "system_i18n.hpp"
#include "system_settings.hpp"
#include "users.hpp"
#include "util.hpp"
#include "write_watch.hpp"
#include "temp_dir.hpp"

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

struct TempDir {
    hmltest::TempDir tmp{ "hml_review5a_test" };
    fs::path dir = tmp.path();
    TempDir()
    {
        fs::create_directories(dir / "screens");
    }
    std::string write(const std::string& rel, const std::string& text)
    {
        std::ofstream f(dir / rel, std::ios::binary);
        f << text;
        return (dir / rel).generic_string();
    }
    // what `hml_runtime --check` says of the files (without the part that loads the project)
    std::string check()
    {
        std::string all;
        for(const CheckProblem& p : check_project((dir / "project.json").generic_string())) all += p.line() + "\n";
        return all;
    }
};

std::mutex g_mu;
std::vector<std::string> g_log;
void capture(LogLevel level, const std::string& msg)
{
    if(level == LogLevel::Info) return;
    std::lock_guard<std::mutex> l(g_mu);
    g_log.push_back(msg);
}
struct LogCapture {
    LogCapture() { { std::lock_guard<std::mutex> l(g_mu); g_log.clear(); } set_log_sink(capture); }
    ~LogCapture() { set_log_sink(nullptr); }
    int count(const std::string& part) const
    {
        std::lock_guard<std::mutex> l(g_mu);
        int n = 0;
        for(const std::string& m : g_log) if(m.find(part) != std::string::npos) n++;
        return n;
    }
    bool has(const std::string& part) const { return count(part) > 0; }
    std::string all() const { std::lock_guard<std::mutex> l(g_mu); std::string s; for(const auto& m : g_log) s += m + "\n"; return s; }
};

bool in(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

// The system screens in a language for as long as this lives (English again afterwards: the tests after this one
// must not inherit it).
struct Language {
    explicit Language(const char* lang) { set_system_language(lang); }
    ~Language() { set_system_language("en"); }
};

// A PLC driver without a PLC: its connection is what the test says.
class FakePlc final : public Driver {
public:
    explicit FakePlc(const char* name) { set_name(name); link_set(false); }
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    void link(bool on) { link_set(on); }
    // a PLC that takes what it is written and is read at it at once (a tag it reads shows what is read: #483)
    void holds(Tag* t)
    {
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this && accept_write(tag, v)) tag.set_from_device(v, this); }, true);
    }
};

} // namespace

// ================================================================ MD1: "write_ranges", one reading for every driver

TEST_CASE("write_ranges: every driver that has it reads it the same way - missing, a list, a text, a number, an empty list, a bad range (review 5, MD1)" * doctest::test_suite("safety"))
{
    struct Kind { const char* type; const char* row; const char* good; const char* bad; };
    // (every type of DriverRegistry::register_builtins that writes addresses of a PLC, with its second names)
    const Kind kinds[] = {
        { "modbus_tcp", R"({ "tag": "a", "area": "holding", "addr": 5 })", "holding:0-9", "holding:9-0" },
        { "modbus_rtu", R"({ "tag": "a", "area": "holding", "addr": 5 })", "holding:0-9", "input:0-9" },
        { "modbus_ascii", R"({ "tag": "a", "area": "coil", "addr": 5 })", "coil:0-9", "coil:0-70000" },
        { "slmp", R"({ "tag": "a", "addr": "D5" })", "D0-D9", "D9-D0" },
        { "fins", R"({ "tag": "a", "addr": "D5" })", "D0-D9", "D0-W9" },
        { "s7", R"({ "tag": "a", "addr": "DB1.DBW0" })", "DB1.DBB0-DB1.DBB9", "MB9-MB0" },
        { "enip", R"({ "tag": "a", "addr": "Setpoint" })", "Setpoint", "1abc" },
        { "ethernet_ip", R"({ "tag": "a", "addr": "Setpoint" })", "Set*", "A-B" },
    };
    struct Form { const char* what; json value; bool there; bool writes; int problems; };
    TempDir d;                                                   // (one folder for all of them)
    Runtime rt;
    rt.tag("a", TagType::Int);
    for(const Kind& k : kinds) {
        const Form forms[] = {
            { "missing", json(), false, true, 0 },
            { "a list", json::array({ k.good }), true, true, 0 },
            { "a list with a mistake in it", json::array({ k.bad, k.good }), true, true, 1 },
            { "a text", json(k.good), true, false, 1 },
            { "a number", json(5), true, false, 1 },
            { "an object", json::object({ { "from", 0 } }), true, false, 1 },
            { "an empty list", json::array(), true, false, 1 },
            { "a bad range", json::array({ k.bad }), true, false, 2 },
            { "a list of what is no text", json::array({ 5, true }), true, false, 3 },
        };
        REQUIRE(write_range_kind(k.type) != nullptr);
        for(const Form& f : forms) {
            const std::string type = k.type, form = f.what;
            CAPTURE(type);
            CAPTURE(form);
            json cfg = { { "type", k.type }, { "host", "127.0.0.1" }, { "map", json::array({ json::parse(k.row) }) } };
            if(f.there) cfg["write_ranges"] = f.value;

            // ---- the one function
            const WriteRanges wr = read_write_ranges(cfg, *write_range_kind(k.type));
            CHECK(wr.limited == f.there);
            CHECK(wr.nothing() == !f.writes);
            CHECK(static_cast<int>(wr.problems.size()) == f.problems);

            // ---- the driver itself: what it says when it reads its settings, and whether the row is written
            {
                LogCapture log;
                const json arr = json::array({ cfg });
                rt.drivers.check(&arr);
                CHECK_MESSAGE(log.has("is not written (outside \"write_ranges\")") == !f.writes, log.all());
                CHECK_MESSAGE(log.count("write_ranges") == f.problems + (f.writes ? 0 : 1), log.all());
                if(!f.writes) CHECK_MESSAGE(log.has("nothing can be written"), log.all());
            }

            // ---- --check: said with the driver's place; "no write_ranges" only when the key is not there
            {
                const json project = { { "start_screen", "m" }, { "tags", json::array({ { { "name", "a" }, { "type", "int" } } }) }, { "drivers", json::array({ cfg }) },
                                       { "screens", json::array({ { { "name", "m" }, { "children", json::array() } } }) } };
                d.write("project.json", project.dump());
                const std::string said = d.check();
                CHECK_MESSAGE(in(said, "no write_ranges") == !f.there, said);
                CHECK_MESSAGE(in(said, "nothing can be written") == !f.writes, said);
                int lines = 0;
                for(size_t at = said.find("write_ranges"); at != std::string::npos; at = said.find("write_ranges", at + 1)) lines++;
                CHECK_MESSAGE(lines == (f.there ? f.problems : 1), said);

                // ---- --capabilities: a row that cannot be written is not offered as one the project writes
                const ProjectCapabilities caps = project_capabilities(project);
                CHECK_MESSAGE(caps.devices.empty() == !f.writes, caps.text());
            }
        }
    }
    // (a driver that has none)
    for(const char* type : { "sim", "mqtt", "opcua_server", "opcua_client", "" }) CHECK(write_range_kind(type) == nullptr);
}

TEST_CASE("drivers: the numbers among their settings come from one table - what is outside is said and not used as it is (review 5, U2)" * doctest::test_suite("safety"))
{
    // the table: every key with a range, for every type that reads it
    for(const char* type : { "modbus_tcp", "modbus_rtu", "modbus_ascii", "slmp", "fins", "s7", "enip", "ethernet_ip", "mqtt", "opcua_server", "opcua_client" }) {
        CAPTURE(type);
        const DriverNumberRange* port = driver_number_range(type, "port");
        REQUIRE(port);
        CHECK(port->has(1));
        CHECK(port->has(65535));
        CHECK_FALSE(port->has(0));
        CHECK_FALSE(port->has(65536));
        CHECK_FALSE(port->has(99999));
        CHECK_FALSE(port->has(502.5));
        CHECK(port->text() == "1 .. 65535");
        const DriverNumberRange* poll = driver_number_range(type, "poll_ms");
        REQUIRE(poll);
        CHECK_FALSE(poll->has(-1));
        CHECK_FALSE(poll->has(0));
        CHECK(poll->has(10));
        CHECK(driver_number_range(type, "host") == nullptr);
        CHECK(driver_number_range(type, "scale") == nullptr);
    }
    CHECK(driver_number_range("modbus_tcp", "timeout_ms")->has(1));
    CHECK_FALSE(driver_number_range("slmp", "timeout_ms")->has(10));
    CHECK(driver_number_range("slmp", "timeout_ms")->has(50));
    CHECK_FALSE(driver_number_range("modbus_rtu", "unit_id")->has(248));
    CHECK(driver_number_range("modbus_tcp", "unit_id")->has(255));             // (review 5, Q3: the usual unit id of a device addressed by IP alone)
    CHECK(driver_number_range("slmp", "unit_id") == nullptr);

    // what a driver uses: the value, the nearest allowed one, or - a port - its default; said when it is not the value
    const json cfg = json::parse(R"({ "port": 99999, "poll_ms": -1, "timeout_ms": 250, "keepalive_s": 2.5, "text": "x" })");
    LogCapture log;
    CHECK(driver_number(cfg, "modbus_tcp", "port", 502) == 502);
    CHECK(driver_address_problem(cfg, "modbus_tcp") == "port 99999 is not a whole number 1 .. 65535");      // (an address: the driver is not started)
    CHECK(driver_number(cfg, "slmp", "poll_ms", 200) == 10);
    CHECK(log.has("slmp: poll_ms -1 is not"));
    CHECK(driver_number(cfg, "mqtt", "keepalive_s", 30) == 5);
    const int said = log.count(" is not ");
    CHECK(driver_number(cfg, "s7", "timeout_ms", 1000) == 250);          // (inside: as it is, and nothing is said)
    CHECK(driver_number(cfg, "s7", "rack", 0) == 0);                     // (not there: the default)
    CHECK(driver_number(json::parse(R"({ "port": 5020 })"), "fins", "port", 9600) == 5020);
    CHECK(log.count(" is not ") == said);

    // --check says the same, of the same table
    TempDir d;
    d.write("project.json", R"json({ "start_screen": "m", "tags": [ { "name": "a", "type": "int" } ], "screens": [ { "name": "m", "children": [] } ],
        "drivers": [ { "type": "slmp", "name": "plc", "host": "h", "port": 99999, "poll_ms": 5, "timeout_ms": 70000, "station": 300, "write_ranges": [ "D0-D9" ], "map": [ { "tag": "a", "addr": "D0" } ] },
                     { "type": "mqtt", "name": "broker", "host": "b", "tls": false, "port": 1883, "keepalive_s": 1, "reconnect_ms": 5 } ] })json");
    // (an address is a problem: the driver is not started. A time is brought to the nearest one, as ever: advice -
    // review 5, Q3)
    std::vector<CheckProblem> advice;
    std::string c;
    for(const CheckProblem& p : check_project((d.dir / "project.json").generic_string(), nullptr, nullptr, &advice)) c += p.line() + "\n";
    for(const CheckProblem& p : advice) c += "advice: " + p.line() + "\n";
    for(const char* want : { "\nproject.json: drivers[0] (plc): port 99999: 1 .. 65535", "advice: project.json: drivers[0] (plc): poll_ms 5: 10 .. 4294967295 (a whole number) - 10 is used",
                             "advice: project.json: drivers[0] (plc): timeout_ms 70000: 50 .. 60000 (a whole number) - 60000 is used",
                             "\nproject.json: drivers[0] (plc): station 300: 0 .. 255", "advice: project.json: drivers[1] (broker): keepalive_s 1: 5 .. 3600 (a whole number) - 5 is used",
                             "advice: project.json: drivers[1] (broker): reconnect_ms 5: 100 .. 30000 (a whole number) - 100 is used" }) {
        CAPTURE(want);
        CHECK_MESSAGE(in("\n" + c, want), c);
    }
}

// ================================================================ FR11: the known keys, one table

TEST_CASE("check: a misspelled key is said in every section, every driver, every table and the objects of a widget (review 5, FR11)" * doctest::test_suite("maintainability"))
{
    struct Case { const char* where; const char* project; const char* screen; const char* want; };
    const Case cases[] = {
        // ---- the rows of the device drivers ("acess": "ro": the row stayed writable, and was said for Modbus only)
        { "slmp row", R"("drivers": [ { "type": "slmp", "host": "h", "write_ranges": [ "D0-D9" ], "map": [ { "tag": "a", "addr": "D0", "acess": "ro" } ] } ])", "", "drivers[0] (slmp): map[0]: unknown key \"acess\"" },
        { "fins row", R"("drivers": [ { "type": "fins", "host": "h", "write_ranges": [ "D0-D9" ], "map": [ { "tag": "a", "addr": "D0", "acess": "ro" } ] } ])", "", "drivers[0] (fins): map[0]: unknown key \"acess\"" },
        { "s7 row", R"("drivers": [ { "type": "s7", "host": "h", "write_ranges": [ "MB0-MB9" ], "map": [ { "tag": "a", "addr": "MW0", "acess": "ro" } ] } ])", "", "drivers[0] (s7): map[0]: unknown key \"acess\"" },
        { "enip row", R"("drivers": [ { "type": "enip", "host": "h", "write_ranges": [ "A" ], "map": [ { "tag": "a", "addr": "A", "acess": "ro" } ] } ])", "", "drivers[0] (enip): map[0]: unknown key \"acess\"" },
        { "ethernet_ip row", R"("drivers": [ { "type": "ethernet_ip", "host": "h", "write_ranges": [ "A" ], "map": [ { "tag": "a", "addr": "A", "swap_words": true } ] } ])", "", "map[0]: unknown key \"swap_words\"" },
        { "modbus row", R"("drivers": [ { "type": "modbus_tcp", "host": "h", "write_ranges": [ "holding:0-9" ], "map": [ { "tag": "a", "addr": 0, "lenght": 2 } ] } ])", "", "map[0]: unknown key \"lenght\"" },
        { "opcua_client row", R"("drivers": [ { "type": "opcua_client", "endpoint": "opc.tcp://h:4840", "map": [ { "tag": "a", "nod": "ns=2;s=A" } ] } ])", "", "map[0]: unknown key \"nod\"" },
        { "opcua_server tags", R"("drivers": [ { "type": "opcua_server", "tags": [ { "tag": "a", "acess": "ro" } ] } ])", "", "tags[0]: unknown key \"acess\"" },
        { "opcua (the server's second name)", R"("drivers": [ { "type": "opcua", "tags": [ { "tag": "a", "acess": "ro" } ] } ])", "", "tags[0]: unknown key \"acess\"" },
        { "mqtt publish", R"("drivers": [ { "type": "mqtt", "host": "h", "publish": [ { "tag": "a", "topc": "x" } ] } ])", "", "publish[0]: unknown key \"topc\"" },
        { "mqtt subscribe", R"("drivers": [ { "type": "mqtt", "host": "h", "subscribe": [ { "tag": "a", "retain": true } ] } ])", "", "subscribe[0]: unknown key \"retain\"" },
        { "sim items", R"("drivers": [ { "type": "sim", "items": [ { "tag": "a", "mod": "sine" } ] } ])", "", "items[0]: unknown key \"mod\"" },
        // ---- the settings of the drivers themselves
        { "modbus_tcp", R"("drivers": [ { "type": "modbus_tcp", "host": "h", "pol_ms": 100, "map": [] } ])", "", "drivers[0] (modbus_tcp): unknown key \"pol_ms\"" },
        { "modbus_rtu", R"("drivers": [ { "type": "modbus_rtu", "device": "COM4", "bauds": 9600, "map": [] } ])", "", "unknown key \"bauds\"" },
        { "modbus_ascii", R"("drivers": [ { "type": "modbus_ascii", "device": "COM4", "frame": "3e", "map": [] } ])", "", "unknown key \"frame\"" },
        { "slmp", R"("drivers": [ { "type": "slmp", "host": "h", "frme": "4e", "map": [] } ])", "", "unknown key \"frme\"" },
        { "fins", R"("drivers": [ { "type": "fins", "host": "h", "dest_nod": 3, "map": [] } ])", "", "unknown key \"dest_nod\"" },
        { "s7", R"("drivers": [ { "type": "s7", "host": "h", "rak": 0, "map": [] } ])", "", "unknown key \"rak\"" },
        { "enip", R"("drivers": [ { "type": "enip", "host": "h", "rack": 0, "map": [] } ])", "", "unknown key \"rack\"" },
        { "mqtt", R"("drivers": [ { "type": "mqtt", "host": "h", "keepalive": 30 } ])", "", "unknown key \"keepalive\"" },
        { "opcua_client", R"("drivers": [ { "type": "opcua_client", "endpoint": "opc.tcp://h:4840", "host": "h", "map": [] } ])", "", "unknown key \"host\"" },
        { "opcua_server", R"("drivers": [ { "type": "opcua_server", "prt": 4840 } ])", "", "unknown key \"prt\"" },
        // ---- the sections
        { "scripts", R"("scripts": [ { "name": "s", "code": "", "enabld": false } ])", "", "scripts[0] (s): unknown key \"enabld\"" },
        { "recipes", R"("recipes": { "verfy_ms": 500, "books": [] })", "", "recipes: unknown key \"verfy_ms\"" },
        { "recipes.books", R"("recipes": { "books": [ { "name": "b", "itms": [] } ] })", "", "recipes.books[0] (b): unknown key \"itms\"" },
        { "recipes.books.items", R"("recipes": { "books": [ { "name": "b", "items": [ { "tag": "a", "unt": "kg" } ] } ] })", "", "items[0]: unknown key \"unt\"" },
        { "recipes.books.recipes", R"("recipes": { "books": [ { "name": "b", "items": [ "a" ], "recipes": [ { "name": "r", "vals": {} } ] } ] })", "", "recipes[0]: unknown key \"vals\"" },
        { "recipes.messages", R"("recipes": { "books": [], "messages": { "writen": "x" } })", "", "recipes.messages: unknown key \"writen\"" },
        { "key_management", R"("key_management": { "prt": 4855 })", "", "key_management: unknown key \"prt\"" },
        { "font", R"("font": { "fil": "x.ttf" })", "", "font: unknown key \"fil\"" },
        { "display.touch", R"("display": { "width": 800, "height": 480, "touch": { "jiter": 12 } })", "", "display.touch: unknown key \"jiter\"" },
        { "simulation", R"("simulation": { "enabld": true, "items": [ { "tag": "a" } ] })", "", "simulation: unknown key \"enabld\"" },
        { "simulation.items", R"("simulation": { "items": [ { "tag": "a", "perid_ms": 5 } ] })", "", "items[0]: unknown key \"perid_ms\"" },
        { "data_log.groups", R"("data_log": { "groups": [ { "name": "g", "tags": [ "a" ], "intervall_ms": 5 } ] })", "", "data_log.groups[0]: unknown key \"intervall_ms\"" },
        { "alarms.items", R"("alarms": { "items": [ { "name": "x", "tag": "a", "condition": "gt", "value": 1, "message": "m", "delay": 5 } ] })", "", "unknown key \"delay\"" },
        { "comm_alarm", R"("alarms": {}, "drivers": [ { "type": "slmp", "host": "h", "map": [], "comm_alarm": { "severty": "info" } } ])", "", "comm_alarm: unknown key \"severty\"" },
        { "mail", R"("mail": { "host": "h", "to": "a@b.c", "from": "x@b.c", "sped": 1 })", "", "mail: unknown key \"sped\"" },
        { "schedules", R"("schedules": [ { "name": "s", "at": "06:00", "do": { "action": "back" }, "evry": 1 } ])", "", "unknown key \"evry\"" },
        { "transfers", R"("transfers": [ { "name": "t", "from": "a", "to": "b", "sped": 1 } ])", "", "unknown key \"sped\"" },
        { "sound", R"("sound": { "loud": 1 })", "", "sound: unknown key \"loud\"" },
        { "screen_saver", R"("screen_saver": { "after": 60 })", "", "screen_saver: unknown key \"after\"" },
        { "remote", R"("remote": { "veiw_only": true })", "", "remote: unknown key \"veiw_only\"" },
        { "locale", R"("locale": { "dat": "dmy" })", "", "locale: unknown key \"dat\"" },
        { "scanner", R"("scanner": { "tg": "a" })", "", "scanner: unknown key \"tg\"" },
        { "uploads", R"("alarms": {}, "uploads": [ { "name": "u", "url": "https://x.example/", "logs": [ "alarms" ], "sped": 1 } ])", "", "unknown key \"sped\"" },
        { "tags", R"("locale": {})", "", "" },                      // (placeholder: the tags of the base have none; see below)
        // ---- the objects of a widget
        { "chart series", "", R"({ "type": "chart", "series": [ { "tag": "a", "colour": "#f00" } ] })", "series[0]: unknown key \"colour\"" },
        { "trend tags", R"("data_log": { "groups": [ { "name": "g", "tags": [ "a" ] } ] })", R"({ "type": "trend", "group": "g", "tags": [ { "tag": "a", "lable": "A" } ] })", "tags[0]: unknown key \"lable\"" },
        { "trend labels", R"("data_log": { "groups": [ { "name": "g", "tags": [ "a" ] } ] })", R"({ "type": "trend", "group": "g", "labels": { "nw": "Now" } })", "labels: unknown key \"nw\"" },
        { "table columns", "", R"({ "type": "table", "columns": [ { "titel": "A" } ], "rows": [] })", "columns[0]: unknown key \"titel\"" },
        { "table cell", "", R"({ "type": "table", "columns": [ "A" ], "rows": [ [ { "tag": "a", "colour": "#f00" } ] ] })", "rows[0][0]: unknown key \"colour\"" },
        { "meter zones", "", R"({ "type": "meter", "bind": "a", "zones": [ { "form": 0, "to": 5, "color": "#f00" } ] })", "zones[0]: unknown key \"form\"" },
        { "xy_chart series", "", R"({ "type": "xy_chart", "x_tag": "a", "y_tag": "b", "series": [ { "x_tag": "a", "y_tag": "b", "width": 2 } ] })", "series[0]: unknown key \"width\"" },
        { "alarm_list labels", R"("alarms": {})", R"({ "type": "alarm_list", "labels": { "emtpy": "None", "severity.critical": "!" } })", "labels: unknown key \"emtpy\"" },
        { "alarm_banner labels", R"("alarms": {})", R"({ "type": "alarm_banner", "labels": { "idel": "None" } })", "labels: unknown key \"idel\"" },
        { "alarm_summary labels", R"("alarms": {})", R"({ "type": "alarm_summary", "labels": { "cnt": "N" } })", "labels: unknown key \"cnt\"" },
        { "recipe_table labels", R"("recipes": { "books": [ { "name": "b", "items": [ "a" ] } ] })", R"({ "type": "recipe_table", "book": "b", "labels": { "writ": "W" } })", "labels: unknown key \"writ\"" },
        { "bind", "", R"({ "type": "label", "bind": { "text": { "tag": "a", "fmt": "%d" } } })", "unknown key \"fmt\"" },
    };
    TempDir d;                                                   // (one folder for all of them)
    for(const Case& k : cases) {
        const std::string where = k.where;
        CAPTURE(where);
        if(!*k.want) continue;
        const std::string screen = *k.screen ? k.screen : R"({ "type": "label", "text": "x" })";
        d.write("project.json", std::string(R"({ "start_screen": "m", "tags": [ { "name": "a", "type": "int" }, { "name": "b", "type": "int" } ], )") + (*k.project ? std::string(k.project) + ", " : "")
                                + R"("screens": [ { "name": "m", "children": [ )" + screen + " ] } ] }");
        const std::string said = d.check();
        CHECK_MESSAGE(in(said, k.want), said);
        // ... and the same place written right has nothing of the kind to say (the label "severity.<name>" of an alarm list too)
        int unknown = 0;
        for(size_t at = said.find("unknown key"); at != std::string::npos; at = said.find("unknown key", at + 1)) unknown++;
        CHECK_MESSAGE(unknown == 1, said);
    }
}

TEST_CASE("check: every key the designer writes for a driver - its fields, the columns of its tables - is one the check knows (review 5, FR11)" * doctest::test_suite("maintainability"))
{
    const json& drivers = schema()["drivers"];
    REQUIRE(drivers.is_object());
    TempDir dir;                                                 // (one folder for all of them)
    // (every type the runtime starts: src/driver.cpp register_builtins)
    for(const char* type : { "sim", "modbus_tcp", "modbus_rtu", "modbus_ascii", "slmp", "fins", "s7", "enip", "ethernet_ip", "mqtt", "opcua_server", "opcua", "opcua_client" }) {
        CAPTURE(type);
        REQUIRE(drivers.contains(type));
        REQUIRE(driver_known_keys(type) != nullptr);
        json d = { { "type", type } };
        for(const json& k : drivers[type]["keys"]) if(!d.contains(k.get<std::string>())) d[k.get<std::string>()] = "x";
        const json& tables = drivers[type]["tables"];
        for(auto t = tables.begin(); t != tables.end(); ++t) {
            REQUIRE(driver_known_keys(type, t.key()) != nullptr);
            json row = json::object();
            for(const json& c : t.value()) row[c.get<std::string>()] = "x";
            d[t.key()] = json::array({ row });
        }
        dir.write("project.json", json({ { "start_screen", "m" }, { "tags", json::array({ { { "name", "x" }, { "type", "int" } } }) }, { "drivers", json::array({ d }) },
                                          { "screens", json::array({ { { "name", "m" }, { "children", json::array() } } }) } }).dump());
        const std::string said = dir.check();
        CHECK_MESSAGE(!in(said, "unknown key"), said);
    }
    // the word order of 32-bit values: a setting of the driver (a default for its rows) and of a row - where the driver
    // has words of 16 bits (review 5, FR10: the designer offered it on the Modbus driver, the runtime read the rows only)
    for(const char* type : { "modbus_tcp", "modbus_rtu", "modbus_ascii", "slmp", "fins" }) {
        CAPTURE(type);
        CHECK(driver_known_keys(type)->count("swap_words") == 1);
        CHECK(driver_known_keys(type, "map")->count("swap_words") == 1);
    }
    for(const char* type : { "s7", "enip", "mqtt", "opcua_client" }) CHECK(driver_known_keys(type)->count("swap_words") == 0);
    // every place the check asks about has keys (a place that is not in the table would call every key unknown)
    for(const char* place : { "display", "display.touch", "theme", "font", "tags", "alarms", "alarms.items", "alarms.items.procedure", "alarms.items.procedure.steps",
                              "comm_alarm", "data_log", "data_log.groups", "operation_log", "system_log", "recipes", "recipes.books", "recipes.books.items",
                              "recipes.books.recipes", "recipes.messages", "scripts", "simulation", "simulation.items", "key_management", "screen_saver", "locale", "remote",
                              "mail", "mail.alarms", "uploads", "scanner", "transfers", "sound", "schedules", "bind", "chart.series", "trend.tags", "xy_chart.series",
                              "table.columns", "table.cell", "meter.zones", "alarm_list.labels", "alarm_summary.labels", "recipe_table.labels", "trend.labels" }) {
        CAPTURE(place);
        CHECK_FALSE(known_keys(place).empty());
    }
    // (the four logs: also the keys of the database they keep)
    for(const char* log : { "alarms", "data_log", "operation_log", "system_log" }) CHECK(known_keys(log).count("retention_days") == 1);
}

// ================================================================ FR11: the runtime's own tags, wherever a tag is

TEST_CASE("sys tags: a data log group, an alarm and a script trigger can name the runtime's own tags - they exist before those look them up; --check knows them (review 5, FR11)")
{
    Runtime rt;
    TempDir d;
    // (every sys. tag the README offers to a project's own data log, alarms and scripts)
    const std::vector<std::string> sys{ "sys.alarm.active", "sys.alarm.unacked", "sys.alarm.unchecked", "sys.alarm.shelved", "sys.alarm.flood", "sys.alarm.latest",
                                        "sys.alarm.latest_severity", "sys.comm.down", "sys.comm.drivers", "sys.comm.no_value", "sys.comm.no_value_tags", "sys.screen",
                                        "sys.recipe.status", "sys.recipe.oven.selected", "sys.recipe.oven.written", "sys.login.user", "sys.user.name", "sys.user.level",
                                        "sys.time", "sys.date", "sys.datetime", "sys.sim.active", "sys.health.uptime", "sys.lang", "sys.log.error" };
    json project = json::parse(R"json({ "start_screen": "m", "tags": [ { "name": "a", "type": "int" } ],
        "users": { "list": [ { "name": "admin", "level": 3, "pin": "4827" } ] },
        "recipes": { "books": [ { "name": "oven", "items": [ "a" ], "recipes": [ { "name": "r1", "values": { "a": 1 } } ] } ] },
        "alarms": { "items": [] }, "data_log": { "groups": [ { "name": "h", "interval_ms": 500, "tags": [] } ] },
        "scripts": [], "screens": [ { "name": "m", "children": [] } ] })json");
    int n = 0;
    for(const std::string& t : sys) {
        project["data_log"]["groups"][0]["tags"].push_back(t);
        project["alarms"]["items"].push_back({ { "name", "al" + std::to_string(n) }, { "tag", t }, { "condition", "eq" }, { "value", "never" }, { "message", "on " + t } });
        project["scripts"].push_back({ { "name", "tg" + std::to_string(n) }, { "trigger", "tag" }, { "tag", t }, { "code", "" } });
        project["screens"][0]["children"].push_back({ { "type", "label" }, { "bind", { { "text", t } } } });
        n++;
    }
    const std::string path = d.write("project.json", project.dump());

    std::vector<SysTagUse> uses;
    const std::vector<CheckProblem> problems = check_project(path, nullptr, &uses);
    for(const CheckProblem& p : problems) CHECK_MESSAGE(!in(p.line(), "unknown tag"), p.line());
    CHECK(uses.size() >= sys.size());                             // (the bindings; the logs, alarms and scripts look their tags up when the project is loaded)

    LogCapture log;
    Project p;
    REQUIRE(p.load(path));
    // (all of them are there once the project is loaded - before the logs start, before the scripts are read)
    for(const std::string& t : sys) { CAPTURE(t); CHECK(tags().find(t) != nullptr); }
    p.start_logs();
    REQUIRE(p.build_screens() == 1);
    rt.advance(50);
    CHECK_MESSAGE(!log.has("unknown tag"), log.all());
    // --check, which starts no watch of the connections: the documented sys.comm.* were "unknown tag"
    for(const CheckProblem& x : unknown_sys_tags(uses, [](const std::string& t) { return tags().find(t) != nullptr; })) FAIL_CHECK(x.line());
    // ... a name the runtime does not have is still said, and a recipe book the project does not have
    const std::vector<SysTagUse> wrong{ { "project.json", "x", "bind", "sys.alarm.activ", false }, { "project.json", "x", "bind", "sys.recipe.nobook.selected", false } };
    CHECK(unknown_sys_tags(wrong, [](const std::string& t) { return tags().find(t) != nullptr; }).size() == 2);
    // their types are the ones their parts give them
    CHECK(tags().find("sys.alarm.active")->type() == TagType::Int);
    CHECK(tags().find("sys.alarm.latest")->type() == TagType::String);
    CHECK(tags().find("sys.comm.down")->type() == TagType::Int);
    CHECK(tags().find("sys.screen")->get().str == "m");
    p.stop_logs();
    p.unload();
}

// ================================================================ FR12: what is built counts - the widgets of a template too

namespace {
json many(const char* type, int n)
{
    json list = json::array();
    for(int i = 0; i < n; i++) list.push_back({ { "type", type } });
    return list;
}
} // namespace

TEST_CASE("widget limits: the widgets a template adds count - in the runtime and in --check (review 5, FR12)" * doctest::test_suite("reliability"))
{
    SUBCASE("a screen that is too big only with its template is not built") {
        Runtime rt;
        LogCapture log;
        REQUIRE(ui().add_screen({ { "name", "tpl" }, { "children", many("label", 6000) } }, ""));
        REQUIRE(ui().add_screen({ { "name", "big" }, { "template", "tpl" }, { "children", many("label", 5000) } }, ""));
        REQUIRE(ui().add_screen({ { "name", "fits" }, { "template", "tpl" }, { "children", many("label", 4000) } }, ""));
        REQUIRE(ui().add_screen({ { "name", "plain" }, { "children", many("label", 3) } }, ""));
        // (a chain: "mid" is too big with "tpl", and "top" with "mid" and "tpl" - both go, "top" is not built without its template)
        REQUIRE(ui().add_screen({ { "name", "mid" }, { "template", "tpl" }, { "children", many("label", 4500) } }, ""));
        REQUIRE(ui().add_screen({ { "name", "top" }, { "template", "mid" }, { "children", many("label", 10) } }, ""));
        CHECK(ui().drop_overfull_screens() == std::vector<std::string>{ "big", "mid", "top" });
        CHECK(log.has("screen 'big' is not built: with the widgets of its template 'tpl' it has more than 10000 widgets"));
        CHECK(log.has("screen 'top' is not built: with the widgets of its template 'mid' it has more than 10000 widgets"));
        CHECK_FALSE(ui().show_screen("big", "none"));
        CHECK_FALSE(ui().show_screen("top", "none"));
        CHECK(ui().show_screen("fits", "none"));
        CHECK(ui().show_screen("plain", "none"));
        CHECK(ui().drop_overfull_screens().empty());
    }
    SUBCASE("--check counts what is built: too many, slow to open, the project as a whole") {
        TempDir d;
        json screens = json::array({ "screens/tpl.json", "screens/tpl2.json", "screens/big.json", "screens/fits.json", "screens/slow.json", "screens/alone.json" });
        d.write("screens/tpl.json", json({ { "name", "tpl" }, { "children", many("label", 6000) } }).dump());
        d.write("screens/tpl2.json", json({ { "name", "tpl2" }, { "children", many("numeric_display", 2500) } }).dump());
        d.write("screens/big.json", json({ { "name", "big" }, { "template", "tpl" }, { "children", many("label", 5000) } }).dump());
        d.write("screens/fits.json", json({ { "name", "fits" }, { "template", "tpl" }, { "children", many("label", 4000) } }).dump());
        d.write("screens/slow.json", json({ { "name", "slow" }, { "template", "tpl2" }, { "children", many("numeric_display", 2500) } }).dump());
        d.write("screens/alone.json", json({ { "name", "alone" }, { "children", many("numeric_display", 2500) } }).dump());
        d.write("project.json", json({ { "start_screen", "fits" }, { "tags", json::array() }, { "screens", screens } }).dump());
        const std::string said = d.check();
        CHECK_MESSAGE(in(said, "screens/big.json: the screen has more than 10000 widgets with those of its template \"tpl\": it is not built"), said);
        CHECK_MESSAGE(!in(said, "screens/fits.json: the screen has"), said);
        CHECK_MESSAGE(in(said, "screens/slow.json: the screen has 5000 widgets with those of its template \"tpl2\", 5000 of them data displays, text fields or meters: a Raspberry Pi 4 needs about 2.5 s"), said);
        CHECK_MESSAGE(!in(said, "screens/alone.json: the screen has"), said);        // (2500 of them alone: 1.25 s)
        CHECK_MESSAGE(!in(said, "screens/tpl2.json: the screen has"), said);
    }
    SUBCASE("the project's limit: a template counts in every screen that uses it") {
        TempDir d;
        json screens = json::array({ "screens/tpl.json" });
        d.write("screens/tpl.json", json({ { "name", "tpl" }, { "children", many("label", 9000) } }).dump());
        for(int i = 0; i < 11; i++) {
            const std::string name = "s" + std::to_string(i);
            d.write("screens/" + name + ".json", json({ { "name", name }, { "template", "tpl" }, { "children", many("label", 900) } }).dump());
            screens.push_back("screens/" + name + ".json");
        }
        d.write("project.json", json({ { "start_screen", "s0" }, { "tags", json::array() }, { "screens", screens } }).dump());
        const std::string said = d.check();          // 9000 + 11 x 9900 = 117 900 built; the files hold 18 900
        CHECK_MESSAGE(in(said, "the project has more than 100000 widgets (those of a template count in every screen that uses it)"), said);
    }
    SUBCASE("a ring of templates, a template that is a popup or is not there: counted as the runtime builds them - not at all") {
        TempDir d;
        d.write("screens/a.json", json({ { "name", "a" }, { "template", "b" }, { "children", many("label", 6000) } }).dump());
        d.write("screens/b.json", json({ { "name", "b" }, { "template", "a" }, { "children", many("label", 3000) } }).dump());
        d.write("screens/p.json", json({ { "name", "p" }, { "popup", true }, { "children", many("label", 9000) } }).dump());
        d.write("screens/c.json", json({ { "name", "c" }, { "template", "p" }, { "children", many("label", 2000) } }).dump());
        d.write("screens/e.json", json({ { "name", "e" }, { "template", "nowhere" }, { "children", many("label", 2000) } }).dump());
        d.write("project.json", json({ { "start_screen", "a" }, { "tags", json::array() }, { "screens", json::array({ "screens/a.json", "screens/b.json", "screens/p.json", "screens/c.json", "screens/e.json" }) } }).dump());
        const std::string said = d.check();
        CHECK_MESSAGE(!in(said, "the screen has more than"), said);         // a: 6000 + b 3000 (the ring ends there); c and e: their own
    }
}

// ================================================================ U2: System > Driver

TEST_CASE("System > Driver: a number outside what the driver takes is refused with the range, in the person's language, and the other entries stay (review 5, U2)" * doctest::test_suite("usability"))
{
    Runtime rt;
    TempDir d;
    Project p;
    REQUIRE(p.load(d.write("project.json", R"json({ "tags": [ { "name": "a", "type": "int" } ], "drivers": [
        { "type": "modbus_tcp", "name": "PLC", "host": "10.0.0.5", "port": 502, "unit_id": 1, "poll_ms": 200, "timeout_ms": 1000, "enabled": false, "map": [] } ] })json")));
    SystemSettings& sys = system_settings();
    REQUIRE(tags().find("sys.driver_plc.port"));
    auto set = [](const char* key, double v) { TagGuardPass person; tags().find(std::string("sys.driver_plc.") + key)->set_number(v, nullptr); };
    auto text = [](const char* key, const char* v) { TagGuardPass person; tags().find(std::string("sys.driver_plc.") + key)->set_string(v, nullptr); };
    auto status = [] { return tags().find("sys.driver_plc.status")->get().str; };
    const fs::path overlay = d.dir / "project.local.json";

    struct Wrong { const char* key; double value; const char* says; };
    for(const Wrong& w : { Wrong{ "port", 99999, "Port: 1 .. 65535 (a whole number)" }, Wrong{ "port", 0, "Port: 1 .. 65535 (a whole number)" },
                           Wrong{ "port", 502.5, "Port: 1 .. 65535 (a whole number)" }, Wrong{ "poll_ms", -1, "Poll interval (ms): 10 .. 4294967295 (a whole number)" },
                           Wrong{ "poll_ms", 0, "Poll interval (ms): 10 .. 4294967295 (a whole number)" }, Wrong{ "timeout_ms", 0, "Timeout (ms): 1 .. 4294967295 (a whole number)" },
                           Wrong{ "unit_id", 300, "Unit ID: 0 .. 255 (a whole number)" } }) {
        CAPTURE(w.key);
        CAPTURE(w.value);
        text("host", "192.168.0.9");                              // another entry, typed before the wrong one
        set(w.key, w.value);
        CHECK(sys.apply("driver_plc") == w.says);
        CHECK(status() == w.says);
        CHECK_FALSE(fs::exists(overlay));                         // nothing was kept
        CHECK(jnum(*p.driver_config("PLC"), "port", 0) == 502);   // the driver's settings are as they were
        CHECK(tags().find("sys.driver_plc.host")->get().str == "192.168.0.9");                    // what was typed is still there ...
        CHECK(tags().find(std::string("sys.driver_plc.") + w.key)->get_number() == doctest::Approx(w.value));   // ... the wrong entry too, to be corrected
        sys.refresh("driver_plc");                                // (the page as it is, for the next one)
    }
    // an address that is taken away
    text("host", "  ");
    CHECK(sys.apply("driver_plc") == "Host: an address is needed");
    CHECK_FALSE(fs::exists(overlay));
    sys.refresh("driver_plc");

    // in the language of the system screens (every one the runtime has)
    for(const char* lang : { "ja", "de", "zh" }) {
        CAPTURE(lang);
        Language l(lang);
        set("port", 99999);
        CHECK(sys.apply("driver_plc") == "Port: 1 .. 65535 (a whole number)");
        const std::string said = status();
        CHECK_MESSAGE(said != "Port: 1 .. 65535 (a whole number)", said);                // translated ...
        CHECK_MESSAGE(in(said, "1") , said);
        CHECK_MESSAGE(in(said, "65535"), said);                                          // ... with the range in it
        CHECK_MESSAGE(!in(said, "whole number"), said);
        for(const char* english : { "Poll interval (ms): 10 .. 4294967295 (a whole number)", "Host: an address is needed", "Port: a number is needed", "Scale: 0.5 .. 2" })
            CHECK_MESSAGE(sys_text_known(english, lang), english);
        sys.refresh("driver_plc");
    }

    // what is right is taken, as ever
    text("host", "192.168.0.9");
    set("port", 5020);
    set("poll_ms", 10);
    CHECK(sys.apply("driver_plc") == "");
    CHECK(status() == "Applied");
    REQUIRE(fs::exists(overlay));
    std::ifstream f(overlay);
    const json kept = json::parse(f);
    f.close();
    CHECK(kept["drivers"]["PLC"]["port"] == 5020.0);
    CHECK(kept["drivers"]["PLC"]["poll_ms"] == 10.0);
    CHECK(kept["drivers"]["PLC"]["host"] == "192.168.0.9");
    p.unload();
}

TEST_CASE("System > Mail: a refused Save keeps what was typed; a save fills the page again (#729)" * doctest::test_suite("usability"))
{
    Runtime rt;
    TempDir d;
    Project p;
    REQUIRE(p.load(d.write("project.json", R"json({ "mail": { "host": "smtp.invalid", "port": 587, "from": "hmi@example.com", "to": [ "shift@example.com" ], "enabled": false } })json")));
    SystemSettings& sys = system_settings();
    REQUIRE(tags().find("sys.mail.to"));
    auto text = [](const char* key, const char* v) { TagGuardPass person; tags().find(std::string("sys.mail.") + key)->set_string(v, nullptr); };
    auto field = [](const char* key) { return tags().find(std::string("sys.mail.") + key)->get().str; };
    text("username", "night");
    text("to", "not an address");
    CHECK(sys.apply("mail") != "Saved.");
    CHECK(field("username") == "night");                         // was emptied with the wrong address
    CHECK(field("to") == "not an address");                      // the wrong one, to be corrected
    text("to", "night@plant.example");
    CHECK(sys.apply("mail") == "Saved.");
    CHECK(field("to") == "night@plant.example");                 // (filled again: as saved)
}

// ================================================================ U3: the "No connection" alarm, in the language of now

TEST_CASE("alarms: \"No connection: <driver>\" is shown in the language of now, in whichever language it was made (review 5, U3)" * doctest::test_suite("usability"))
{
    // the text as the alarms make it when they are loaded: in the language of that moment
    std::vector<std::pair<std::string, std::string>> made;
    for(const std::string& lang : system_languages()) made.emplace_back(lang, sys_text_in(lang, "No connection") + ": plc");
    CHECK(made.size() == 4);
    CHECK(sys_text_in("en", "No connection") == "No connection");
    CHECK(sys_text_in("ja", "No connection") != "No connection");
    CHECK(system_language() == "en");                               // (asking for a text in a language changes nothing)
    for(const std::string& now : system_languages()) {
        Language l(now.c_str());
        for(const auto& [lang, message] : made) {
            CAPTURE(now);
            CAPTURE(lang);
            CHECK(alarm_message_shown("comm.plc", message) == sys_text("No connection") + ": plc");
        }
        // a message the project gave the alarm ("comm_alarm": { "message": ... }), another alarm, another driver: as they are
        CHECK(alarm_message_shown("comm.plc", "PLC is gone") == "PLC is gone");
        CHECK(alarm_message_shown("comm.plc", made[1].second + "!") == made[1].second + "!");
        CHECK(alarm_message_shown("comm.other", made[1].second) == made[1].second);
        CHECK(alarm_message_shown("temp_high", made[1].second) == made[1].second);
    }
    CHECK(system_language() == "en");
}

// ================================================================ MD5: a PIN that is tried first

TEST_CASE("users: a PIN that is tried first - the same digit, digits in a row, fewer than 4 - is a problem of --check unless the user says it is temporary (review 5, MD5)" * doctest::test_suite("security"))
{
    for(const char* weak : { "0000", "1111", "99999999", "1234", "0123", "4321", "9876", "7890", "0987", "23456789", "123", "", "12" }) { CAPTURE(weak); CHECK_FALSE(Users::weak_pin(weak).empty()); }
    for(const char* fine : { "4827", "9053", "1357", "1123", "1224", "2580", "112233", "1235", "0001" }) { CAPTURE(fine); CHECK(Users::weak_pin(fine).empty()); }

    TempDir d;
    auto check = [&](const char* users) {
        d.write("project.json", std::string(R"({ "start_screen": "m", "tags": [], "users": { "list": [ )") + users + R"( ] }, "screens": [ { "name": "m", "children": [] } ] })");
        std::vector<CheckProblem> advice;
        std::string all;
        for(const CheckProblem& p : check_project((d.dir / "project.json").generic_string(), nullptr, nullptr, &advice)) all += p.line() + "\n";
        for(const CheckProblem& p : advice) all += "advice: " + p.line() + "\n";
        return all;
    };
    const std::string weak = check(R"({ "name": "op", "level": 1, "pin": "1111" }, { "name": "admin", "level": 3, "pin": "0000" }, { "name": "mt", "level": 2, "pin": "1234" })");
    CHECK_MESSAGE(in(weak, "advice: project.json: users.list[0] (op): the PIN is one that is tried first (the same digit throughout)"), weak);
    CHECK_MESSAGE(in(weak, "advice: project.json: users.list[1] (admin): the PIN is one that is tried first"), weak);
    CHECK_MESSAGE(in(weak, "advice: project.json: users.list[2] (mt): the PIN is one that is tried first (digits in a row)"), weak);
    CHECK_MESSAGE(in(weak, "\"pin_temporary\": true"), weak);                   // ... and how to say that it is a first one
    CHECK_MESSAGE(!in("\n" + weak, "\nproject.json: users.list"), weak);          // advice, no problem: a device still installs such a project
    // said to be temporary: not a problem - said, so that it is changed
    const std::string temp = check(R"({ "name": "op", "level": 1, "pin": "1111", "pin_temporary": true }, { "name": "admin", "level": 3, "pin": "4827" })");
    CHECK_MESSAGE(!in(temp, "tried first"), temp);
    CHECK_MESSAGE(!in(temp, "unknown key"), temp);
    CHECK_MESSAGE(in(temp, "advice: project.json: users.list[0] (op): \"pin_temporary\": the PIN is a first one (the same digit throughout): change it on the device"), temp);
    CHECK_MESSAGE(!in(temp, "advice: project.json: users.list[1] (admin): \"pin_temporary\""), temp);
    // a PIN nobody guesses first, and one kept as its hash (which says nothing about the PIN): no problem
    const std::string fine = check((R"({ "name": "op", "level": 1, "pin": "9053" }, { "name": "admin", "level": 3, "pin_hash": ")" + UserSecret::make("0000").stored() + R"(" })").c_str());
    for(const std::string& line : { std::string("tried first"), std::string("unknown key") }) CHECK_MESSAGE(!in(fine, line), fine);
}

// ================================================================ the scanner writes its tag as every other writer

TEST_CASE("scanner: a code for a tag of a PLC that is away is not written - said on the screen, as every other write (review 5)" * doctest::test_suite("safety"))
{
    Runtime rt;
    Tag* lot = rt.tag("lot", std::string("old"));
    Tag* free_tag = rt.tag("free", std::string(""));
    auto plc = std::make_unique<FakePlc>("plc");
    FakePlc* raw = plc.get();
    drivers().add(std::move(plc));
    lot->set_device_driver("plc");
    raw->holds(lot);
    write_notices_clear();

    json cfg = { { "tag", "lot" } };
    scanner().configure(&cfg);
    REQUIRE(scanner().enabled());
    {
        LogCapture log;
        scanner().scanned("LOT-1");                              // the PLC is away
        CHECK(lot->get().str == "old");
        CHECK(log.has("'lot' is not written: no connection to 'plc'"));
        const std::vector<WriteNotice> said = write_notices(millis(), 60000);
        REQUIRE(said.size() == 1);
        CHECK(said[0].tag == "lot");
        CHECK(said[0].why == WriteProblem::NotConnected);
    }
    raw->link(true);
    REQUIRE(rt.wait_writable());                                 // (connected and read once: write_tag.hpp, step 5)
    scanner().scanned("LOT-2");                                  // connected: written
    rt.pump();                                                   // (and read at it: #483)
    rt.pump();
    CHECK(lot->get().str == "LOT-2");
    // a tag of no device: written whatever the drivers do
    raw->link(false);
    cfg["tag"] = "free";
    scanner().configure(&cfg);
    scanner().scanned("LOT-3");
    CHECK(free_tag->get().str == "LOT-3");
    scanner().clear();
    write_notices_clear();
}
