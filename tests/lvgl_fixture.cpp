#include "lvgl_fixture.hpp"
#include <doctest.h>
#include <chrono>
#include <map>
#include <thread>
#include <vector>
#include "schedule.hpp"
#include "src/misc/lv_timer_private.h"
#include "users.hpp"
#include "device_state.hpp"
#include "project.hpp"
#include "script.hpp"
#include "system_i18n.hpp"
#include "system_settings.hpp"
#include "texts.hpp"
#include "ui.hpp"
#include "write_watch.hpp"

namespace hmltest {

namespace {

constexpr int32_t kW = 320, kH = 240;
alignas(64) uint8_t s_buf[kW * 40 * 4];      // partial render buffer, 40 lines of XRGB8888

Lvgl s_inst;                                   // plain static: safe to touch from LVGL callbacks during init
bool s_ready = false;

uint32_t tick_cb() { return s_inst.tick; }

void flush_cb(lv_display_t* disp, const lv_area_t*, uint8_t*)
{
    s_inst.flushes++;
    lv_display_flush_ready(disp);
}

} // namespace

Lvgl& Lvgl::get()
{
    Lvgl& inst = s_inst;
    if(!s_ready) {
        s_ready = true;                        // set first: lv_init / lv_display_create already call the tick callback
        lv_init();
        lv_tick_set_cb(tick_cb);
        inst.disp = lv_display_create(kW, kH);
        lv_display_set_buffers(inst.disp, s_buf, nullptr, sizeof(s_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
        lv_display_set_flush_cb(inst.disp, flush_cb);
        hml::start_log_watch();                // (one timer for the whole run, as in the runtime: here from the start, not from the first test that loads a project)
    }
    return inst;
}

void Lvgl::advance(uint32_t ms, uint32_t step)
{
    if(step == 0) step = 1;
    for(uint32_t t = 0; t < ms; t += step) {
        tick += (ms - t < step) ? ms - t : step;
        lv_timer_handler();
        hml::network_writes().run();
        hml::tags().dispatch(false);
    }
}

void Lvgl::render()
{
    lv_refr_now(disp);
}

// ---------------------------------------------------------------- what a test leaves behind
// A timer that goes on running, a schedule, a driver, a project that stays loaded, something on the top layer: the
// next test starts with it, and fails - or passes - for a reason that is not in it (a timer of the data transfers held
// tags that were gone; a project left loaded was read again by a later test's "Apply" and its screens built under
// that test). Looked at when a Runtime comes and when it goes; what is more than before is a failed check of the
// test that left it, so a new leak is found where it is made.
namespace {

struct Seen {
    std::map<lv_timer_cb_t, int> timers;             // how many timers call this
    std::map<lv_timer_cb_t, uint32_t> period;
    int      indevs = 0;
    uint32_t top = 0, sys = 0;                       // children of the top and the system layer
    size_t   schedules = 0, drivers = 0;
    bool     project = false;
};

Seen look()
{
    Seen s;
    for(lv_timer_t* t = lv_timer_get_next(nullptr); t; t = lv_timer_get_next(t)) { s.timers[t->timer_cb]++; s.period[t->timer_cb] = t->period; }
    for(lv_indev_t* i = lv_indev_get_next(nullptr); i; i = lv_indev_get_next(i)) s.indevs++;
    s.top = lv_obj_get_child_count(lv_layer_top());
    s.sys = lv_obj_get_child_count(lv_layer_sys());
    s.schedules = hml::scheduler().count();
    s.drivers = hml::drivers().all().size();
    s.project = !hml::project().root().is_null();
    return s;
}

// what `now` has that `before` had not
std::vector<std::string> more(const Seen& now, const Seen& before)
{
    std::vector<std::string> out;
    for(const auto& [cb, n] : now.timers) {
        const auto b = before.timers.find(cb);
        const int had = b == before.timers.end() ? 0 : b->second;
        if(n > had) out.push_back(std::to_string(n - had) + " LVGL timer(s) with a period of " + std::to_string(now.period.at(cb)) + " ms");
    }
    if(now.indevs > before.indevs) out.push_back(std::to_string(now.indevs - before.indevs) + " input device(s)");
    if(now.top > before.top) out.push_back(std::to_string(now.top - before.top) + " object(s) on the top layer");
    if(now.sys > before.sys) out.push_back(std::to_string(now.sys - before.sys) + " object(s) on the system layer");
    if(now.schedules > before.schedules) out.push_back(std::to_string(now.schedules - before.schedules) + " schedule(s)");
    if(now.drivers > before.drivers) out.push_back(std::to_string(now.drivers - before.drivers) + " driver(s) in drivers()");
    if(now.project && !before.project) out.push_back("a project that is still loaded (project().unload())");
    return out;
}

} // namespace

// ---------------------------------------------------------------- what stays set although nothing holds it
// The language of the system screens, the font file of a project, the language and texts of a project, who is logged
// in and what the login screen holds: a project that is loaded sets them, and so does a test by hand. They belong to
// no object, so they stayed for the tests that came after - "Data log g: writing ..." was Japanese after a test with
// a Japanese project, a font of a file was given for "montserrat_16", a user stayed picked on the login screen. In
// the order of the files nobody saw it; `--order-by=rand` did (review 5 MD3).
// A Runtime puts them back when it comes and when it goes. A test without one, or one that sets them after its
// Runtime went, is told by test_main.cpp after the test: the run fails and names it.
std::vector<std::string> globals_changed()
{
    std::vector<std::string> out;
    if(hml::system_language() != "en") out.push_back("the language of the system screens ('" + hml::system_language() + "': set_system_language(\"en\"))");
    if(hml::has_font_file()) out.push_back("the font file of a project (set_font_file(\"\"))");
    if(!hml::texts().languages().empty()) out.push_back("the languages and texts of a project (texts().clear())");
    if(hml::users().enabled() || hml::users().level() != 0) out.push_back("the users of a project (users().clear())");
    if(hml::login_screen_touched()) out.push_back("a user or a PIN on the login screen (users().clear())");
    return out;
}

void reset_globals()
{
    hml::set_system_language("en");
    hml::set_font_file("");
    hml::texts().clear();
    hml::users().clear();                       // (and what the login screen holds)
    hml::set_keyboard_light(false);             // (Project::load sets it from "theme": "dark" - the keys of the next test were light)
}

namespace {

Seen s_start, s_last;                               // when the Runtime that lives came (after its own set-up); when the last one went
bool s_have_last = false;

void say(const char* who, const std::vector<std::string>& what)
{
    for(const std::string& w : what) FAIL_CHECK((std::string(who) + w));
}

} // namespace

Runtime::Runtime()
{
    lv_display_t* disp = Lvgl::get().disp;
    if(s_have_last) say("left behind by a test without a Runtime, or after its Runtime went: ", more(look(), s_last));
    // A test that applied a project's theme (its colours, its font file) must not hand it to the
    // tests after it: every test starts from LVGL's default theme and the built-in font.
    lv_display_set_theme(disp, lv_theme_default_init(disp, lv_palette_main(LV_PALETTE_BLUE), lv_palette_main(LV_PALETTE_RED), false, LV_FONT_DEFAULT));
    for(lv_obj_t* layer : { lv_display_get_layer_top(disp), lv_display_get_layer_sys(disp) })
        if(layer) lv_obj_remove_local_style_prop(layer, LV_STYLE_TEXT_FONT, LV_PART_MAIN);
    hml::scripts().clear();
    hml::project().stop_logs();
    hml::tags().clear();
    reset_globals();
    hml::ui().init(nullptr, hml::AppCallbacks{ [this] { reload_requests++; }, [this] { exit_requests++; },
                                               [this](hml::RestartTarget t) { restart_requests++; last_restart = t; } });
    hml::system_settings().clear();
    hml::system_settings().register_actions();
    hml::device_state_set_dir("");              // (what a device keeps about itself: nothing, unless a test names a folder)
    hml::users().clear();
    hml::users().set_clock(nullptr, nullptr);
    hml::register_user_actions();
    drivers.register_builtins();
    s_start = look();
}

Runtime::~Runtime()
{
    drivers.stop_all();
    hml::drivers().stop_all();
    hml::scripts().clear();
    hml::project().stop_logs();
    hml::ui().unload_all();
    hml::write_watch_reset();
    hml::texts().set_on_change(nullptr);        // (a switch of the language asks for the screens to be built again, later: not in the next test)
    hml::tags().clear();
    reset_globals();                            // (after the tags: the texts and the users have tags of their own)
    s_last = look();
    s_have_last = true;
    say("this test leaves behind: ", more(s_last, s_start));
    // (said, and then put away: the next test that leaves project() loaded is told too, not hidden behind this one)
    if(s_last.project) { hml::project().unload(); s_last = look(); }
}

std::vector<std::string> Runtime::left_behind() { return more(look(), s_start); }

bool Runtime::wait_writable(uint32_t timeout_ms)
{
    const auto t0 = std::chrono::steady_clock::now();
    for(;;) {
        hml::network_writes().run();
        hml::tags().dispatch(false);
        bool all = true;
        for(hml::DriverRegistry* reg : { &drivers, &hml::drivers() })
            for(hml::Driver* d : reg->all()) all = all && (d->link_state() < 0 || d->takes_writes());
        if(all) return true;
        if(std::chrono::steady_clock::now() - t0 > std::chrono::milliseconds(timeout_ms)) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

hml::Tag* Runtime::tag(const std::string& name, hml::TagType type, double init)
{
    hml::Value v = hml::Value::number(init, type);
    return hml::tags().create(name, type, &v, false, 0, 0);
}

hml::Tag* Runtime::tag(const std::string& name, hml::TagType type, double init, double min, double max)
{
    hml::Value v = hml::Value::number(init, type);
    return hml::tags().create(name, type, &v, true, min, max);
}

hml::Tag* Runtime::tag(const std::string& name, const std::string& init)
{
    hml::Value v = hml::Value::string(init);
    return hml::tags().create(name, hml::TagType::String, &v, false, 0, 0);
}


lv_color32_t pixel(lv_obj_t* screen, int32_t x, int32_t y)
{
    lv_color32_t out{};
    lv_draw_buf_t* snap = lv_snapshot_take(screen, LV_COLOR_FORMAT_XRGB8888);
    REQUIRE(snap != nullptr);
    REQUIRE(x >= 0);
    REQUIRE(y >= 0);
    REQUIRE(static_cast<uint32_t>(x) < static_cast<uint32_t>(snap->header.w));
    REQUIRE(static_cast<uint32_t>(y) < static_cast<uint32_t>(snap->header.h));
    const uint8_t* row = static_cast<const uint8_t*>(snap->data) + static_cast<size_t>(y) * snap->header.stride;
    out = reinterpret_cast<const lv_color32_t*>(row)[x];
    lv_draw_buf_destroy(snap);
    return out;
}

bool color_near(lv_color32_t a, uint32_t rgb, int tol)
{
    auto d = [](int p, int q) { return p > q ? p - q : q - p; };
    return d(a.red, static_cast<int>((rgb >> 16) & 0xff)) <= tol && d(a.green, static_cast<int>((rgb >> 8) & 0xff)) <= tol
        && d(a.blue, static_cast<int>(rgb & 0xff)) <= tol;
}
} // namespace hmltest
