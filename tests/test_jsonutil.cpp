#include <doctest.h>
#include "jsonutil.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>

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
