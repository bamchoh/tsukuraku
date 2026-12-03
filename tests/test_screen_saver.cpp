// Screen saver (screen_saver.hpp). Grouped by ISO/IEC 25010 characteristic.
#include <doctest.h>
#include "alarm.hpp"
#include "lvgl_fixture.hpp"
#include "screen_saver.hpp"
#include "window_mode.hpp"
#include "system_settings.hpp"
#include "users.hpp"
#include "util.hpp"

#include <atomic>
#include <cmath>
#include <filesystem>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

// A touch panel the test drives: LVGL reads it on every timer run (a real press, not an event).
struct Finger {
    lv_indev_t* indev = nullptr;
    lv_point_t  point{ 0, 0 };
    bool        pressed = false;
    static void read(lv_indev_t* i, lv_indev_data_t* d)
    {
        auto* self = static_cast<Finger*>(lv_indev_get_user_data(i));
        d->point = self->point;
        d->state = self->pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    }
    Finger()
    {
        indev = lv_indev_create();
        lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(indev, &Finger::read);
        lv_indev_set_user_data(indev, this);
    }
    ~Finger() { lv_indev_delete(indev); }
    void tap(lv_obj_t* obj, Runtime& rt)
    {
        lv_area_t a;
        lv_obj_get_coords(obj, &a);
        point = { (a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2 };
        pressed = true; rt.advance(60, 10);
        pressed = false; rt.advance(60, 10);
    }
};

struct Fixture {
    Runtime rt;
    uint32_t idle = 0;
    Tag* count;
    lv_obj_t* button = nullptr;
    fs::path dir;
    Fixture(const char* cfg = R"~({ "after_s": 60 })~")
    {
        static std::atomic<int> n{ 0 };
        dir = fs::temp_directory_path() / ("hml_screen_saver_test_" + std::to_string(n++));
        fs::remove_all(dir);
        fs::create_directories(dir);
        count = rt.tag("count", TagType::Int, 0);
        json c = json::parse(cfg);
        screen_saver().configure(&c, nullptr, (dir / "project.local.json").generic_string());
        screen_saver().set_clock([this] { return idle; });
        json scr = json::parse(R"~({ "name": "main", "children": [
            { "type": "button", "x": 0, "y": 0, "w": "100%", "h": "100%", "text": "+1", "on_click": { "action": "inc", "tag": "count" } } ] })~");
        REQUIRE(ui().build_screen(scr, ""));
        REQUIRE(ui().show_screen("main", "none"));
        button = lv_obj_get_child(lv_screen_active(), 0);
        rt.advance(50);
        lv_obj_update_layout(lv_screen_active());
    }
    ~Fixture()
    {
        screen_saver().set_clock(nullptr);
        screen_saver().clear();
        alarms().clear();
        users().clear();
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    double tag(const char* n) { return tags().find(n)->get_number(); }
};

} // namespace

// ================================================================ functional suitability

TEST_CASE("screen saver: dark after the time without input; the waking touch presses nothing")
{
    Fixture f;
    Finger finger;
    finger.tap(f.button, f.rt);
    CHECK(f.count->get_number() == 1);                          // the button works

    f.idle = 59000; screen_saver().poll();
    CHECK_FALSE(screen_saver().dark());
    f.idle = 60000; screen_saver().poll();
    CHECK(screen_saver().dark());
    CHECK(f.tag("sys.screen.off") == 1);

    // the touch that wakes the screen is not a click on the button under it
    f.idle = 0;
    finger.tap(f.button, f.rt);
    CHECK_FALSE(screen_saver().dark());
    CHECK(f.count->get_number() == 1);
    CHECK(f.tag("sys.screen.off") == 0);
    // the next touch is an ordinary one again
    finger.tap(f.button, f.rt);
    CHECK(f.count->get_number() == 2);
}

