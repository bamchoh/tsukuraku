// Retained tags (#794): a tag marked "retain": true keeps its value over a restart (logs/retain.json); a tag without it,
// a tag whose type changed and a tag of a device start from "init"; a file cut by a power cut is not taken.
#include <doctest.h>
#include "check.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "retain.hpp"
#include "temp_dir.hpp"
#include "util.hpp"

#include <filesystem>
#include <fstream>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

void write_project(const fs::path& dir, const char* tags_json)
{
    fs::create_directories(dir / "screens");
    std::ofstream(dir / "project.json", std::ios::binary) << R"json({ "start_screen": "a", "screens": [ "screens/a.json" ], "tags": )json"
                                                          << tags_json << " }";
    std::ofstream(dir / "screens" / "a.json", std::ios::binary) << R"json({ "name": "a", "children": [] })json";
}

// load the project as at a start (the tags made anew)
void start(const fs::path& dir)
{
    tags().clear();
    REQUIRE(project().load((dir / "project.json").generic_string()));
}

const char* kTags = R"json([
  { "name": "sp",    "type": "float",  "init": 1.5, "retain": true },
  { "name": "count", "type": "int",    "init": 0,   "retain": true },
  { "name": "run",   "type": "bool",   "init": false, "retain": true },
  { "name": "prod",  "type": "string", "init": "A", "retain": true },
  { "name": "plain", "type": "int",    "init": 7 } ])json";

} // namespace

TEST_CASE("retain: a retained tag starts from the value it had; one without retain from its init (#794)")
{
    Runtime rt;
    const hmltest::TempDir tmp("hml_retain");
    write_project(tmp.path(), kTags);
    start(tmp.path());
    retain().start();
    CHECK(tags().find("sp")->get_number() == 1.5);                       // (no file yet: "init")
    tags().find("sp")->set_number(42.25, nullptr);
    tags().find("count")->set_number(123456789, nullptr);
    tags().find("run")->set_number(1, nullptr);
    tags().find("prod")->set(Value::string("Ｂ型 \"x\""), nullptr);
    tags().find("plain")->set_number(99, nullptr);
    project().unload();                                                   // (a quit: written at once)
    REQUIRE(fs::exists(tmp.path() / "logs" / "retain.json"));

    start(tmp.path());
    CHECK(tags().find("sp")->get_number() == 42.25);
    CHECK(tags().find("count")->get_number() == 123456789);
    CHECK(tags().find("run")->get_number() == 1);
    CHECK(tags().find("prod")->get().str == "Ｂ型 \"x\"");
    CHECK(tags().find("plain")->get_number() == 7);
    project().unload();
    retain().stop();
}

TEST_CASE("retain: written at most every few seconds while it changes, not at every change (#794)")
{
    Runtime rt;
    const hmltest::TempDir tmp("hml_retain_often");
    write_project(tmp.path(), kTags);
    start(tmp.path());
    retain().start();
    const fs::path file = tmp.path() / "logs" / "retain.json";
    uint32_t now = 1000000;
    tags().find("count")->set_number(1, nullptr);
    retain().poll(now);
    REQUIRE(fs::exists(file));
    std::string text = *read_file(file.generic_string(), 1 << 20);
    for(int i = 2; i < 40; i++) {                                          // a value every 100 ms for 4 s
        now += 100;
        tags().find("count")->set_number(i, nullptr);
        retain().poll(now);
    }
    CHECK(*read_file(file.generic_string(), 1 << 20) == text);            // not written again yet
    now += kRetainSaveMs;
    retain().poll(now);
    CHECK(read_file(file.generic_string(), 1 << 20)->find("\"39\"") != std::string::npos);
    project().unload();
    retain().stop();
}

TEST_CASE("retain: a tag whose type changed, a damaged file, a tag no longer retained - from init (#794)")
{
    Runtime rt;
    const hmltest::TempDir tmp("hml_retain_change");
    write_project(tmp.path(), kTags);
    start(tmp.path());
    retain().start();
    tags().find("sp")->set_number(5.5, nullptr);
    tags().find("count")->set_number(8, nullptr);
    project().unload();
    retain().stop();                                                      // (the file stays as written: sp 5.5, count 8)
    // as written, it is taken
    start(tmp.path());
    CHECK(tags().find("sp")->get_number() == 5.5);
    project().unload();
    // the type of "sp" changed, "count" is no longer retained
    write_project(tmp.path(), R"json([ { "name": "sp", "type": "int", "init": 3, "retain": true },
                                       { "name": "count", "type": "int", "init": 1 } ])json");
    start(tmp.path());
    CHECK(tags().find("sp")->get_number() == 3);
    CHECK(tags().find("count")->get_number() == 1);
    project().unload();
    // the limits made narrower: the kept 5.5 is outside them
    write_project(tmp.path(), R"json([ { "name": "sp", "type": "float", "init": 2, "min": 0, "max": 5, "retain": true } ])json");
    start(tmp.path());
    CHECK(tags().find("sp")->get_number() == 2);
    project().unload();
    // a file cut short (not one write_file_atomic leaves - another program, a copy): nothing taken, said in the log
    write_project(tmp.path(), kTags);
    std::ofstream(tmp.path() / "logs" / "retain.json", std::ios::binary | std::ios::trunc) << R"({ "version": 1, "tags": { "sp": { "ty)";
    start(tmp.path());
    CHECK(tags().find("sp")->get_number() == 1.5);
    project().unload();
    retain().stop();
}

TEST_CASE("retain: --check and --test do not write the file - only a runtime that runs (#794)")
{
    Runtime rt;
    const hmltest::TempDir tmp("hml_retain_check");
    write_project(tmp.path(), kTags);
    retain().stop();
    start(tmp.path());
    tags().find("sp")->set_number(9, nullptr);
    retain().poll(5000000);
    project().unload();
    CHECK_FALSE(fs::exists(tmp.path() / "logs" / "retain.json"));
}

TEST_CASE("retain: --check says \"retain\" on a tag of a device, and a value that is not true / false (#794)")
{
    const hmltest::TempDir tmp("hml_retain_lint");
    fs::create_directories(tmp.path() / "screens");
    std::ofstream(tmp.path() / "project.json", std::ios::binary) << R"json({ "start_screen": "a", "screens": [ "screens/a.json" ],
      "tags": [ { "name": "pv", "type": "int", "retain": true }, { "name": "sp", "type": "int", "retain": "yes" },
                { "name": "ok", "type": "int", "retain": true }, { "name": "msg", "type": "string", "retain": true } ],
      "drivers": [ { "type": "modbus_tcp", "host": "127.0.0.1", "write_ranges": [ "holding:0-9" ],
                     "map": [ { "tag": "pv", "area": "holding", "addr": 0 } ] },
                   { "type": "mqtt", "host": "127.0.0.1", "subscribe": [ { "tag": "msg", "topic": "a/b" } ] } ] })json";
    std::ofstream(tmp.path() / "screens" / "a.json", std::ios::binary) << R"json({ "name": "a", "children": [] })json";
    std::string all;
    for(const CheckProblem& p : check_project((tmp.path() / "project.json").generic_string())) all += p.line() + "\n";
    CHECK(all.find("tags[0] (pv): \"retain\" on a tag of a device") != std::string::npos);
    CHECK(all.find("tags[1] (sp): \"retain\" is true or false") != std::string::npos);
    CHECK(all.find("tags[3] (msg): \"retain\" on a tag of a device (drivers[1] subscribe)") != std::string::npos);
    CHECK(all.find("(ok)") == std::string::npos);
    INFO(all);
}
