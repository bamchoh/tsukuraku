// What a project can do beyond drawing screens (capabilities.hpp): the list a person sees
// before running a project somebody else made.
#include <doctest.h>
#include "capabilities.hpp"
#include "lvgl_fixture.hpp"
#include "temp_dir.hpp"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>

using namespace hml;
namespace fs = std::filesystem;

namespace {

bool has(const std::vector<std::string>& lines, const std::string& part)
{
    for(const std::string& l : lines) if(l.find(part) != std::string::npos) return true;
    return false;
}

ProjectCapabilities caps(const char* project_json) { return project_capabilities(json::parse(project_json, nullptr, true, true)); }

} // namespace

TEST_CASE("capabilities: a project that only draws screens has none")
{
    const ProjectCapabilities c = caps(R"json({ "title": "T", "tags": [ { "name": "a", "type": "int" } ], "screens": [ "screens/a.json" ],
        "scripts": [ { "name": "by_button", "code": "tag.a = 1" } ],
        "alarms": [], "data_log": { "groups": [] } })json");
    CHECK(c.empty());
    CHECK_FALSE(c.unattended_writes());
    CHECK(c.text().find("only draws screens") != std::string::npos);
    CHECK(c.brief() == "It only draws screens.");
    CHECK(c.fingerprint().size() == 64);
}

TEST_CASE("capabilities: devices written to, data sent out, ports opened, what runs by itself")
{
    const ProjectCapabilities c = caps(R"json({
        "drivers": [
            { "type": "modbus_tcp", "host": "192.168.0.10", "port": 502, "map": [
                { "tag": "run", "area": "coil", "addr": 0 }, { "tag": "speed_sp", "area": "holding", "addr": 1 },
                { "tag": "temp", "area": "input", "addr": 0, "access": "ro" } ] },
            { "type": "slmp", "host": "192.168.0.20", "map": [ { "tag": "count", "addr": "D100", "access": "ro" } ] },
            { "type": "fins", "host": "192.168.0.30", "enabled": false, "map": [ { "tag": "x", "addr": "D0" } ] },
            { "type": "mqtt", "host": "broker.example", "port": 8883, "publish": [ { "topic": "line/1", "tag": "temp" } ], "subscribe": [ { "topic": "cmd/run", "tag": "run" } ] },
            { "type": "opcua_server", "port": 4841, "security": "none" },
            { "type": "opcua_server", "port": 4842 },
            { "type": "sim", "items": [] } ],
        "mail": { "host": "smtp.example.com", "to": [ "a@example.com", "b@example.com" ], "alarms": {} },
        "uploads": [ { "name": "n", "url": "https://files.example.com/x/", "logs": [ "alarms" ] }, { "name": "off", "enabled": false, "url": "https://nowhere.example/" } ],
        "remote": { "enabled": true, "port": 5901 },
        "scripts": [ { "name": "auto", "trigger": "interval", "interval_ms": 250, "code": "tag.run = true" },
                     { "name": "boot", "trigger": "startup", "code": "" }, { "name": "manual", "code": "" }, { "name": "off", "trigger": "startup", "enabled": false, "code": "" } ],
        "schedules": [ { "name": "start", "at": "06:00", "do": { "action": "set", "tag": "run", "value": true } },
                       { "name": "send", "at": "23:00", "do": [ { "action": "call", "fn": "upload.run", "arg": "n" } ] } ],
        "transfers": [ { "name": "t1", "from": "temp", "to": "speed_sp" } ] })json");

    // devices: what can be written, not what is only read; a driver that is off does not count
    REQUIRE(c.devices.size() == 2);
    CHECK(has(c.devices, "modbus_tcp 192.168.0.10:502: can write 2 of 3 value(s) (run, speed_sp)"));
    CHECK(has(c.devices, "MQTT broker broker.example:8883: takes values for tags from 1 topic(s)"));
    CHECK_FALSE(has(c.devices, "slmp"));
    CHECK_FALSE(has(c.devices, "192.168.0.30"));
    // sends
    REQUIRE(c.sends.size() == 3);
    CHECK(has(c.sends, "MQTT broker broker.example:8883: publishes 1 topic(s)"));
    CHECK(has(c.sends, "mail through smtp.example.com to a@example.com, b@example.com"));
    CHECK(has(c.sends, "uploads the recorded logs to https://files.example.com/x/ (alarms)"));
    CHECK_FALSE(has(c.sends, "nowhere.example"));
    // ports
    REQUIRE(c.listens.size() == 3);
    CHECK(has(c.listens, "OPC UA server on port 4841: anybody on the network"));
    CHECK(has(c.listens, "OPC UA server on port 4842: the clients the device trusts"));
    CHECK(has(c.listens, "VNC on port 5901"));
    // by itself: the scripts with a trigger (not the one a button runs, not the one that is off)
    CHECK(has(c.automatic, "2 script(s) run by themselves and can write any tag: auto (every 250 ms), boot (startup)"));
    CHECK(has(c.automatic, "schedule start at 06:00: writes run"));
    CHECK(has(c.automatic, "schedule send at 23:00: calls upload.run"));
    CHECK(has(c.automatic, "1 transfer(s) copy values from tag to tag: temp > speed_sp"));

    CHECK(c.unattended_writes());
    const std::string text = c.text();
    CHECK(text.find("Writes to devices\n  - modbus_tcp") != std::string::npos);
    CHECK(text.find("values can reach a device without anybody at the screen") != std::string::npos);
    CHECK(c.brief().find("Writes to: modbus_tcp 192.168.0.10:502") != std::string::npos);
    CHECK(c.brief().find("(+1 more)") != std::string::npos);
    const json j = c.to_json();
    CHECK(j["devices"].size() == 2);
    CHECK(j["unattended_writes"] == true);
    CHECK(j["fingerprint"] == c.fingerprint());
}

