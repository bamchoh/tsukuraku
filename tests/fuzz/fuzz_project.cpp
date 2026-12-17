// Fuzz target (#798): a project.json, as hml_runtime --check takes it - checked (check_project), loaded (tags, texts,
// users, alarms ...), the drivers' settings read by the drivers (nothing connects), every screen built and shown once,
// then unloaded. The whole input is the file; its screens are written into it ("screens": [ { ... } ]), as a file
// beside it is not there. The project's logs are not started (SQLite files), nor its drivers.
// What must hold: no crash, no sanitizer report, no leak from one input to the next.
#include "fuzz_input.hpp"
#include "check.hpp"
#include "driver.hpp"
#include "project.hpp"
#include "script.hpp"
#include "system_i18n.hpp"
#include "system_settings.hpp"
#include "tag.hpp"
#include "texts.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "util.hpp"
#include "lvgl.h"
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;

// The folder of this run: project.json and whatever loading it writes beside it (kept values: retain).
fs::path folder()
{
    static fs::path dir;
    if(dir.empty()) {
        std::error_code ec;
        dir = fs::temp_directory_path(ec) / ("hml-fuzz-project-" + std::to_string(hml::millis()) + "-" + std::to_string(reinterpret_cast<uintptr_t>(&dir) & 0xffff));
    }
    return dir;
}

void set_up()
{
#ifdef HML_LIBFUZZER
    // (once: headless LVGL and the UI, as hml_runtime --check has them. hml_tests has its own: the fixture's Runtime)
    static bool ready = false;
    if(!ready) {
        ready = true;
        hml::set_log_quiet(true);
        lv_init();
        lv_tick_set_cb([]() -> uint32_t { return hml::millis(); });
        static uint32_t buf[320 * 40];
        lv_display_t* disp = lv_display_create(320, 240);
        lv_display_set_buffers(disp, buf, nullptr, sizeof(buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
        lv_display_set_flush_cb(disp, [](lv_display_t* d, const lv_area_t*, uint8_t*) { lv_display_flush_ready(d); });
        hml::start_log_watch();
    }
#endif
    hml::scripts().clear();
    hml::tags().clear();
    hml::ui().init(nullptr, hml::AppCallbacks{ [] {}, [] {}, [](hml::RestartTarget) {} });
    hml::system_settings().clear();
    hml::system_settings().register_actions();
    hml::users().clear();
    hml::register_user_actions();
}

// Everything the input set, put back - as the tests' Runtime does when it goes (tests/lvgl_fixture.cpp).
void tear_down()
{
    hml::drivers().stop_all();
    hml::scripts().clear();
    hml::project().stop_logs();
    hml::ui().unload_all();
    hml::project().unload();
    hml::tags().clear();
    hml::set_system_language("en");
    hml::set_font_file("");
    hml::texts().clear();
    hml::users().clear();
    hml::set_keyboard_light(false);
}

void settle(int passes)
{
    for(int i = 0; i < passes; i++) { hml::tags().dispatch(false); lv_timer_handler(); }
}

} // namespace

HML_FUZZ_TARGET(project)
{
    const fs::path dir = folder();
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    const fs::path file = dir / "project.json";
    {
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    }
    const std::string path = file.generic_u8string();

    set_up();
    std::vector<std::string> screens;
    std::vector<hml::SysTagUse> sys_uses;
    std::vector<hml::CheckProblem> advice;
    (void)hml::check_project(path, &screens, &sys_uses, &advice);
    if(hml::project().load(path)) {
        hml::project().apply_theme(lv_display_get_default());
        {
            hml::DriverRegistry reg;                 // (the settings of the drivers, read by them; nothing connects)
            reg.register_builtins();
            reg.check(hml::project().section("drivers"));
        }
        hml::project().build_screens();
        for(const std::string& name : screens) {
            bool popup = false;
            if(!hml::ui().has_screen(name, &popup)) continue;
            if(popup) (void)hml::ui().open_popup(name);
            else (void)hml::ui().show_screen(name, "none");
            settle(2);
            while(hml::ui().close_popup()) {}
        }
        lv_refr_now(nullptr);
    }
    tear_down();
    fs::remove_all(dir, ec);
    return 0;
}