TEST_CASE("screen saver: a screen that changes by itself while it is dark does not wake it")
{
    Fixture f;
    json other = json::parse(R"~({ "name": "other", "children": [ { "type": "label", "text": "changed" } ] })~");
    REQUIRE(ui().build_screen(other, ""));
    f.idle = 60000;
    screen_saver().poll();
    REQUIRE(screen_saver().dark());
    // a script, a schedule or an action changes the screen - nobody touched anything
    REQUIRE(ui().run_actions(json::parse(R"~({ "action": "goto", "screen": "other" })~")) >= 0);
    f.rt.advance(400);
    CHECK(ui().current_screen().value_or("") == "other");
    screen_saver().poll();
    CHECK(screen_saver().dark());                               // still dark
    CHECK(f.tag("sys.screen.off") == 1);
    ui().show_screen("main", "fade");                           // (also with an animation)
    f.rt.advance(400);
    screen_saver().poll();
    CHECK(screen_saver().dark());
}

TEST_CASE("screen saver: nothing is drawn while it is dark; waking draws the screen as it is now")
{
    Fixture f;
    auto& lv = hmltest::Lvgl::get();
    f.idle = 60000;
    screen_saver().poll();
    REQUIRE(screen_saver().dark());
    f.rt.advance(50);                                           // the frame with the black layer
    CHECK(screen_saver().frozen());
    const int before = lv.flushes;
    lv_label_set_text(lv_obj_get_child(f.button, 0), "changed while dark");
    lv_obj_invalidate(f.button);
    f.rt.advance(200);
    lv.render();
    CHECK(lv.flushes == before);                                // nothing drawn
    screen_saver().wake();
    CHECK_FALSE(screen_saver().frozen());
    f.rt.advance(50);
    CHECK(lv.flushes > before);                                 // the whole screen again
    screen_saver().blank();                                     // dark again, and a reload wakes and unfreezes it
    f.rt.advance(50);
    CHECK(screen_saver().frozen());
    screen_saver().clear();
    CHECK_FALSE(screen_saver().frozen());
    CHECK(lv_display_is_invalidation_enabled(lv.disp));
}

TEST_CASE("screen saver: the tag switches it; after_s 0 never; logout when it goes dark")
{
    Fixture f(R"~({ "after_s": 0, "logout": true })~");
    f.idle = 10u * 3600 * 1000; screen_saver().poll();
    CHECK_FALSE(screen_saver().dark());                         // 0 = never
    tags().find("sys.screen.off")->set_number(1, nullptr); f.rt.pump();
    CHECK(screen_saver().dark());                               // a "screen off" button
    tags().find("sys.screen.off")->set_number(0, nullptr); f.rt.pump();
    CHECK_FALSE(screen_saver().dark());

    json u = json::parse(R"~({ "list": [ { "name": "op", "level": 1, "pin": "1111" } ] })~");
    users().load(&u, nullptr, "");
    REQUIRE(users().login("op", "1111") == Users::LoginResult::Ok);
    screen_saver().blank();
    CHECK(users().level() == 0);                                // logged out with the screen
    screen_saver().wake();
}

// ================================================================ safety

TEST_CASE("screen saver: an alarm wakes the screen")
{
    Fixture f;
    Tag* hot = f.rt.tag("hot", TagType::Bool, 0);
    json a = json::parse(R"~({ "items": [ { "name": "h", "tag": "hot" } ] })~");
    REQUIRE(alarms().load(&a, f.dir.generic_string()) == 1);
    f.idle = 60000; screen_saver().poll();
    REQUIRE(screen_saver().dark());
    screen_saver().poll();
    CHECK(screen_saver().dark());                                // nothing new: stays dark
    hot->set_number(1, nullptr); f.rt.pump();
    f.idle = 0;
    screen_saver().poll();
    CHECK_FALSE(screen_saver().dark());

    // wake_on_alarm false: it stays dark
    json c = json::parse(R"~({ "after_s": 60, "wake_on_alarm": false })~");
    screen_saver().configure(&c, nullptr, "");
    screen_saver().blank();
    hot->set_number(0, nullptr); f.rt.pump();
    hot->set_number(1, nullptr); f.rt.pump();
    screen_saver().poll();
    CHECK(screen_saver().dark());
}