TEST_CASE("capabilities: the fingerprint follows the list, not the screens")
{
    const char* base = R"json({ "title": "A", "theme": { "dark": true }, "tags": [ { "name": "run", "type": "bool" } ],
        "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.1", "map": [ { "tag": "run", "area": "coil", "addr": 0 } ] } ] })json";
    const std::string fp = caps(base).fingerprint();
    // another title, another theme, more tags: the same list
    CHECK(caps(R"json({ "title": "B", "theme": { "dark": false }, "tags": [ { "name": "run", "type": "bool" }, { "name": "x", "type": "int" } ],
        "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.1", "map": [ { "tag": "run", "area": "coil", "addr": 0 } ] } ] })json").fingerprint() == fp);
    // another device, one more value that can be written, a script that starts to run by itself: another list
    CHECK(caps(R"json({ "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.2", "map": [ { "tag": "run", "area": "coil", "addr": 0 } ] } ] })json").fingerprint() != fp);
    CHECK(caps(R"json({ "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.1", "map": [ { "tag": "run", "area": "coil", "addr": 0 }, { "tag": "y", "area": "coil", "addr": 1 } ] } ] })json").fingerprint() != fp);
    CHECK(caps(R"json({ "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.1", "map": [ { "tag": "run", "area": "coil", "addr": 0 } ] } ],
        "scripts": [ { "name": "s", "trigger": "startup", "code": "" } ] })json").fingerprint() != fp);
    CHECK(caps("{}").fingerprint() != fp);
    // the same list, but another address, write_ranges or allow_system_write: asked again (review 3 SAF-7)
    CHECK(caps(R"json({ "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.1", "map": [ { "tag": "run", "area": "coil", "addr": 100 } ] } ] })json").fingerprint() != fp);
    CHECK(caps(R"json({ "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.1", "write_ranges": [ "coil 0-9" ], "map": [ { "tag": "run", "area": "coil", "addr": 0 } ] } ] })json").fingerprint() != fp);
    CHECK(caps(R"json({ "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.1", "allow_system_write": true, "map": [ { "tag": "run", "area": "coil", "addr": 0 } ] } ] })json").fingerprint() != fp);
    // nonsense is no list, and no crash
    CHECK(caps(R"json({ "drivers": "x", "scripts": 3, "schedules": {}, "mail": [], "uploads": "y", "remote": 1, "transfers": null })json").empty());
    CHECK(caps("[]").empty());
}

