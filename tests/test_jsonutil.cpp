#include <doctest.h>
#include "jsonutil.hpp"
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#ifndef HML_TEST_SOURCE_DIR
#  error "HML_TEST_SOURCE_DIR must point at the repository root"
#endif

using namespace hml;
using nlohmann::json;

TEST_CASE("jget returns the child or nullptr")
{
    json o = json::parse(R"({"a": 1, "n": null, "s": "x"})");

    SUBCASE("present keys, including explicit null") {
        REQUIRE(jget(o, "a") != nullptr);
        CHECK(jget(o, "a")->get<int>() == 1);
        REQUIRE(jget(o, "n") != nullptr);
        CHECK(jget(o, "n")->is_null());
    }
    SUBCASE("missing key") {
        CHECK(jget(o, "missing") == nullptr);
    }
    SUBCASE("non-object containers never have children") {
        json arr = json::array({ 1, 2 });
        json str = "text";
        json nul;
        CHECK(jget(arr, "0") == nullptr);
        CHECK(jget(str, "a") == nullptr);
        CHECK(jget(nul, "a") == nullptr);
    }
    SUBCASE("pointer overload tolerates nullptr") {
        const json* none = nullptr;
        CHECK(jget(none, "a") == nullptr);
        CHECK(jget(&o, "s")->get<std::string>() == "x");
        // chaining through a missing intermediate stays null
        CHECK(jget(jget(o, "missing"), "a") == nullptr);
    }
}

