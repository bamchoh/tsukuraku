// Review 4 (#410) SEC2: no action of a project writes outside its folder, whatever file name it is given. Every
// registered action is called with every name: over 2 s on a slow CI machine, so a medium test (#767; it was in
// test_security_input.cpp).
#include <doctest.h>
#include "lvgl_fixture.hpp"

#include "alarm_summary_view.hpp"
#include "data_log.hpp"
#include "operation_log.hpp"
#include "project.hpp"
#include "system_log.hpp"
#include "ui.hpp"
#include "temp_dir.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

struct TempDir {
    hmltest::TempDir tmp{ "hml_actions_test" };
    fs::path dir = tmp.path();
    TempDir()
    {
        fs::create_directories(dir / "screens");
    }
    ~TempDir()
    {
        project().stop_logs();              // close the databases before deleting them
    }
    std::string file(const std::string& rel) const { return (dir / rel).generic_string(); }
    std::string write(const std::string& rel, const std::string& text) const
    {
        fs::create_directories((dir / rel).parent_path());
        std::ofstream f(dir / rel, std::ios::binary);
        f << text;
        return file(rel);
    }
};

std::string read_all(const std::string& path)
{
    std::ifstream f(fs::u8path(path), std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

} // namespace

TEST_CASE("input: no action of a project writes outside its folder, whatever name it is given - every registered action (review 4 SEC2)")
{
    Runtime rt;
    TempDir t;
    TempDir outside;
    outside.write("victim.txt", "IMPORTANT");
    outside.write("victim.csv", "IMPORTANT");
    t.write("project.json", R"~({
      "tags": [ { "name": "temp", "type": "float", "init": 20 }, { "name": "lot", "type": "string", "init": "a" } ],
      "data_log": { "groups": [ { "name": "g", "trigger": "manual", "tags": ["temp"] } ] },
      "alarms": { "items": [ { "name": "hot", "tag": "temp", "condition": "gt", "value": 25 } ] },
      "operation_log": {}, "system_log": {},
      "recipes": { "books": [ { "name": "b", "items": ["temp"], "recipes": [ { "name": "A", "values": { "temp": 1 } } ] } ] },
      "sound": {}, "mail": { "host": "h", "from": "a@b.c", "to": "x@y.z" }
    })~");
    REQUIRE(project().load(t.file("project.json")));
    REQUIRE(system_log().open(project().info().system_log));
    project().start_logs();
    system_log().add(LogLevel::Warn, "chosen by a script");
    system_log().flush();
    operation_log().record("screen", "x");
    data_log().sample("g");

    const std::vector<std::string> names = ui().action_names();
    for(const char* must : { "system_log.export", "data_log.export", "alarm_log.export", "operation_log.export", "recipe.export", "recipe.import", "alarm.export_summary" })
        CHECK_MESSAGE(std::find(names.begin(), names.end(), must) != names.end(), must);
    const std::vector<std::string> targets{ outside.file("victim.txt"), outside.file("victim.csv"), outside.file("new.csv"), outside.file("new.db"),
                                            "../hml_input_escape.csv", "..\\hml_input_escape.csv" };
    for(const std::string& name : names) {
        // (what another test registered and left behind holds what that test no longer has)
        if(name == "test.fn" || name == "echo" || name == "demo.fn") continue;
        for(const std::string& target : targets)
            for(const char* before : { "", "g,", "b,", "A,", "0,", "x\n" }) ui().call_action(name, before + target);
    }
    alarm_summary_wait_idle();
    system_log().flush();

    CHECK(read_all(outside.file("victim.txt")) == "IMPORTANT");
    CHECK(read_all(outside.file("victim.csv")) == "IMPORTANT");
    size_t files = 0;
    for(const auto& e : fs::directory_iterator(outside.dir)) { (void)e; files++; }
    CHECK(files == 3);                                           // victim.txt, victim.csv, screens/
    CHECK_FALSE(fs::exists(t.dir.parent_path() / "hml_input_escape.csv"));

    // the same export inside the project is written (the walk above proves nothing if exports do nothing at all)
    ui().call_action("system_log.export", "exports/system.csv");
    CHECK(read_all(t.file("exports/system.csv")).find("chosen by a script") != std::string::npos);
    ui().call_action("system_log.export", "");                   // no name: next to the database
    bool by_default = false;
    for(const auto& e : fs::directory_iterator(t.dir / "logs")) by_default = by_default || e.path().filename().generic_string().rfind("system-log-", 0) == 0;
    CHECK(by_default);
    system_log().close();
    project().stop_logs();

    // --check: none of them is run
    TempDir scratch;
    REQUIRE(project().load(t.file("project.json")));
    project().start_logs(false, scratch.dir.generic_string());
    ui().call_action("system_log.export", "check.csv");
    CHECK_FALSE(fs::exists(t.dir / "check.csv"));
    project().stop_logs();
    project().unload();
}