TEST_CASE("screen saver: it covers popups and dialogs too")
{
    Fixture f;
    screen_saver().blank();
    lv_obj_t* sys_layer = lv_layer_sys();
    REQUIRE(lv_obj_get_child_count(sys_layer) >= 1);
    lv_obj_t* black = lv_obj_get_child(sys_layer, -1);
    lv_obj_update_layout(black);
    CHECK(lv_obj_get_width(black) == lv_display_get_horizontal_resolution(lv_display_get_default()));
    CHECK(lv_obj_is_clickable(black));
    CHECK(lv_obj_get_style_bg_opa(black, LV_PART_MAIN) == LV_OPA_COVER);
    screen_saver().wake();
    CHECK(lv_obj_is_hidden(black));
}

// ================================================================ the device setting

TEST_CASE("screen saver: the time set on the device is kept in project.local.json, only if it differs")
{
    Fixture f;
    const fs::path local = f.dir / "project.local.json";
    auto page = make_display_page();
    auto fields = page->fields();
    REQUIRE(fields.size() == 2);
    CHECK(fields[0].value == "60");
    CHECK(page->apply({ { "after_s", "120" } }) == "");
    CHECK(screen_saver().after_s() == 120);
    REQUIRE(fs::exists(local));
    json saved = json::parse(*read_file(local.generic_string(), 1 << 16));
    CHECK(saved["screen_saver"]["after_s"] == 120);
    CHECK(page->apply({ { "after_s", "-5" } }) != "");          // refused
    CHECK(page->apply({ { "after_s", "999999" } }) != "");
    // back to the project's value: nothing is kept
    CHECK(page->apply({ { "after_s", "60" } }) == "");
    CHECK_FALSE(fs::exists(local));
    // the device's value comes back after a restart
    page->apply({ { "after_s", "30" } });
    json c = json::parse(R"~({ "after_s": 60 })~");
    json l = json::parse(*read_file(local.generic_string(), 1 << 16))["screen_saver"];
    screen_saver().configure(&c, &l, local.generic_string());
    CHECK(screen_saver().after_s() == 30);
    CHECK(screen_saver().project_after_s() == 60);
}

TEST_CASE("window: System > Display offers full screen on a PC; kept for the project on this machine; the command line wins")
{
    Fixture f;
    const fs::path local = f.dir / "project.local.json";
    // a display that cannot (the console backends, no window): nothing offered
    window_mode_bind({});
    CHECK_FALSE(window_mode_available());
    for(const SettingField& x : make_display_page()->fields()) CHECK(x.key != "window");

    bool full = false;
    std::vector<bool> calls;
    window_mode_bind({ [] { return true; }, [&] { return full; }, [&](bool on) { calls.push_back(on); full = on; return true; } });
    window_mode_start(nullptr, local.generic_string(), -1);
    CHECK(calls.empty());                                        // nothing kept, nothing said: a window
    auto page = make_display_page();
    const SettingField* w = nullptr;
    auto fields = page->fields();
    for(const SettingField& x : fields) if(x.key == "window") w = &x;
    REQUIRE(w);
    CHECK(w->value == "Window");
    CHECK(w->options == std::vector<std::string>{ "Window", "Full screen" });

    // chosen on the page: switched and kept, next to what else the device keeps
    CHECK(page->apply({ { "after_s", "120" }, { "window", "Full screen" } }) == "");
    CHECK(full);
    json saved = json::parse(*read_file(local.generic_string(), 1 << 16));
    CHECK(saved["window"]["fullscreen"] == true);
    CHECK(saved["screen_saver"]["after_s"] == 120);
    // after a restart: full screen again
    full = false; calls.clear();
    window_mode_start(&saved["window"], local.generic_string(), -1);
    CHECK(calls == std::vector<bool>{ true });
    // the command line wins over what is kept
    full = false; calls.clear();
    window_mode_start(&saved["window"], local.generic_string(), 0);
    CHECK(calls.empty());
    calls.clear();
    window_mode_start(nullptr, local.generic_string(), 1);
    CHECK(calls == std::vector<bool>{ true });
    // back to a window: the setting goes, the other one stays
    CHECK(page->apply({ { "after_s", "120" }, { "window", "Window" } }) == "");
    CHECK_FALSE(full);
    saved = json::parse(*read_file(local.generic_string(), 1 << 16));
    CHECK_FALSE(saved.contains("window"));
    CHECK(saved["screen_saver"]["after_s"] == 120);
    // F11: what it switched to is kept
    window_mode_switched(true);
    CHECK(json::parse(*read_file(local.generic_string(), 1 << 16))["window"]["fullscreen"] == true);
    // a display that refuses: said, nothing kept
    window_mode_switched(false);
    window_mode_bind({ [] { return true; }, [] { return false; }, [](bool) { return false; } });
    CHECK(page->apply({ { "after_s", "120" }, { "window", "Full screen" } }) != "");
    CHECK_FALSE(json::parse(*read_file(local.generic_string(), 1 << 16)).contains("window"));
    window_mode_bind({});
}