TEST_SUITE("security") {
// (review 4, SEC3) JSON from outside: bounded in length and in nesting before it is parsed
TEST_CASE("parse_json_bounded: too long or nested too deep is discarded")
{
    CHECK(parse_json_bounded(R"({"a": [1, {"b": 2}]})", 100)["a"][1]["b"] == 2);
    CHECK(parse_json_bounded("12", 100) == 12);
    CHECK(parse_json_bounded("{", 100).is_discarded());                        // broken JSON, as before
    CHECK(parse_json_bounded(R"({"a": 1})", 5).is_discarded());                // longer than allowed
    const std::string deep = std::string(32700, '[') + std::string(32700, ']');
    CHECK(parse_json_bounded(deep, 1 << 20).is_discarded());
    CHECK(parse_json_bounded("{\"v\":" + deep + "}", 1 << 20).is_discarded());
    // exactly at the limit, one over
    CHECK(parse_json_bounded(std::string(kJsonMaxDepth, '[') + std::string(kJsonMaxDepth, ']'), 1 << 20).is_array());
    CHECK(parse_json_bounded(std::string(kJsonMaxDepth + 1, '[') + std::string(kJsonMaxDepth + 1, ']'), 1 << 20).is_discarded());
    CHECK(parse_json_bounded("[[[1]]]", 100, false, 2).is_discarded());
    // brackets in strings do not count (an escaped quote does not end the string); wide is not deep
    CHECK(parse_json_bounded(R"(["[[[[[[", "\"[[[[", "\\", [1]])", 100, false, 2).is_array());
    std::string wide = "[";
    for(int i = 0; i < 1000; i++) wide += "[1],";
    CHECK(parse_json_bounded(wide + "[1]]", 1 << 20, false, 2).size() == 1001);
    // comments: only where they are allowed, and what is in them does not hide or add depth
    CHECK(parse_json_bounded("[1] // [[[[", 100, true, 1).is_array());
    CHECK(parse_json_bounded("/* \" */ [[[1]]]", 100, true, 2).is_discarded());
    CHECK(parse_json_bounded("// \"\n[[[1]]]", 100, true, 2).is_discarded());
    CHECK(parse_json_bounded("/* [[[ */ [1]", 100, true, 1).is_array());
    CHECK(parse_json_bounded("[1] // x", 100, false).is_discarded());
}

// The class, not the instance: every json::parse in the runtime is either parse_json_bounded or one of the few listed
// here with the reason. A new one fails this test: use parse_json_bounded for whatever comes from outside the device.
TEST_CASE("every json::parse of the runtime is bounded, or listed here with its reason")
{
    namespace fs = std::filesystem;
    const char* env = std::getenv("HML_TEST_SOURCE_DIR");
    const fs::path src = fs::u8path(std::string(env && *env ? env : HML_TEST_SOURCE_DIR)) / "src";
    REQUIRE(fs::is_directory(src));
    const std::map<std::string, int> allowed{
        { "jsonutil.hpp", 1 },        // parse_json_bounded itself
        { "project.cpp", 1 },         // the project's own files, with the parser's message for the author (their nesting: check_screens / ui)
        { "check.cpp", 2 },           // a constant of the program; the project's files, as project.cpp
        { "capabilities.cpp", 2 },    // the project's files, as project.cpp
        { "runtime_config.cpp", 1 },  // after json_depth_ok, with the parser's message
        { "data_log.cpp", 2 },        // rows of the device's own database: one level, written by data_log itself
        { "log_query.cpp", 1 },       // the same rows
    };
    std::map<std::string, int> found;
    for(const auto& e : fs::directory_iterator(src)) {
        const std::string name = e.path().filename().u8string(), ext = e.path().extension().u8string();
        if(ext != ".cpp" && ext != ".hpp" && ext != ".inc") continue;
        std::ifstream f(e.path(), std::ios::binary);
        std::string line;
        while(std::getline(f, line))
            if(line.find("json::parse(") != std::string::npos && line.find("json::parse(") < line.find("//")) found[name]++;
    }
    for(const auto& [name, n] : found) {
        const auto it = allowed.find(name);
        CHECK_MESSAGE((it != allowed.end() && n <= it->second), name << ": " << n << " json::parse - data from outside goes through parse_json_bounded (jsonutil.hpp)");
    }
    CHECK(found.count("jsonutil.hpp") == 1);                      // (the walk really read the sources)
    CHECK(found.count("driver_mqtt.cpp") == 0);
}

TEST_CASE("read_overlay: a file nested thousands deep is kept aside, not used")
{
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "hml_overlay_deep";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const fs::path file = dir / "project.local.json";
    { std::ofstream(file, std::ios::binary) << "{\"a\":" << std::string(20000, '[') << std::string(20000, ']') << "}"; }
    const json j = read_overlay(file.u8string());
    CHECK(j.is_object());
    CHECK(j.empty());
    fs::remove_all(dir);
}
} // TEST_SUITE

TEST_CASE("jhas is true for any present key, even null")
{
    json o = json::parse(R"({"a": 1, "n": null})");
    CHECK(jhas(o, "a"));
    CHECK(jhas(o, "n"));
    CHECK_FALSE(jhas(o, "zzz"));
    CHECK_FALSE(jhas(json::array(), "a"));
}

TEST_CASE("jstr / jstr_opt only accept strings")
{
    json o = json::parse(R"({"s": "hello", "n": 5, "b": true})");

    CHECK(jstr(o, "s", "d") == "hello");
    CHECK(jstr(o, "n", "d") == "d");          // numbers are not converted
    CHECK(jstr(o, "b", "d") == "d");
    CHECK(jstr(o, "missing", "d") == "d");
    CHECK(jstr(json(), "s", "d") == "d");

    CHECK(jstr_opt(o, "s") == std::optional<std::string>("hello"));
    CHECK_FALSE(jstr_opt(o, "n").has_value());
    CHECK_FALSE(jstr_opt(o, "missing").has_value());
}

TEST_CASE("jnum accepts numbers, booleans and numeric strings")
{
    json o = json::parse(R"({"i": 42, "f": 2.5, "neg": -3, "t": true, "fl": false,
                             "s": "12.5", "sneg": "-7", "bad": "abc", "arr": [1], "obj": {}, "nul": null})");

    CHECK(jnum(o, "i", 0) == doctest::Approx(42));
    CHECK(jnum(o, "f", 0) == doctest::Approx(2.5));
    CHECK(jnum(o, "neg", 0) == doctest::Approx(-3));
    CHECK(jnum(o, "t", 0) == doctest::Approx(1));
    CHECK(jnum(o, "fl", 9) == doctest::Approx(0));
    CHECK(jnum(o, "s", 0) == doctest::Approx(12.5));
    CHECK(jnum(o, "sneg", 0) == doctest::Approx(-7));

    SUBCASE("non-numeric string parses as 0, not the default") {
        CHECK(jnum(o, "bad", 9) == doctest::Approx(0));
    }
    SUBCASE("containers, null and missing keys fall back to the default") {
        CHECK(jnum(o, "arr", 9) == doctest::Approx(9));
        CHECK(jnum(o, "obj", 9) == doctest::Approx(9));
        CHECK(jnum(o, "nul", 9) == doctest::Approx(9));
        CHECK(jnum(o, "missing", 9) == doctest::Approx(9));
    }
}

TEST_CASE("jbool accepts booleans, numbers and the string true")
{
    json o = json::parse(R"({"t": true, "f": false, "one": 1, "two": 2, "zero": 0, "zf": 0.0,
                             "st": "true", "sT": "TRUE", "sf": "false", "syes": "yes", "s1": "1",
                             "arr": [true], "nul": null})");

    CHECK(jbool(o, "t", false));
    CHECK_FALSE(jbool(o, "f", true));
    CHECK(jbool(o, "one", false));
    CHECK(jbool(o, "two", false));
    CHECK_FALSE(jbool(o, "zero", true));
    CHECK_FALSE(jbool(o, "zf", true));

    SUBCASE("strings: only a case-insensitive 'true' is true") {
        CHECK(jbool(o, "st", false));
        CHECK(jbool(o, "sT", false));
        CHECK_FALSE(jbool(o, "sf", true));
        CHECK_FALSE(jbool(o, "syes", true));
        CHECK_FALSE(jbool(o, "s1", true));
    }
    SUBCASE("other types and missing keys fall back to the default") {
        CHECK(jbool(o, "arr", true));
        CHECK_FALSE(jbool(o, "arr", false));
        CHECK(jbool(o, "nul", true));
        CHECK(jbool(o, "missing", true));
        CHECK_FALSE(jbool(o, "missing", false));
    }
}

TEST_CASE("jscalar_to_string")
{
    CHECK(jscalar_to_string(json("abc")) == "abc");
    CHECK(jscalar_to_string(json("")) == "");
    CHECK(jscalar_to_string(json(true)) == "true");
    CHECK(jscalar_to_string(json(false)) == "false");
    CHECK(jscalar_to_string(json(3)) == "3");
    CHECK(jscalar_to_string(json(-3)) == "-3");
    CHECK(jscalar_to_string(json(2.5)) == "2.5");
    CHECK(jscalar_to_string(json(3.0)) == "3");          // %g drops the trailing .0
    CHECK(jscalar_to_string(json(1e6)) == "1e+06");      // %g switches to exponent form
    CHECK(jscalar_to_string(json()) == "");
    CHECK(jscalar_to_string(json::array({ 1 })) == "");
    CHECK(jscalar_to_string(json::object()) == "");
}

TEST_CASE("jscalar_to_number")
{
    CHECK(jscalar_to_number(json(7)) == doctest::Approx(7));
    CHECK(jscalar_to_number(json(-0.25)) == doctest::Approx(-0.25));
    CHECK(jscalar_to_number(json(true)) == doctest::Approx(1));
    CHECK(jscalar_to_number(json(false)) == doctest::Approx(0));
    CHECK(jscalar_to_number(json("3.5")) == doctest::Approx(3.5));
    CHECK(jscalar_to_number(json("  8")) == doctest::Approx(8));  // atof skips leading blanks
    CHECK(jscalar_to_number(json("8abc")) == doctest::Approx(8)); // atof stops at the first bad char
    CHECK(jscalar_to_number(json("abc"), 5) == doctest::Approx(0));
    CHECK(jscalar_to_number(json(), 5) == doctest::Approx(5));
    CHECK(jscalar_to_number(json::array(), 5) == doctest::Approx(5));
    CHECK(jscalar_to_number(json::object(), 5) == doctest::Approx(5));
    CHECK(jscalar_to_number(json::object()) == doctest::Approx(0)); // default dflt is 0
}

TEST_CASE("read_overlay: a damaged project.local.json is kept before anything is written over it")
{
    // (a truncated file was read as {} and written back with one section: the users, PINs and driver settings were gone)
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("hml_overlay_test_" + std::to_string(std::rand()));
    fs::create_directories(dir);
    const std::string path = (dir / "project.local.json").u8string();
    CHECK(hml::read_overlay(path) == hml::json::object());                       // none: empty, nothing made
    CHECK(std::distance(fs::directory_iterator(dir), fs::directory_iterator()) == 0);
    { std::ofstream f(path, std::ios::binary); f << R"({ "users": { "list": [ { "name": "a", "pin_hash": "x$y" } ] }, "drivers": { "plc": { "host": "10.0.0.)"; }
    CHECK(hml::read_overlay(path) == hml::json::object());
    int kept = 0;
    for(const auto& e : fs::directory_iterator(dir))
        if(e.path().filename().u8string().rfind("project.local.json.damaged-", 0) == 0) {
            kept++;
            std::ifstream f(e.path(), std::ios::binary);
            std::stringstream ss;
            ss << f.rdbuf();
            CHECK(ss.str().find("10.0.0.") != std::string::npos);                  // the whole of it, as it was
        }
    CHECK(kept == 1);
    { std::ofstream f(path, std::ios::binary); f << R"({ "sound": { "volume": 3 } })"; }
    CHECK(hml::read_overlay(path)["sound"]["volume"] == 3);                       // a good one: as it is
    fs::remove_all(dir);
}