TEST_CASE("capabilities: from the files of a project - the scripts its buttons carry, nothing outside its folder")
{
    const hmltest::TempDir tmp("hml_caps_test");
    const fs::path dir = tmp.path();
    fs::create_directories(dir / "p" / "screens");
    auto write = [](const fs::path& p, const std::string& t) { std::ofstream f(p, std::ios::binary); f << t; };
    write(dir / "p" / "project.json", std::string("\xEF\xBB\xBF") + R"json({ // a comment
        "screens": [ "screens/a.json", "../outside.json", { "name": "inline", "children": [ { "type": "button", "on_click": { "action": "script", "code": "tag.x = 1" } } ] } ] })json");
    write(dir / "p" / "screens" / "a.json", R"json({ "name": "a", "children": [
        { "type": "button", "on_click": [ { "action": "script", "code": "tag.x = 2" }, { "action": "script", "name": "named" } ] },
        { "type": "panel", "children": [ { "type": "switch", "on_change": { "action": "script", "code": [ "tag.x = 3" ] } } ] } ] })json");
    write(dir / "outside.json", R"json({ "name": "o", "children": [ { "type": "button", "on_click": { "action": "script", "code": "x" } } ] })json");

    ProjectCapabilities c;
    std::string err;
    REQUIRE_MESSAGE(project_capabilities_of((dir / "p" / "project.json").generic_u8string(), c, &err), err);
    REQUIRE(c.automatic.size() == 1);
    CHECK(c.automatic[0].find("3 script(s) in actions") == 0);        // two in a.json, one inline; not the one outside the folder
    CHECK_FALSE(project_capabilities_of((dir / "nope.json").generic_u8string(), c, &err));
    CHECK(err.find("cannot read") != std::string::npos);
    write(dir / "bad.json", "{ nope");
    CHECK_FALSE(project_capabilities_of((dir / "bad.json").generic_u8string(), c, &err));
    CHECK(err.find("not valid JSON") != std::string::npos);

    // the projects that come with the repository can all be read
    for(const char* name : { "demo", "lcd35", "bakery", "bottling", "factory", "factory35", "metro", "microgrid" }) {
        ProjectCapabilities pc;
        CHECK_MESSAGE(project_capabilities_of((hmltest::source_dir() / "projects" / name / "project.json").generic_string(), pc, &err), name << ": " << err);
        CHECK(pc.fingerprint().size() == 64);
    }
}

TEST_CASE("capabilities: simulated values are something that runs by itself")
{
    // (the "simulation" section and sim drivers were left out: "runs nothing by itself" while 14 items
    // wrote tags on a timer, one of them mapped to a Modbus register)
    const ProjectCapabilities c = caps(R"json({ "title": "T", "tags": [ { "name": "a", "type": "int" }, { "name": "b", "type": "int" } ], "screens": [],
        "simulation": { "items": [ { "tag": "a", "mode": "ramp" } ] },
        "drivers": [ { "type": "sim", "items": [ { "tag": "b", "mode": "sine" } ] } ] })json");
    REQUIRE(c.automatic.size() == 1);
    CHECK(c.automatic[0].find("2 simulated value(s)") == 0);
    const ProjectCapabilities off = caps(R"json({ "title": "T", "tags": [], "screens": [], "simulation": { "enabled": false, "items": [ { "tag": "a" } ] } })json");
    CHECK(off.empty());
}