TEST_CASE("window: a window larger than the screen fits it, title bar and all; a place off every display comes back" * doctest::test_suite("portability"))
{
    // (review 3 PCP3: a 1920x1080 project on a 1366x768 laptop opened with its title bar above the screen)
    const std::vector<WindowRect> one{ { 0, 0, 1366, 728 } };                      // (usable: without the task bar)
    const WindowBorders b{ 31, 8, 8, 8 };
    WindowRect r = window_fit({ 26, 26, 1920, 1080 }, one, b);
    CHECK(r.w <= 1366 - 16);
    CHECK(r.h <= 728 - 39);
    CHECK(std::abs(static_cast<double>(r.w) / r.h - 1920.0 / 1080) < 0.01);        // proportions kept
    CHECK(r.y - b.top >= 0);                                                         // the title bar on the screen
    CHECK(r.x - b.left >= 0);
    CHECK(r.x + r.w + b.right <= 1366);
    // a window that fits stays as it is, where it is
    r = window_fit({ 100, 80, 800, 480 }, one, b);
    CHECK((r.x == 100 && r.y == 80 && r.w == 800 && r.h == 480));
    // half off the right edge: moved in, not made smaller
    r = window_fit({ 1000, 80, 800, 480 }, one, b);
    CHECK((r.x == 1366 - 8 - 800 && r.w == 800));
    // a second display on the left; a place kept for a display that is gone: in the middle of the first one
    const std::vector<WindowRect> two{ { 0, 0, 1920, 1040 }, { -1280, 0, 1280, 984 } };
    r = window_fit({ -1000, 100, 800, 480 }, two, b);
    CHECK((r.x == -1000 && r.y == 100));                                             // on the second display: stays
    r = window_fit({ 5000, 3000, 800, 480 }, two, b);
    CHECK((r.x == 8 + (1920 - 16 - 800) / 2 && r.y == 31 + (1040 - 39 - 480) / 2));
    CHECK(window_fit({ 1, 2, 3, 4 }, {}, b).w == 3);                                // no display known: as it was
}

TEST_CASE("window: where it was moved to is kept, and it opens there again; not moved, nothing is written" * doctest::test_suite("portability"))
{
    // (review 3 PCP5: the window did not remember where it was, so full screen could not go to another monitor)
    Fixture f;
    const fs::path local = f.dir / "project.local.json";
    int x = 100, y = 50;
    std::vector<std::pair<int, int>> moves;
    window_mode_bind({ [] { return true; }, [] { return false; }, [](bool) { return true; },
                       [&](int& ox, int& oy) { ox = x; oy = y; return true; }, [&](int nx, int ny) { moves.emplace_back(nx, ny); x = nx; y = ny; } });
    window_mode_start(nullptr, local.generic_string(), -1);
    window_mode_stop();
    CHECK_FALSE(fs::exists(local));                                                  // not moved: no file
    x = -1500; y = 200;                                                              // dragged to the monitor on the left
    window_mode_stop();
    json saved = json::parse(*read_file(local.generic_string(), 1 << 16));
    CHECK(saved["window"]["x"] == -1500);
    CHECK(saved["window"]["y"] == 200);
    window_mode_start(&saved["window"], local.generic_string(), -1);                 // the next start: there again
    CHECK(moves == std::vector<std::pair<int, int>>{ { -1500, 200 } });
    window_mode_switched(false);                                                     // (a window again: the place stays)
    CHECK(json::parse(*read_file(local.generic_string(), 1 << 16))["window"]["x"] == -1500);
    window_mode_bind({});
}
