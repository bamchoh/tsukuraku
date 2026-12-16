// Fuzz target (#798): a project's Lua code, as a script or an action's "code" is - compiled and run in the runtime's
// sandbox (no files, no load, a time limit, bounded string functions) with three tags. The whole input is the code.
// What must hold: no crash, no sanitizer report, no run longer than the time limit (libFuzzer's -timeout).
#include "fuzz_input.hpp"
#include "script.hpp"
#include "tag.hpp"
#ifdef HML_LIBFUZZER
#include "lvgl.h"
#include "ui.hpp"
#include "util.hpp"
#endif

namespace {

void set_up()
{
#ifdef HML_LIBFUZZER
    // (once: headless LVGL and the UI, as hml_runtime --check has them - goto_screen, back, call reach them.
    // hml_tests has its own: the fixture's Runtime)
    static bool ready = false;
    if(!ready) {
        ready = true;
        lv_init();
        lv_tick_set_cb([]() -> uint32_t { return hml::millis(); });
        static uint32_t buf[320 * 40];
        lv_display_t* disp = lv_display_create(320, 240);
        lv_display_set_buffers(disp, buf, nullptr, sizeof(buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
        lv_display_set_flush_cb(disp, [](lv_display_t* d, const lv_area_t*, uint8_t*) { lv_display_flush_ready(d); });
        hml::ui().init(nullptr, hml::AppCallbacks{ [] {}, [] {}, [](hml::RestartTarget) {} });
    }
#endif
    using hml::TagType;
    using hml::Value;
    if(!hml::tags().find("a")) { Value v = Value::number(1, TagType::Int); hml::tags().create("a", TagType::Int, &v, false, 0, 0); }
    if(!hml::tags().find("f")) { Value v = Value::number(2.5, TagType::Float); hml::tags().create("f", TagType::Float, &v, true, -100, 100); }
    if(!hml::tags().find("s")) { Value v = Value::string("text"); hml::tags().create("s", TagType::String, &v, false, 0, 0); }
}

} // namespace

HML_FUZZ_TARGET(lua)
{
    set_up();
    hml::ScriptEngine engine;
    engine.set_timeout_ms(50);
    const std::string code(reinterpret_cast<const char*>(data), size);
    (void)engine.exec(code, "fuzz");
    return 0;
}