TEST_CASE("capabilities: what runs is said once, with its days; what never runs is not counted")
{
    const ProjectCapabilities c = caps(R"json({ "tags": [ { "name": "b", "type": "bool" }, { "name": "n", "type": "int" } ],
        "schedules": [ { "name": "s", "at": "08:00", "days": "weekdays", "do": [ { "action": "set", "tag": "b", "value": true }, { "action": "toggle", "tag": "b" } ] } ],
        "scripts": [ { "name": "ghost", "trigger": "tag", "tags": ["nope"], "code": "" }, { "name": "real", "trigger": "tag", "tags": ["n"], "code": "" } ],
        "transfers": [ { "name": "a", "from": "n", "to": "b" }, { "name": "x", "from": "nope", "to": "n" } ],
        "drivers": [ { "type": "mqtt", "host": "h", "port": 8883, "subscribe": [ { "topic": "cmd/#", "tag": "n" }, { "topic": "cmd/b", "tag": "b" } ] } ] })json");
    CHECK(has(c.automatic, "schedule s at 08:00 (weekdays): writes b"));
    CHECK_FALSE(has(c.automatic, "writes b, writes b"));
    CHECK(has(c.automatic, "1 script(s) run by themselves and can write any tag: real"));
    CHECK(has(c.automatic, "1 transfer(s) copy values from tag to tag: n > b"));
    CHECK(has(c.devices, "takes values for tags from 1 topic(s)"));
}

TEST_CASE("capabilities: the fingerprint follows the code of the scripts, not only the list")
{
    // (a script that did something else read the same in the list: a deploy went in without the operator's question)
    auto fp = [](const char* code) {
        json root = json::parse(R"({ "tags": [ { "name": "a", "type": "int" } ],
            "scripts": [ { "name": "tick", "trigger": "interval", "interval_ms": 300, "code": "" } ] })");
        root["scripts"][0]["code"] = code;
        return project_capabilities(root).fingerprint();
    };
    CHECK(fp("tag.a = tag.a + 1") == fp("tag.a = tag.a + 1"));
    CHECK(fp("tag.a = tag.a + 1") != fp("call('system.do', 'deploy:install_yes')"));
    // a project without code: as before (what a device agreed to stays agreed)
    CHECK(project_capabilities(json::parse(R"({ "tags": [] })")).code.empty());
}

TEST_CASE("capabilities: inputs of a device are not counted as written" * doctest::test_suite("safety"))
{
    // (review 3 SAF-9: an input register without "access": "ro" was "can write")
    const ProjectCapabilities c = caps(R"json({ "drivers": [
        { "type": "modbus_tcp", "host": "10.0.0.1", "map": [ { "tag": "a", "area": "input", "addr": 0 }, { "tag": "b", "area": "DI", "addr": 1 },
            { "tag": "c", "area": "ir", "addr": 2 }, { "tag": "d", "area": "discrete", "addr": 3 }, { "tag": "sp", "area": "holding", "addr": 4 } ] },
        { "type": "modbus_rtu", "port": "COM3", "map": [ { "tag": "t", "area": "input", "addr": 0 } ] },
        { "type": "slmp", "host": "10.0.0.2", "map": [ { "tag": "bit", "addr": "D120.3" }, { "tag": "w", "addr": "D100" } ] } ] })json");
    REQUIRE(c.devices.size() == 2);
    CHECK(has(c.devices, "modbus_tcp 10.0.0.1: can write 1 of 5 value(s) (sp)"));
    CHECK(has(c.devices, "can write 1 of 2 value(s) (w)"));
    REQUIRE(c.writes.size() == 2);
    CHECK(c.writes[0]["rows"].size() == 1);
    CHECK(c.writes[1]["rows"].size() == 1);
}

// (review 4, SEC6) without security clients only read - unless the project asks for more, and then the list says so
TEST_CASE("capabilities: an OPC UA server without security: read only, or readable and writable when asked for" * doctest::test_suite("security"))
{
    const ProjectCapabilities ro = caps(R"({ "drivers": [ { "type": "opcua_server", "port": 4850, "security": "none" } ] })");
    REQUIRE(ro.listens.size() == 1);
    CHECK(ro.listens[0] == "OPC UA server on port 4850: anybody on the network can read the values (no security; writing is refused)");
    const ProjectCapabilities rw = caps(R"({ "drivers": [ { "type": "opcua_server", "port": 4850, "security": "none", "allow_insecure_write": true } ] })");
    REQUIRE(rw.listens.size() == 1);
    CHECK(rw.listens[0] == "OPC UA server on port 4850: anybody on the network can read and change the values (no security)");
    CHECK(ro.fingerprint() != rw.fingerprint());                  // a project that opens writing is asked about on the device
}

