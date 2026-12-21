// sys.health.*: how the device is doing, as tags (src/health.hpp).
#include <doctest.h>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include "health.hpp"
#include "lvgl_fixture.hpp"
#include "tag.hpp"
#include "temp_dir.hpp"

using namespace hml;
namespace fs = std::filesystem;

TEST_SUITE("functional suitability") {
TEST_CASE("health: the tags are there and a sample fills them - memory held, disk free, uptime")
{
    hmltest::Runtime rt;
    health_create_tags();
    for(const char* n : { "sys.health.uptime", "sys.health.cpu", "sys.health.memory", "sys.health.disk_free", "sys.health.loop_busy", "sys.health.fps" })
        CHECK_MESSAGE(tags().find(n) != nullptr, n);
    health_note_pass(1000);
    health_update();
#if defined(_WIN32) || defined(__linux__)
    CHECK(tags().find("sys.health.memory")->get_number() > 1);         // (the tests hold more than a MB)
#else
    CHECK(tags().find("sys.health.memory")->get_number() == 0);        // (not known on macOS: os::process_memory_mb)
#endif
    CHECK(tags().find("sys.health.disk_free")->get_number() > 0);
    CHECK(tags().find("sys.health.uptime")->get_number() >= 0);
    const double busy = tags().find("sys.health.loop_busy")->get_number();
    CHECK(busy >= 0);
    CHECK(busy <= 100);
}

TEST_CASE("health: CPU in % of one core; the temperature from the kernel's millidegrees")
{
    CHECK(health_cpu_percent(500000, 1000000) == doctest::Approx(50));
    CHECK(health_cpu_percent(2000000, 1000000) == doctest::Approx(200));   // two cores busy
    CHECK(health_cpu_percent(1, 0) == 0);
    const hmltest::TempDir tmp("hml_test_thermal");
    const fs::path f = tmp / "temp";
    { std::FILE* o = std::fopen(f.string().c_str(), "wb"); std::fputs("48312\n", o); std::fclose(o); }
    CHECK(health_read_temperature(f.string()) == doctest::Approx(48.312));
    fs::remove(f);
    CHECK(std::isnan(health_read_temperature(f.string())));                // no sensor
}
}

TEST_CASE("health: sys.health.fps counts the frames drawn, none while nothing changes (#642)")
{
    hmltest::Runtime rt;
    health_create_tags();
    lv_display_t* d = lv_display_get_default();
    REQUIRE(d);
    health_attach_display(d);
    health_update();                                                  // (from now)
    for(int i = 0; i < 5; i++) { lv_obj_invalidate(lv_screen_active()); lv_refr_now(d); }
    health_update();
    CHECK(tags().find("sys.health.fps")->get_number() > 0);
    lv_refr_now(d);                                                   // (nothing invalid: no frame)
    health_update();
    CHECK(tags().find("sys.health.fps")->get_number() == 0);
}
