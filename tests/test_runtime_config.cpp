// hml_runtime.json: how the runtime is started without arguments (src/runtime_config.hpp).
#include <doctest.h>
#include <cstdlib>
#include <filesystem>
#include "runtime_config.hpp"

using namespace hml;
namespace fs = std::filesystem;

namespace {
std::string getenv_s(const char* n) { const char* v = std::getenv(n); return v ? v : ""; }
void unset(const char* n)
{
#ifdef _WIN32
    _putenv_s(n, "");
#else
    unsetenv(n);
#endif
}
} // namespace

TEST_SUITE("functional suitability") {
TEST_CASE("runtime config: the project (relative to the file), the environment and the options; comments allowed")
{
    const RuntimeConfig c = parse_runtime_config(R"({
        // the device's HMI
        "project": "microgrid/project.json",
        "env": { "SDL_VIDEODRIVER": "x11", "DISPLAY": ":0", "HML_INPUT_LOG": 1, "FLAG": true },
        "args": [ "--stats", 10, "--lang", "en" ]
    })", "/opt/hml");
    CHECK(c.problems.empty());
    CHECK(fs::u8path(c.project) == fs::u8path("/opt/hml/microgrid/project.json").lexically_normal());
    REQUIRE(c.env.size() == 4);
    auto env = [&](const char* n) { for(const auto& [k, v] : c.env) if(k == n) return v; return std::string("(none)"); };
    CHECK(env("SDL_VIDEODRIVER") == "x11");
    CHECK(env("DISPLAY") == ":0");
    CHECK(env("HML_INPUT_LOG") == "1");
    CHECK(env("FLAG") == "1");                                  // (true)
    CHECK(c.args == std::vector<std::string>{ "--stats", "10", "--lang", "en" });
    // an absolute project stays
    const RuntimeConfig a = parse_runtime_config(R"({ "project": "/srv/p/project.json" })", "/opt/hml");
    CHECK(fs::u8path(a.project) == fs::u8path("/srv/p/project.json"));
}

TEST_CASE("runtime config: the environment never goes over a variable that is set already")
{
    unset("HML_TEST_CFG_A");
    unset("HML_TEST_CFG_B");
#ifdef _WIN32
    _putenv_s("HML_TEST_CFG_B", "from the shell");
#else
    setenv("HML_TEST_CFG_B", "from the shell", 1);
#endif
    const RuntimeConfig c = parse_runtime_config(R"({ "env": { "HML_TEST_CFG_A": "a", "HML_TEST_CFG_B": "b" } })", "");
    const std::vector<std::string> kept = apply_runtime_env(c);
    CHECK(getenv_s("HML_TEST_CFG_A") == "a");
    CHECK(getenv_s("HML_TEST_CFG_B") == "from the shell");
    CHECK(kept == std::vector<std::string>{ "HML_TEST_CFG_B" });
    unset("HML_TEST_CFG_A");
    unset("HML_TEST_CFG_B");
}
}

TEST_SUITE("reliability") {
TEST_CASE("runtime config: a file that is wrong is reported and used as far as it is right")
{
    CHECK(parse_runtime_config("{ not json", "").problems.size() == 1);
    CHECK(parse_runtime_config("[1, 2]", "").problems.size() == 1);
    const RuntimeConfig c = parse_runtime_config(R"({ "project": 5, "env": { "A=B": "x", "OK": "1", "BAD": [1] }, "args": [ "--stats", {} ], "colour": 1 })", "");
    CHECK(c.project.empty());
    CHECK(c.env.size() == 1);
    CHECK(c.args == std::vector<std::string>{ "--stats" });
    CHECK(c.problems.size() == 5);                              // project, A=B, BAD, {}, colour
}

TEST_CASE("runtime config: found next to the executable; HML_CONFIG names another file")
{
    const fs::path dir = fs::temp_directory_path() / "hml_test_runtime_config";
    fs::remove_all(dir);
    fs::create_directories(dir / "other");
    { std::FILE* f = std::fopen((dir / "hml_runtime.json").string().c_str(), "wb"); std::fputs(R"({ "project": "p/project.json" })", f); std::fclose(f); }
    { std::FILE* f = std::fopen((dir / "other" / "x.json").string().c_str(), "wb"); std::fputs(R"({ "args": [ "--stats", "5" ] })", f); std::fclose(f); }
    unset("HML_CONFIG");
    RuntimeConfig c = load_runtime_config(dir.u8string());
    CHECK(fs::u8path(c.path) == dir / "hml_runtime.json");
    CHECK(fs::u8path(c.project) == (dir / "p" / "project.json").lexically_normal());
#ifdef _WIN32
    _putenv_s("HML_CONFIG", (dir / "other" / "x.json").string().c_str());
#else
    setenv("HML_CONFIG", (dir / "other" / "x.json").string().c_str(), 1);
#endif
    c = load_runtime_config(dir.u8string());
    CHECK(c.args.size() == 2);
#ifdef _WIN32
    _putenv_s("HML_CONFIG", (dir / "nothing.json").string().c_str());
#else
    setenv("HML_CONFIG", (dir / "nothing.json").string().c_str(), 1);
#endif
    c = load_runtime_config(dir.u8string());
    CHECK(c.problems.size() == 1);                              // (named, and not there: said)
    unset("HML_CONFIG");
    fs::remove_all(dir);
}
}