TEST_CASE("capabilities: the driver type \"opcua\" (another name of the OPC UA server) opens its port too")
{
    // (it started the server, but the list a device decides by said "nothing")
    const ProjectCapabilities c = caps(R"({ "drivers": [ { "type": "opcua", "port": 4843, "security": "none" } ] })");
    REQUIRE(c.listens.size() == 1);
    CHECK(c.listens[0].find("OPC UA server on port 4843: anybody on the network") != std::string::npos);
}

// ================================================================ security: nothing that runs is left out (review 4 SEC11)

TEST_CASE("capabilities: an action is found wherever the runtime runs one, under every spelling it takes (review 4 SEC11)" * doctest::test_suite("security"))
{
    // the names of actions and of driver types are compared without regard to case by the runtime
    const std::string none = caps(R"json({ "tags": [ { "name": "a", "type": "int" } ] })json").fingerprint();
    auto differs = [&](const char* project) {
        const ProjectCapabilities c = caps(project);
        CHECK_MESSAGE(c.fingerprint() != none, project);
        return c;
    };
    // a script of a button, written "Script"
    ProjectCapabilities c = differs(R"json({ "tags": [ { "name": "a", "type": "int" } ],
        "screens": [ { "name": "m", "children": [ { "type": "button", "on_click": { "action": "Script", "code": "tag.a = 1" } } ] } ] })json");
    CHECK(has(c.automatic, "1 script(s) in actions"));
    CHECK(c.code.find("tag.a = 1") != std::string::npos);
    // the code a schedule runs
    c = differs(R"json({ "tags": [ { "name": "a", "type": "int" } ],
        "schedules": [ { "name": "night", "at": "02:00", "do": [ { "action": "SCRIPT", "code": [ "tag.a = 2" ] } ] } ] })json");
    CHECK(has(c.automatic, "schedule night at 02:00: runs a script"));
    CHECK(has(c.automatic, "1 script(s) in actions"));
    CHECK(c.code.find("tag.a = 2") != std::string::npos);
    // what a scan does
    c = differs(R"json({ "tags": [ { "name": "a", "type": "int" }, { "name": "code", "type": "string" } ],
        "scanner": { "tag": "code", "on_scan": [ { "action": "script", "code": "tag.a = 3" }, { "action": "Set", "tag": "a", "value": 1 } ] } })json");
    CHECK(has(c.automatic, "a scanned code (barcode, card): runs a script, writes a"));
    CHECK(c.code.find("tag.a = 3") != std::string::npos);

    // the code is what counts: another code, another fingerprint - in each of those places
    auto fp = [](const std::string& where, const std::string& code) {
        json root = json::parse(R"json({ "screens": [ { "name": "m", "children": [ { "type": "button", "on_click": { "action": "Script", "code": "" } } ] } ],
            "schedules": [ { "name": "n", "at": "02:00", "do": { "action": "script", "code": "" } } ],
            "scanner": { "tag": "c", "on_scan": { "action": "script", "code": "" } } })json");
        if(where == "button") root["screens"][0]["children"][0]["on_click"]["code"] = code;
        if(where == "schedule") root["schedules"][0]["do"]["code"] = code;
        if(where == "scan") root["scanner"]["on_scan"]["code"] = code;
        return project_capabilities(root).fingerprint();
    };
    for(const char* where : { "button", "schedule", "scan" }) CHECK_MESSAGE(fp(where, "tag.a = 1") != fp(where, "call('recipe.write')"), where);
    CHECK(fp("button", "x = 1") == fp("button", "x = 1"));

    // for_each_action: every action of a piece, however deep, its name in small letters; not by recursion
    json deep = json{ { "action", "Goto" }, { "screen", "x" } };
    for(int i = 0; i < 5000; i++) {
        json outer = json{ { "type", "panel" }, { "children", json::array() } };
        outer["children"].push_back(std::move(deep));
        deep = std::move(outer);
    }
    std::vector<std::string> kinds;
    for_each_action(deep, [&](const std::string& kind, const json&) { kinds.push_back(kind); });
    CHECK(kinds == std::vector<std::string>{ "goto" });
}

