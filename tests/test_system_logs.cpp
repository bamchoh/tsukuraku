// System > Operation log / System log: the logs on the device's own system settings (src/system_logs.cpp).
#include <doctest.h>
#include <filesystem>
#include <fstream>
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "system_settings.hpp"

using namespace hml;
namespace fs = std::filesystem;

namespace {
struct Dir {
    fs::path dir = fs::temp_directory_path() / "hml_test_system_logs";
    Dir() { fs::remove_all(dir); fs::create_directories(dir); }
    ~Dir() { std::error_code ec; fs::remove_all(dir, ec); }
    std::string write(const char* text) const
    {
        std::ofstream f(dir / "project.json", std::ios::binary);
        f << text;
        return (dir / "project.json").generic_string();
    }
};
} // namespace

TEST_SUITE("functional suitability") {
TEST_CASE("system logs: the pages are there for the logs the project records, read only, under Service")
{
    hmltest::Runtime rt;
    Dir d;
    {
        Project p;
        REQUIRE(p.load(d.write(R"({ "tags": [ { "name": "x" } ], "operation_log": { "path": "op.db" }, "system_log": { "path": "sys.db" } })")));
        SettingsPage* op = system_settings().page("oplog");
        SettingsPage* sys = system_settings().page("syslog");
        REQUIRE(op != nullptr);
        REQUIRE(sys != nullptr);
        CHECK_FALSE(op->has_apply());
        const json rows = op->custom_rows(false, 16);
        REQUIRE(rows.is_array());
        CHECK(rows[0]["type"] == "log_view");
        CHECK(rows[0]["source"] == "operation");
        CHECK(sys->custom_rows(true, 14)[0]["source"] == "system");
        CHECK(sys->custom_rows(true, 14)[0]["columns"].size() == 3);       // (a small display: fewer columns)
        p.unload();
    }
    {
        Project p;
        REQUIRE(p.load(d.write(R"({ "tags": [ { "name": "x" } ] })")));
        CHECK(system_settings().page("oplog") == nullptr);                  // nothing recorded: no page
        CHECK(system_settings().page("syslog") == nullptr);
        p.unload();
    }
}
}
