// hml_runtime.json: how the runtime is started without arguments (src/runtime_config.hpp).
#include <doctest.h>
#include <cstdlib>
#include <cstdio>
#ifndef _WIN32
#  include <unistd.h>
#endif
#include <filesystem>
#include "runtime_config.hpp"
#include "start_message.hpp"
#include "system_i18n.hpp"
#include "util.hpp"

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

TEST_SUITE("functional suitability") {
TEST_CASE("runtime config: without a project named - what was deployed, else the only project in projects/")
{
    const fs::path home = fs::temp_directory_path() / "hml_test_default_project";
    fs::remove_all(home);
    auto project = [&](const char* name) {
        fs::create_directories(home / "projects" / name);
        std::FILE* f = std::fopen((home / "projects" / name / "project.json").string().c_str(), "wb");
        std::fputs("{}", f);
        std::fclose(f);
    };
    std::string from;
    std::vector<std::string> looked;
    CHECK(find_default_project(home.u8string(), &from, &looked).empty());           // nothing
    CHECK(looked.size() == 2);
    project("pump");
    CHECK(fs::u8path(find_default_project(home.u8string(), &from, nullptr)) == home / "projects" / "pump" / "project.json");
    CHECK(from.find("only project") != std::string::npos);
    project("factory");
    looked.clear();
    CHECK(find_default_project(home.u8string(), &from, &looked).empty());           // two: which one is not guessed
    CHECK(looked.back().find("there are 2") != std::string::npos);
    { std::FILE* f = std::fopen((home / "active_project").string().c_str(), "wb"); std::fputs("projects/factory/project.json\n", f); std::fclose(f); }
    CHECK(fs::u8path(find_default_project(home.u8string(), &from, nullptr)) == home / "projects" / "factory" / "project.json");
    CHECK(from == "active_project");
    fs::remove_all(home);
}

#ifndef _WIN32
TEST_CASE("runtime config: the environment a service lacks - the session folder, and DISPLAY when an X server runs")
{
    const fs::path root = fs::temp_directory_path() / "hml_test_default_env";
    fs::remove_all(root);
    fs::create_directories(root / "run" / std::to_string(getuid()));
    fs::create_directories(root / "x11");
    const char* keep[] = { "XDG_RUNTIME_DIR", "DISPLAY", "WAYLAND_DISPLAY" };
    std::string saved[3];
    for(int i = 0; i < 3; i++) { saved[i] = getenv_s(keep[i]); unset(keep[i]); }
    auto has = [](const std::vector<EnvDefault>& v, const char* n) { for(const auto& d : v) if(d.name == n) return d.value; return std::string(); };
    std::vector<EnvDefault> d = default_env((root / "run").string(), (root / "x11").string());
    CHECK(has(d, "XDG_RUNTIME_DIR") == (root / "run" / std::to_string(getuid())).string());
    CHECK(has(d, "DISPLAY").empty());                            // no X server
    { std::FILE* f = std::fopen((root / "x11" / "X0").string().c_str(), "wb"); std::fclose(f); }
    d = default_env((root / "run").string(), (root / "x11").string());
    CHECK(has(d, "DISPLAY") == ":0");
    setenv("WAYLAND_DISPLAY", "wayland-0", 1);                   // Wayland named: left to it
    setenv("XDG_RUNTIME_DIR", "/elsewhere", 1);                  // set already: left
    d = default_env((root / "run").string(), (root / "x11").string());
    CHECK(d.empty());
    for(int i = 0; i < 3; i++) { if(saved[i].empty()) unset(keep[i]); else setenv(keep[i], saved[i].c_str(), 1); }
    fs::remove_all(root);
}
#endif
}

TEST_CASE("start by a double click: the options that print keep the console; the message box texts are translated" * doctest::test_suite("portability"))
{
    // (review 3 PCP4: a double click opened a black console, and with no project the explanation vanished with it)
    auto cli = [](std::vector<const char*> a) { a.insert(a.begin(), "hml_runtime"); return start_message_cli(static_cast<int>(a.size()), const_cast<char**>(a.data())); };
    CHECK_FALSE(cli({}));                                    // a double click: no arguments
    CHECK_FALSE(cli({ "projects/demo/project.json" }));
    CHECK_FALSE(cli({ "--fullscreen", "p.json" }));
    for(const char* o : { "--help", "--version", "--check", "--render", "--capabilities", "--capabilities-json", "--print-config", "--list-serial-ports", "--export-alarm-log" })
        CHECK_MESSAGE(cli({ "p.json", o }), o);
    // a start from a terminal or from ctest is not alone: nothing changes, nothing pops up
    start_message_begin(false);
    CHECK_FALSE(start_message_alone());
    start_message_fail("The runtime cannot start", "No project to run.");       // (not alone: does nothing)
    CHECK(recent_log_errors().size() <= 6);
    for(const char* lang : { "ja", "de", "zh" })
        for(const char* s : { "The runtime cannot start", "No project to run.", "Looked at:", "The project file cannot be opened:", "The project cannot be started:", "The window cannot be opened:",
                              "Name one (hml_runtime <project.json>), deploy one from the designer, or put it in projects/<name>/ next to the runtime." })
            CHECK_MESSAGE(sys_text_known(s, lang), lang << ": " << s);
}