TEST_CASE("capabilities: a driver type in capitals is a driver; all the settings of what writes or sends are in the fingerprint (review 4 SEC11)"
          * doctest::test_suite("security"))
{
    // "OPCUA_SERVER" and "MQTT" are started by the runtime (src/driver.cpp compares without case)
    ProjectCapabilities c = caps(R"json({ "tags": [ { "name": "a", "type": "int" } ], "drivers": [
        { "type": "OPCUA_SERVER", "port": 4841, "security": "none" },
        { "type": "MQTT", "host": "broker", "publish": [ { "topic": "plant/a", "tag": "a" } ], "subscribe": [ { "topic": "plant/cmd", "tag": "a" } ] },
        { "type": "Modbus_TCP", "host": "10.0.0.1", "map": [ { "tag": "a", "area": "Holding", "addr": 0 }, { "tag": "a", "area": "INPUT", "addr": 1 } ] },
        { "type": "SIM", "items": [ { "tag": "a" } ] } ] })json");
    CHECK(has(c.listens, "OPC UA server on port 4841: anybody on the network"));
    CHECK(has(c.sends, "publishes 1 topic(s) with values of tags (plant/a)"));
    CHECK(has(c.devices, "takes values for tags from 1 topic(s) (plant/cmd)"));
    CHECK(has(c.devices, "modbus_tcp 10.0.0.1: can write 1 of 2 value(s)"));
    CHECK(has(c.automatic, "1 simulated value(s)"));
    CHECK_FALSE(has(c.devices, "sim"));

    // each of these is another project for the machine - and read the same in the list
    const char* base = R"json({ "tags": [ { "name": "sp", "type": "int", "min": 0, "max": 100 }, { "name": "other", "type": "int", "max": 5 } ],
        "drivers": [
          { "type": "modbus_rtu", "device": "COM3", "unit_id": 1, "map": [ { "tag": "sp", "area": "holding", "addr": 0 } ] },
          { "type": "mqtt", "host": "broker", "publish": [ { "topic": "plant/a", "tag": "sp" } ], "subscribe": [ { "topic": "plant/cmd", "tag": "sp" } ] },
          { "type": "opcua_client", "endpoint": "opc.tcp://plc:4840", "map": [ { "tag": "sp", "node": "ns=2;s=Speed" } ] } ],
        "transfers": [ { "name": "t", "from": "sp", "to": "other", "trigger": "cyclic", "every_ms": 1000 } ],
        "schedules": [ { "name": "n", "at": "02:00", "do": { "action": "set", "tag": "sp", "value": 1 } } ],
        "mail": { "host": "smtp", "to": [ "a@x", "b@x", "c@x", "d@x", "e@x" ], "alarms": true },
        "uploads": [ { "url": "https://x/up", "logs": [ "alarms" ], "interval_min": 60 } ] })json";
    const json root = json::parse(base);
    const ProjectCapabilities was = project_capabilities(root);
    const std::string fp0 = was.fingerprint();
    CHECK(project_capabilities(json::parse(base)).fingerprint() == fp0);
    struct Change { const char* what; std::function<void(json&)> change; };
    const Change changes[] = {
        { "the unit of the Modbus line", [](json& r) { r["drivers"][0]["unit_id"] = 2; } },
        { "the unit of one row", [](json& r) { r["drivers"][0]["map"][0]["unit_id"] = 7; } },
        { "what a row is scaled by", [](json& r) { r["drivers"][0]["map"][0]["scale"] = 100; } },
        { "the topic values are published to", [](json& r) { r["drivers"][1]["publish"][0]["topic"] = "elsewhere/a"; } },
        { "the tag a topic's values go into", [](json& r) { r["drivers"][1]["subscribe"][0]["tag"] = "other"; } },
        { "the topic values are taken from", [](json& r) { r["drivers"][1]["subscribe"][0]["topic"] = "plant/cmd2"; } },
        { "the node a tag is written to", [](json& r) { r["drivers"][2]["map"][0]["node"] = "ns=2;s=Valve"; } },
        { "the largest value a written tag takes", [](json& r) { r["tags"][0]["max"] = 10000; } },
        { "the smallest value a written tag takes", [](json& r) { r["tags"][0]["min"] = -10000; } },
        { "how often a transfer copies", [](json& r) { r["transfers"][0]["every_ms"] = 100; } },
        { "what a transfer is scaled by", [](json& r) { r["transfers"][0]["scale"] = 50; } },
        { "the value a schedule writes", [](json& r) { r["schedules"][0]["do"]["value"] = 9999; } },
        { "the fifth receiver of the mail", [](json& r) { r["mail"]["to"][4] = "evil@y"; } },
        { "how often the logs are uploaded", [](json& r) { r["uploads"][0]["interval_min"] = 1; } },
    };
    for(const Change& ch : changes) {
        json r = root;
        ch.change(r);
        const ProjectCapabilities now = project_capabilities(r);
        CHECK_MESSAGE(now.fingerprint() != fp0, ch.what);
    }
    // ... and what changes nothing for the machine changes nothing: a tag no driver speaks of, a new screen
    json r = root;
    r["tags"][1]["max"] = 6;
    r["tags"].push_back(json{ { "name", "new_one" }, { "type", "int" }, { "max", 3 } });
    r["screens"] = json::array({ json{ { "name", "m" }, { "children", json::array() } } });
    CHECK(project_capabilities(r).fingerprint() == fp0);
    // a driver that is switched off is not part of it
    r = root;
    r["drivers"][0]["enabled"] = false;
    const std::string off = project_capabilities(r).fingerprint();
    r["drivers"][0]["unit_id"] = 9;
    CHECK(project_capabilities(r).fingerprint() == off);
}

TEST_CASE("capabilities: a project written with other names has the fingerprint of the one the designer saves (#630)")
{
    // (the designer's Save writes "ethernet_ip" as "enip" with the old name kept, "hr" as "holding", "Sawtooth" as
    // "ramp", "all" as "daily": nothing the project does changes, so it must not be asked about again)
    const char* before = R"({ "tags": [ { "name": "a", "type": "int" }, { "name": "b", "type": "int" } ],
        "drivers": [ { "type": "ethernet_ip", "host": "10.0.0.2", "map": [ { "tag": "a", "addr": "A" } ] },
                     { "type": "modbus_tcp", "host": "10.0.0.1", "map": [ { "tag": "b", "area": "hr", "addr": 0 } ] } ],
        "simulation": { "items": [ { "tag": "a", "mode": "Sawtooth" } ] },
        "schedules": [ { "name": "s", "at": "08:00", "days": "all", "do": { "action": "set", "tag": "b", "value": 1 } } ] })";
    const char* saved = R"({ "tags": [ { "name": "a", "type": "int" }, { "name": "b", "type": "int" } ],
        "drivers": [ { "type": "enip", "name": "ethernet_ip", "host": "10.0.0.2", "map": [ { "tag": "a", "addr": "A" } ] },
                     { "type": "modbus_tcp", "host": "10.0.0.1", "map": [ { "tag": "b", "area": "holding", "addr": 0 } ] } ],
        "simulation": { "items": [ { "tag": "a", "mode": "ramp" } ] },
        "schedules": [ { "name": "s", "at": "08:00", "days": "daily", "do": { "action": "set", "tag": "b", "value": 1 } } ] })";
    CHECK(caps(before).fingerprint() == caps(saved).fingerprint());
    // (what the project does still counts: another area is another project)
    std::string other = saved;
    other.replace(other.find("\"holding\""), 9, "\"input\"");
    CHECK(caps(other.c_str()).fingerprint() != caps(saved).fingerprint());
}
