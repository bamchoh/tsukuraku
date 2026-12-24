// The runtime's sign in the corner (badge.hpp): it can be put away, never switched off; it has a place of its own on the
// runtime's screens; it does not say what an alarm banner says already.
#include <doctest.h>
#include <filesystem>
#include <chrono>
#include <fstream>
#include <functional>
#include <thread>
#include "alarm.hpp"
#include "badge.hpp"
#include "check.hpp"
#include "comm_watch.hpp"
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "screenshot.hpp"
#include "system_i18n.hpp"
#include "system_settings.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "util.hpp"
#include "write_watch.hpp"
#include "temp_dir.hpp"

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {
class LinkDriver final : public Driver {
public:
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    void link(bool on) { link_set(on); }
};
LinkDriver* add_driver(const std::string& name, bool up = false)
{
    auto d = std::make_unique<LinkDriver>();
    d->set_name(name);
    LinkDriver* raw = d.get();
    raw->link(up);
    drivers().add(std::move(d));
    return raw;
}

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
    void tap(Runtime& rt, int32_t x, int32_t y)
    {
        point = { x, y };
        pressed = true;
        rt.advance(60);
        pressed = false;
        rt.advance(60);
    }
    void tap(Runtime& rt, lv_obj_t* obj)
    {
        lv_area_t a;
        lv_obj_get_coords(obj, &a);
        tap(rt, (a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2);
    }
};

// The display of the tests in another size, for as long as this lives.
struct Display {
    Display(int32_t w, int32_t h) { lv_display_set_resolution(hmltest::Lvgl::get().disp, w, h); }
    ~Display() { lv_display_set_resolution(hmltest::Lvgl::get().disp, 320, 240); }
};

struct TempProject {
    hmltest::TempDir tmp{ "hml_badge_test" };
    fs::path dir = tmp.path();
    std::string write(const std::string& rel, const std::string& text)
    {
        fs::path p = dir / rel;
        std::ofstream f(p, std::ios::binary);
        f << text;
        return p.generic_string();
    }
};

lv_area_t area(lv_obj_t* o)
{
    lv_obj_update_layout(o);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    return a;
}
// what the lines take around them for a finger (40 px in all: badge.cpp)
int32_t touch_margin(lv_obj_t* lines) { const int32_t h = lv_obj_get_height(lines); return h < 40 ? (40 - h + 1) / 2 : 0; }
bool overlap(const lv_area_t& a, const lv_area_t& b) { return a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2; }
std::string where(const lv_area_t& a) { return vformat("(%d,%d)-(%d,%d)", static_cast<int>(a.x1), static_cast<int>(a.y1), static_cast<int>(a.x2), static_cast<int>(a.y2)); }

// what the open sign says, line by line
std::string lines_text()
{
    std::string out;
    if(lv_obj_t* l = badge_lines())
        for(uint32_t i = 0; i < lv_obj_get_child_count(l); i++) out += std::string(i ? "\n" : "") + lv_label_get_text(lv_obj_get_child(l, static_cast<int32_t>(i)));
    return out;
}
std::string symbol_text() { return badge_symbol() ? lv_label_get_text(lv_obj_get_child(badge_symbol(), 0)) : "(none)"; }
bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

// down for longer than the grace time
void settle(uint32_t& now)
{
    comm_watch_poll(now);
    now += kCommGraceMs;
    comm_watch_poll(now);
}

struct Clean {                                  // (what a test leaves: no driver, no sign, English)
    ~Clean()
    {
        ui().unload_all();
        drivers().stop_all();
        alarms().clear();
        comm_watch_configure(nullptr);
        write_watch_reset();
        users().clear();
        set_system_language("en");
    }
};
} // namespace

TEST_SUITE("usability") {

TEST_CASE("badge: a tap folds it to a small symbol, a tap on the symbol opens it - the button under it gets neither tap")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    Tag* n = rt.tag("n", TagType::Int, 0);
    add_driver("plc1");
    comm_watch_configure(nullptr);
    // a button of the project in the corner, under the sign
    json scr = { { "name", "c" }, { "children", json::parse(R"json([
        { "type": "button", "align": "top_right", "w": 300, "h": 100, "text": "Start", "on_click": { "action": "inc", "tag": "n" } } ])json") } };
    REQUIRE(ui().build_screen(scr, ""));
    REQUIRE(ui().show_screen("c", "none"));
    uint32_t now = 1000;
    settle(now);
    rt.advance(50);

    // open: the sign and the words (colour is not the only signal)
    REQUIRE(badge_lines() != nullptr);
    CHECK(badge_symbol() == nullptr);
    CHECK(lines_text() == LV_SYMBOL_WARNING " No connection: plc1");
    Finger f;
    f.tap(rt, badge_lines());
    CHECK(n->get_number() == 0);
    CHECK(badge_lines() == nullptr);

    // folded: the symbol in the same corner, a finger wide, the sign in it small
    REQUIRE(badge_symbol() != nullptr);
    const lv_area_t s = area(badge_symbol());
    CHECK(s.x2 == 479);
    CHECK(s.y1 == 0);
    CHECK(lv_area_get_width(&s) >= 40);
    CHECK(lv_area_get_height(&s) >= 40);
    CHECK(symbol_text() == LV_SYMBOL_WARNING);
    const lv_area_t drawn = area(lv_obj_get_child(badge_symbol(), 0));
    CHECK(lv_area_get_width(&drawn) <= 32);
    CHECK(lv_area_get_height(&drawn) <= 32);
    CHECK(lv_obj_get_style_bg_opa(lv_obj_get_child(badge_symbol(), 0), LV_PART_MAIN) == LV_OPA_COVER);
    // it does not go away while the problem lasts
    comm_watch_poll(now += 60000);
    badge_poll(now);
    CHECK(badge_symbol() != nullptr);

    // beside the symbol the button is the button's
    f.tap(rt, s.x1 - 6, 20);
    CHECK(n->get_number() == 1);
    f.tap(rt, 470, s.y2 + 6);
    CHECK(n->get_number() == 2);
    CHECK(badge_lines() == nullptr);
    // on it: open again, and the button is not pressed
    f.tap(rt, badge_symbol());
    CHECK(n->get_number() == 2);
    CHECK(badge_lines() != nullptr);
    CHECK(badge_symbol() == nullptr);
    // what is 40 px high for the finger: a tap just under the line still folds it, not the button
    const lv_area_t l = area(badge_lines());
    CHECK(lv_area_get_height(&l) + 2 * touch_margin(badge_lines()) >= 40);
    f.tap(rt, (l.x1 + l.x2) / 2, l.y2 + 3);
    CHECK(n->get_number() == 2);
    CHECK(badge_lines() == nullptr);
}

TEST_CASE("badge: what is folded or open is kept when the screen changes")
{
    Runtime rt;
    Clean clean;
    drivers().stop_all();
    add_driver("plc1");
    comm_watch_configure(nullptr);
    for(const char* name : { "a", "b" }) REQUIRE(ui().build_screen(json{ { "name", name }, { "children", json::array() } }, ""));
    REQUIRE(ui().show_screen("a", "none"));
    uint32_t now = 1000;
    settle(now);
    REQUIRE(badge_lines() != nullptr);
    lv_obj_send_event(badge_lines(), LV_EVENT_CLICKED, nullptr);
    CHECK(badge_lines() == nullptr);
    REQUIRE(ui().show_screen("b", "none"));
    rt.advance(50);
    comm_watch_poll(now += 500);
    badge_poll(now);
    CHECK(badge_lines() == nullptr);
    REQUIRE(badge_symbol() != nullptr);
    lv_obj_send_event(badge_symbol(), LV_EVENT_CLICKED, nullptr);
    CHECK(badge_lines() != nullptr);
    REQUIRE(ui().show_screen("a", "none"));
    rt.advance(50);
    comm_watch_poll(now += 500);
    badge_poll(now);
    CHECK(badge_lines() != nullptr);
    CHECK(badge_symbol() == nullptr);
}

TEST_CASE("badge: a line for each kind, as wide as its text - 60 % of the display and two lines at most, then cut with dots; several drivers are \"a, b (+2)\"")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    const std::string longname = "a_driver_with_a_name_that_is_much_longer_than_the_corner_of_a_small_display";
    add_driver(longname);
    comm_watch_configure(nullptr);
    REQUIRE(ui().build_screen(json{ { "name", "a" }, { "children", json::array() } }, ""));
    REQUIRE(ui().show_screen("a", "none"));
    uint32_t now = 1000;
    settle(now);
    REQUIRE(badge_lines() != nullptr);
    lv_obj_update_layout(badge_lines());
    lv_obj_t* line = lv_obj_get_child(badge_lines(), 0);
    const lv_font_t* font = lv_obj_get_style_text_font(line, LV_PART_MAIN);
    CHECK(lv_font_get_line_height(font) >= 14);
    CHECK(lv_obj_get_width(line) == 480 * 60 / 100);
    CHECK(lv_obj_get_height(line) <= 2 * lv_font_get_line_height(font) + 8 + lv_obj_get_style_text_line_space(line, LV_PART_MAIN));   // two lines, no more
    CHECK(lv_label_get_long_mode(line) == LV_LABEL_LONG_MODE_DOTS);
    CHECK(has(lines_text(), "..."));
    CHECK_FALSE(has(lines_text(), "small_display"));
    CHECK(has(comm_watch_text(), longname.c_str()));                             // (the log, the tags: all of it)
    CHECK(tags().find("sys.comm.drivers")->get().format() == longname);
    // on the display, right at its edge
    const lv_area_t a = area(badge_lines());
    CHECK(a.x2 == 479 - 4);
    CHECK(a.y1 == 4);

    // a short text: as wide as it needs
    drivers().stop_all();
    comm_watch_configure(nullptr);
    add_driver("p1");
    settle(now += 1000);
    lv_obj_update_layout(badge_lines());
    CHECK(lines_text() == LV_SYMBOL_WARNING " No connection: p1");
    CHECK(lv_obj_get_width(lv_obj_get_child(badge_lines(), 0)) < 200);
    CHECK(lv_label_get_long_mode(lv_obj_get_child(badge_lines(), 0)) != LV_LABEL_LONG_MODE_DOTS);
    // four drivers
    for(const char* n : { "p2", "p3", "p4" }) add_driver(n);
    settle(now += 1000);
    CHECK(lines_text() == LV_SYMBOL_WARNING " No connection: p1, p2 (+2)");
    CHECK(tags().find("sys.comm.drivers")->get().format() == "p1, p2, p3, p4");
    // a write that was not sent: a line of its own under it, in its own colour
    write_notice_post("p1", "sp", WriteProblem::NotConnected);
    write_watch_poll(millis());
    REQUIRE(lv_obj_get_child_count(badge_lines()) == 2);
    CHECK(has(lines_text(), "\n" LV_SYMBOL_WARNING " Not sent: sp (no connection)"));
    lv_obj_update_layout(badge_lines());
    lv_obj_t* red = lv_obj_get_child(badge_lines(), 0);
    lv_obj_t* orange = lv_obj_get_child(badge_lines(), 1);
    CHECK(area(orange).y1 > area(red).y2);
    CHECK(area(orange).x2 == area(red).x2);
    CHECK_FALSE(lv_color_eq(lv_obj_get_style_bg_color(red, LV_PART_MAIN), lv_obj_get_style_bg_color(orange, LV_PART_MAIN)));
    lv_obj_send_event(badge_lines(), LV_EVENT_CLICKED, nullptr);
    CHECK(symbol_text() == LV_SYMBOL_WARNING " 5");                              // four drivers and a write
}

TEST_CASE("badge: no double message - a driver whose \"No connection\" alarm the banner on the screen shows is not said again beside it")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    rt.tag("hot", TagType::Bool, 0);
    const json drv = json::parse(R"([ { "type": "modbus_tcp", "name": "plc", "host": "192.0.2.1" }, { "type": "modbus_tcp", "name": "plc2", "host": "192.0.2.2" } ])");
    const json section = json::parse(R"({ "enabled": false, "items": [ { "name": "hot", "tag": "hot", "severity": "critical" } ] })");
    REQUIRE(alarms().load(&section, "", false, &drv) == 3);
    add_driver("plc");
    LinkDriver* plc2 = add_driver("plc2", true);
    comm_watch_configure(nullptr);
    REQUIRE(ui().build_screen(json{ { "name", "with" }, { "children", json::parse(R"json([ { "type": "alarm_banner", "w": "100%", "h": 36 } ])json") } }, ""));
    REQUIRE(ui().build_screen(json{ { "name", "without" }, { "children", json::array() } }, ""));
    REQUIRE(ui().show_screen("with", "none"));
    uint32_t now = 1000;
    auto run = [&](uint32_t ms) { for(uint32_t t = 0; t < ms; t += 250) { now += 250; comm_watch_poll(now); rt.advance(250); } };

    // before the alarm is raised (5 s) the sign is the only one that says it
    run(4000);
    REQUIRE_FALSE(alarms().active("comm.plc"));
    CHECK(lines_text() == LV_SYMBOL_WARNING " No connection: plc");
    // the banner says it now: the symbol stays as the runtime's own sign
    run(2500);
    REQUIRE(alarms().active("comm.plc"));
    CHECK(badge_lines() == nullptr);
    REQUIRE(badge_symbol() != nullptr);
    CHECK(symbol_text() == LV_SYMBOL_WARNING);
    // a screen without a banner: said there
    REQUIRE(ui().show_screen("without", "none"));
    run(500);
    CHECK(lines_text() == LV_SYMBOL_WARNING " No connection: plc");
    REQUIRE(ui().show_screen("with", "none"));
    run(500);
    CHECK(badge_lines() == nullptr);
    // a tap on the symbol: all of it, whatever the banner says
    lv_obj_send_event(badge_symbol(), LV_EVENT_CLICKED, nullptr);
    CHECK(lines_text() == LV_SYMBOL_WARNING " No connection: plc");
    lv_obj_send_event(badge_lines(), LV_EVENT_CLICKED, nullptr);
    CHECK(badge_lines() == nullptr);

    // another driver goes: the banner still shows the first one (the one alarm it has room for is not this one)
    plc2->link(false);
    run(4000);
    REQUIRE_FALSE(alarms().active("comm.plc2"));
    CHECK(lines_text() == LV_SYMBOL_WARNING " No connection: plc2");
    CHECK(has(comm_watch_text(), "No connection: plc, plc2"));
    plc2->link(true);
    run(1000);
    CHECK(badge_lines() == nullptr);
    // the banner shows another alarm (the newest of the most severe): the sign says the connection again
    tags().find("hot")->set_number(1, nullptr);
    run(1000);
    REQUIRE(alarms().active("hot"));
    CHECK(lines_text() == LV_SYMBOL_WARNING " No connection: plc");
}

TEST_CASE("badge: on the system pages and the login screen it has a place in the header - it covers no button, no clock, no title (480x320, 800x480, 1920x1080; en, ja)")
{
    // (the font of the demo: Japanese needs one, and the widths are those of its letters. One folder for all the rounds:
    // the runtime keeps a font file it has read open until it ends - ui_style.cpp - so on Windows its folder cannot be
    // removed before; one per round left six folders in %TEMP% at every run.)
    static TempProject tp;
    if(!fs::exists(tp.dir / "font.otf"))
        fs::copy_file(hmltest::source_dir() / "projects" / "demo" / "assets" / "fonts" / "NotoSansJP-subset.otf", tp.dir / "font.otf");
    struct Size { int w, h; };
    for(const Size size : { Size{ 480, 320 }, Size{ 800, 480 }, Size{ 1920, 1080 } })
        for(const char* lang : { "en", "ja" }) {
            CAPTURE(size.w);
            CAPTURE(lang);
            Runtime rt;
            Clean clean;
            Display display(size.w, size.h);
            drivers().stop_all();
            Project p;
            REQUIRE(p.load(tp.write("project.json", std::string(R"json({ "tags": [ { "name": "x" } ], "key_management": { "enabled": false },
                "font": { "file": "font.otf" }, "system_language": ")json") + lang + R"json(" })json")));
            REQUIRE(system_language() == lang);
            std::vector<std::string> names;
            for(const json& scr : system_settings().screens(size.w, size.h)) {
                REQUIRE(ui().build_screen(scr, ""));
                names.push_back(jstr(scr, "name", ""));
            }
            const json cfg = json::parse(R"json({ "levels": ["Operator", "Admin"], "list": [ { "name": "admin", "level": 2, "pin": "0000" } ] })json");
            users().load(&cfg, nullptr, "");
            for(const json& scr : login_screens(size.w, size.h)) {
                REQUIRE(ui().build_screen(scr, ""));
                names.push_back(jstr(scr, "name", ""));
            }
            REQUIRE(names.size() >= 8);
            REQUIRE(names.back() == "__login");
            add_driver("modbus_tcp");
            comm_watch_configure(nullptr);
            uint32_t now = 1000;
            settle(now);                                                 // (it is known before a system page is opened)
            for(const std::string& name : names) {
                CAPTURE(name);
                REQUIRE(ui().show_screen(name, "none"));
                REQUIRE(ui().current_screen().value_or("") == name);
                comm_watch_poll(now += 500);
                badge_poll(now);
                lv_obj_update_layout(lv_screen_active());
                // the symbol, in the header of the screen: a finger wide, beside everything else that is there
                CHECK(badge_lines() == nullptr);
                lv_obj_t* symbol = badge_symbol();
                REQUIRE(symbol != nullptr);
                CHECK(lv_obj_get_screen(symbol) == lv_screen_active());
                lv_obj_t* slot = lv_obj_get_parent(symbol);
                lv_obj_t* header = lv_obj_get_parent(slot);
                CHECK(lv_obj_get_parent(header) == lv_screen_active());
                const lv_area_t s = area(symbol), h = area(header);
                CHECK(lv_area_get_width(&s) >= (size.w < 600 ? 44 : 48));
                CHECK(lv_area_get_height(&s) >= (size.w < 600 ? 44 : 48));
                CHECK(s.x1 >= h.x1);
                CHECK(s.x2 <= h.x2);
                CHECK(s.y1 >= h.y1);
                CHECK(s.y2 <= h.y2);
                int others = 0;
                for(uint32_t i = 0; i < lv_obj_get_child_count(header); i++) {
                    lv_obj_t* o = lv_obj_get_child(header, static_cast<int32_t>(i));
                    if(o == slot) continue;
                    others++;
                    CHECK_MESSAGE(!overlap(s, area(o)), "the symbol " << where(s) << " lies over child " << i << " of the header " << where(area(o)));
                }
                CHECK(others >= 3);           // back, the title, the clock or Logout (and Apply)
                // nothing of the sign is on the top layer, over the corner of the screen
                for(uint32_t i = 0; i < lv_obj_get_child_count(lv_layer_top()); i++)
                    CHECK(lv_obj_is_hidden(lv_obj_get_child(lv_layer_top(), static_cast<int32_t>(i))));

                // a tap on it: the lines, under the header - still over nothing of it
                lv_obj_send_event(symbol, LV_EVENT_CLICKED, nullptr);
                REQUIRE(badge_lines() != nullptr);
                lv_obj_update_layout(badge_lines());
                const lv_area_t l = area(badge_lines());
                CHECK(l.y1 - touch_margin(badge_lines()) > h.y2 - 8);       // (what takes the tap may reach the edge of the bar, not a button)
                CHECK(l.y1 > h.y2);
                CHECK(l.x2 < size.w);
                CHECK(l.x1 >= 0);
                for(uint32_t i = 0; i < lv_obj_get_child_count(header); i++) {
                    lv_area_t o = area(lv_obj_get_child(header, static_cast<int32_t>(i)));
                    lv_area_t touch = l;
                    lv_area_increase(&touch, touch_margin(badge_lines()), touch_margin(badge_lines()));
                    CHECK_MESSAGE(!overlap(touch, o), "the lines " << where(touch) << " lie over child " << i << " of the header " << where(o));
                }
                CHECK(has(lines_text(), "modbus_tcp"));
                // (to look at them: HML_BADGE_SHOTS=<folder> writes a picture of each screen, the lines open)
                if(const char* shots = std::getenv("HML_BADGE_SHOTS"); shots && *shots)
                    save_screenshot(hmltest::Lvgl::get().disp, vformat("%s/%d_%s_%s.png", shots, size.w, lang, name.c_str()));
                CHECK(badge_symbol() == symbol);                                 // (it stays where it is)
                // and away again, with a tap on the symbol or on the lines
                lv_obj_send_event(name == "__login" ? badge_lines() : symbol, LV_EVENT_CLICKED, nullptr);
                CHECK(badge_lines() == nullptr);
            }
            p.stop_logs();
            p.unload();
            ui().unload_all();
            set_font_file("");                                           // (read again by the next round)
        }
}

TEST_CASE("badge: \"__badge_slot\" is the runtime's - on a project's screen the sign stays in the corner; --check knows \"comm_warning_reopen_min\"")
{
    Runtime rt;
    Clean clean;
    drivers().stop_all();
    add_driver("plc1");
    comm_watch_configure(nullptr);
    REQUIRE(ui().build_screen(json{ { "name", "a" }, { "children", json::parse(R"json([ { "type": "panel", "__badge_slot": true, "y": 100, "w": 48, "h": 48 } ])json") } }, ""));
    REQUIRE(ui().show_screen("a", "none"));
    uint32_t now = 1000;
    settle(now);
    REQUIRE(badge_lines() != nullptr);                                   // open, not a symbol in the project's panel
    CHECK(area(badge_lines()).y1 == 4);
    CHECK(lv_obj_get_child_count(lv_obj_get_child(lv_screen_active(), 0)) == 0);

    TempProject tp;
    fs::create_directories(tp.dir / "screens");
    tp.write("screens/main.json", R"json({ "name": "main", "children": [] })json");
    const std::string path = tp.write("project.json", R"json({ "start_screen": "main", "screens": ["screens/main.json"], "tags": [],
        "comm_warning": true, "comm_warning_reopen_min": 30, "comm_warning_reopen": 1 })json");
    std::string said;
    for(const CheckProblem& pr : check_project(path)) said += pr.line() + "\n";
    CHECK_FALSE(has(said, "comm_warning_reopen_min"));
    CHECK(has(said, "unknown key \"comm_warning_reopen\""));
    tp.write("project.json", R"json({ "start_screen": "main", "screens": ["screens/main.json"], "tags": [], "comm_warning_reopen_min": "often" })json");
    said.clear();
    for(const CheckProblem& pr : check_project(path)) said += pr.line() + "\n";
    CHECK(has(said, "comm_warning_reopen_min: minutes, 0 or more"));
}

} // TEST_SUITE

TEST_SUITE("safety") {

TEST_CASE("badge: folded, it opens by itself when something new goes wrong - not when the list only gets shorter")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    LinkDriver* a = add_driver("a");
    LinkDriver* b = add_driver("b", true);
    comm_watch_configure(nullptr);
    REQUIRE(ui().build_screen(json{ { "name", "s" }, { "children", json::array() } }, ""));
    REQUIRE(ui().show_screen("s", "none"));
    uint32_t now = 1000;
    auto fold = [] { REQUIRE(badge_lines() != nullptr); lv_obj_send_event(badge_lines(), LV_EVENT_CLICKED, nullptr); REQUIRE(badge_lines() == nullptr); };
    settle(now);
    fold();
    // nothing new: it stays folded
    comm_watch_poll(now += 5000);
    CHECK(badge_lines() == nullptr);
    CHECK(symbol_text() == LV_SYMBOL_WARNING);

    // another driver is lost: open, with both
    b->link(false);
    settle(now += 500);
    CHECK(lines_text() == LV_SYMBOL_WARNING " No connection: a, b");
    fold();
    CHECK(symbol_text() == LV_SYMBOL_WARNING " 2");
    // one comes back: the list is shorter - still folded, the number goes
    b->link(true);
    comm_watch_poll(now += 500);
    CHECK(badge_lines() == nullptr);
    CHECK(symbol_text() == LV_SYMBOL_WARNING);
    // all are back: nothing to say, nothing to see
    a->link(true);
    comm_watch_poll(now += 500);
    CHECK(badge_lines() == nullptr);
    CHECK(badge_symbol() == nullptr);
    // lost again after it came back: open (what was folded was the problem before)
    a->link(false);
    settle(now += 500);
    CHECK(lines_text() == LV_SYMBOL_WARNING " No connection: a");
    fold();

    // a write that was not sent: open, both lines
    write_notice_post("a", "sp", WriteProblem::NotConnected);
    write_watch_poll(millis());
    CHECK(lines_text() == LV_SYMBOL_WARNING " No connection: a\n" LV_SYMBOL_WARNING " Not sent: sp (no connection)");
    fold();
    write_watch_poll(millis());                                          // (the same notice, looked at again: not new)
    CHECK(badge_lines() == nullptr);
    CHECK(symbol_text() == LV_SYMBOL_WARNING " 2");
    // the same write is lost once more: that is new
    std::this_thread::sleep_for(std::chrono::milliseconds(5));          // (a notice has the time of the runtime's clock)
    write_notice_post("a", "sp", WriteProblem::NotConnected);
    write_watch_poll(millis());
    CHECK(badge_lines() != nullptr);
    fold();
    // a tag the device gives no value for
    Tag* t = rt.tag("level", TagType::Float, 1);
    t->set_device_driver("b");
    t->set_device_refused(true);
    comm_watch_poll(now += 500);
    CHECK(has(lines_text(), LV_SYMBOL_WARNING " No value: level"));

    // "comm_warning": false takes the red lines away, never the write that was not sent (PR 415), and that can be folded too
    const json off = false;
    comm_watch_configure(&off);
    settle(now += 1000);
    write_watch_poll(millis());
    CHECK(lines_text() == LV_SYMBOL_WARNING " Not sent: sp (no connection)");
    fold();
    CHECK(symbol_text() == LV_SYMBOL_WARNING);
}

TEST_CASE("badge: folded is for a time - it opens again after \"comm_warning_reopen_min\" (10 minutes; 0: only when something is new)")
{
    Runtime rt;
    Clean clean;
    drivers().stop_all();
    add_driver("a");
    REQUIRE(ui().build_screen(json{ { "name", "s" }, { "children", json::array() } }, ""));
    REQUIRE(ui().show_screen("s", "none"));
    uint32_t now = 0xFFFFFFFFu - 200000;                                 // (the clock wraps on the way: only differences count)
    auto fold = [] { REQUIRE(badge_lines() != nullptr); lv_obj_send_event(badge_lines(), LV_EVENT_CLICKED, nullptr); REQUIRE(badge_lines() == nullptr); };
    auto later = [&](uint32_t ms) { now += ms; comm_watch_poll(now); badge_poll(now); };

    comm_watch_configure(nullptr);                                       // the default: 10 minutes
    settle(now);
    fold();
    later(10 * 60000 - 1000);
    CHECK(badge_lines() == nullptr);
    CHECK(badge_symbol() != nullptr);
    later(1000);
    CHECK(badge_lines() != nullptr);
    CHECK(badge_symbol() == nullptr);
    // folded again: the time starts again
    fold();
    later(9 * 60000);
    CHECK(badge_lines() == nullptr);
    later(60000);
    CHECK(badge_lines() != nullptr);

    const json two = 2;
    comm_watch_configure(nullptr, &two);
    settle(now += 1000);
    fold();
    later(2 * 60000 - 1000);
    CHECK(badge_lines() == nullptr);
    later(1000);
    CHECK(badge_lines() != nullptr);

    const json never = 0;
    comm_watch_configure(nullptr, &never);
    settle(now += 1000);
    fold();
    later(3 * 24 * 3600 * 1000u);
    CHECK(badge_lines() == nullptr);
    CHECK(badge_symbol() != nullptr);                                    // (the symbol: always)
}

TEST_CASE("badge: something new while a system page is shown opens the lines there, under the header; folded there it is the symbol in the header")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    TempProject tp;
    Project p;
    REQUIRE(p.load(tp.write("project.json", R"json({ "tags": [ { "name": "x" } ], "key_management": { "enabled": false } })json")));
    for(const json& scr : system_settings().screens(480, 320)) REQUIRE(ui().build_screen(scr, ""));
    REQUIRE(ui().build_screen(json{ { "name", "main" }, { "children", json::array() } }, ""));
    LinkDriver* a = add_driver("a", true);
    comm_watch_configure(nullptr);
    REQUIRE(ui().show_screen(SystemSettings::page_screen("network"), "none"));
    uint32_t now = 1000;
    comm_watch_poll(now);
    CHECK(badge_symbol() == nullptr);                                    // nothing is wrong: the place is empty
    a->link(false);
    settle(now += 500);
    REQUIRE(badge_lines() != nullptr);
    REQUIRE(badge_symbol() != nullptr);
    lv_obj_t* header = lv_obj_get_parent(lv_obj_get_parent(badge_symbol()));
    lv_obj_update_layout(badge_lines());
    CHECK(area(badge_lines()).y1 > area(header).y2);
    // a tap on the lines: the symbol in the header is what stays
    Finger f;
    f.tap(rt, badge_lines());
    CHECK(badge_lines() == nullptr);
    REQUIRE(badge_symbol() != nullptr);
    CHECK(lv_obj_get_screen(badge_symbol()) == lv_screen_active());
    // the project's screen: folded there too, in the corner
    REQUIRE(ui().show_screen("main", "none"));
    rt.advance(50);
    badge_poll(now += 100);
    REQUIRE(badge_symbol() != nullptr);
    CHECK(lv_obj_get_parent(badge_symbol()) == lv_layer_top());
    CHECK(area(badge_symbol()).x2 == 479);
    p.stop_logs();
    p.unload();
}

TEST_CASE("badge: on the runtime's own screens the open lines fold by themselves after a few seconds, and a tap beside a shorter line goes to what is under it (review 5 U6)")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    badge_reset();
    Tag* n = rt.tag("n", TagType::Int, 0);
    // one of the runtime's own screens: a header with the place of the sign, and under it what a person works on
    const json own = json::parse(R"json({ "name": "__own", "scrollable": false, "style": { "pad": 0 }, "children": [
        { "type": "panel", "x": 0, "y": 0, "w": "100%", "h": 48, "scrollable": false, "style": { "pad": 0 }, "children": [
            { "type": "panel", "__badge_slot": true, "align": "right_mid", "w": 44, "h": 42 } ] },
        { "type": "button", "x": 0, "y": 48, "w": 480, "h": 272, "text": "Write", "on_click": { "action": "inc", "tag": "n" } } ] })json");
    REQUIRE(ui().build_screen(own, ""));
    REQUIRE(ui().build_screen(json{ { "name", "main" }, { "children", json::array() } }, ""));
    REQUIRE(ui().show_screen("__own", "none"));
    rt.advance(50);
    uint32_t now = 5000;
    badge_set(BadgeSource::Comm, { { "No connection: plc", "No connection: plc" } }, { "plc" }, now);
    badge_set(BadgeSource::Write, { { "Not sent: setpoint (no connection), speed (no connection)", "Not sent: setpoint (no connection), speed (no connection)" } }, { "setpoint" }, now);
    rt.advance(50);
    REQUIRE(badge_lines() != nullptr);
    REQUIRE(lv_obj_get_child_count(badge_lines()) == 2);
    Finger f;

    // ---- beside the shorter line: the button under it is pressed, the lines stay
    const lv_area_t all = area(badge_lines()), line1 = area(lv_obj_get_child(badge_lines(), 0)), line2 = area(lv_obj_get_child(badge_lines(), 1));
    REQUIRE(line1.x1 - all.x1 > 60);                             // (the first line is the shorter one, at the right)
    f.tap(rt, all.x1 + 20, (line1.y1 + line1.y2) / 2);
    CHECK(n->get_number() == 1);
    CHECK(badge_lines() != nullptr);
    f.tap(rt, all.x1 - 30, (line2.y1 + line2.y2) / 2);           // beside all of it
    CHECK(n->get_number() == 2);
    // ---- on a line: it folds, and the button is not pressed
    f.tap(rt, (line1.x1 + line1.x2) / 2, (line1.y1 + line1.y2) / 2);
    CHECK(n->get_number() == 2);
    CHECK(badge_lines() == nullptr);
    REQUIRE(badge_symbol() != nullptr);

    // ---- something new opens them again - for a few seconds: then the symbol in the header is what stays
    badge_set(BadgeSource::Write, { { "Not sent: level (no connection)", "Not sent: level (no connection)" } }, { "level" }, now += 1000);
    REQUIRE(badge_lines() != nullptr);
    badge_poll(now + kBadgeOwnScreenMs - 500);
    CHECK(badge_lines() != nullptr);
    badge_poll(now + kBadgeOwnScreenMs);
    CHECK(badge_lines() == nullptr);                             // (they stayed until tapped)
    REQUIRE(badge_symbol() != nullptr);
    CHECK(lv_obj_get_screen(badge_symbol()) == lv_screen_active());
    now += kBadgeOwnScreenMs;
    // the same for lines a person opened with a tap on the symbol
    f.tap(rt, badge_symbol());
    REQUIRE(badge_lines() != nullptr);
    CHECK(n->get_number() == 2);
    badge_poll(now += 1000);
    CHECK(badge_lines() != nullptr);
    badge_poll(now += kBadgeOwnScreenMs);
    CHECK(badge_lines() == nullptr);
    badge_poll(now += 60000);
    CHECK(badge_lines() == nullptr);                             // (and they do not come back by themselves there)

    // ---- on a project's screen they fold too, a little later, to the symbol in the corner (#722: open, they took the
    // tap of a button under them); folded, they open again as after a tap - something new, or comm_warning_reopen_min
    REQUIRE(ui().show_screen("main", "none"));
    rt.advance(50);
    badge_set(BadgeSource::Write, { { "Not sent: speed (no connection)", "Not sent: speed (no connection)" } }, { "speed" }, now += 100);
    REQUIRE(badge_lines() != nullptr);
    badge_poll(now + kBadgeProjectScreenMs - 500);
    CHECK(badge_lines() != nullptr);
    badge_poll(now += kBadgeProjectScreenMs);
    CHECK(badge_lines() == nullptr);
    REQUIRE(badge_symbol() != nullptr);                          // (the corner symbol says it on)
    badge_poll(now += 60000);
    CHECK(badge_lines() == nullptr);
    badge_set(BadgeSource::Write, { { "Not sent: speed (no connection), flow (no connection)", "Not sent: speed (no connection), flow (no connection)" } }, { "speed", "flow" }, now += 100);
    CHECK(badge_lines() != nullptr);                             // (something new: open again)
    badge_poll(now += kBadgeReopenMin * 60000);
    CHECK(badge_lines() == nullptr);
    badge_poll(now += kBadgeReopenMin * 60000);                  // (after the reopen time, open again - for a while)
    CHECK(badge_lines() != nullptr);
    badge_reset();
}

// The texts of every label below an object, one a line.
static void label_texts(lv_obj_t* o, std::string& out)
{
    if(lv_obj_check_type(o, &lv_label_class)) out += std::string(lv_label_get_text(o)) + "\n";
    for(uint32_t i = 0; i < lv_obj_get_child_count(o); i++) label_texts(lv_obj_get_child(o, static_cast<int32_t>(i)), out);
}

TEST_CASE("alarm banner and list: \"No connection: <driver>\" follows the language of the system screens - it kept the language of the start (review 5, U3)")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    set_system_language("de");                                       // the runtime starts in German (the built-in font has its letters)
    const std::string german = sys_text("No connection") + ": plc";
    REQUIRE(german != "No connection: plc");
    const json drv = json::parse(R"([ { "type": "modbus_tcp", "name": "plc", "host": "192.0.2.1" } ])");
    const json section = json::parse(R"({ "enabled": false, "items": [] })");
    REQUIRE(alarms().load(&section, "", false, &drv) == 1);          // (the alarm gets its words here)
    add_driver("plc");
    comm_watch_configure(nullptr);
    const json screen{ { "name", "s" }, { "children", json::parse(R"json([ { "type": "alarm_banner", "w": "100%", "h": 36 },
        { "type": "alarm_list", "y": 40, "w": "100%", "h": 240, "columns": [ "message", "state" ] } ])json") } };
    REQUIRE(ui().build_screen(screen, ""));
    REQUIRE(ui().show_screen("s", "none"));
    uint32_t now = 1000;
    auto run = [&](uint32_t ms) { for(uint32_t t = 0; t < ms; t += 250) { now += 250; comm_watch_poll(now); rt.advance(250); } };
    auto shown = [] { std::string all; label_texts(lv_screen_active(), all); return all; };
    run(7000);
    REQUIRE(alarms().active("comm.plc"));
    CHECK_MESSAGE(has(shown(), german.c_str()), shown());

    // "English" is chosen: the screens are built again (Project::rebuild_screens), and the alarm is said in English
    set_system_language("en");
    ui().rebuild_all();
    REQUIRE(ui().show_screen("s", "none", true));
    run(500);
    CHECK_MESSAGE(has(shown(), "No connection: plc"), shown());
    CHECK_MESSAGE(!has(shown(), german.c_str()), shown());
    // ... and back
    set_system_language("de");
    ui().rebuild_all();
    REQUIRE(ui().show_screen("s", "none", true));
    run(500);
    CHECK_MESSAGE(has(shown(), german.c_str()), shown());
}

TEST_CASE("badge: hidden while a keyboard is open, back when it closes, also when a problem comes in meanwhile")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    rt.tag("a", TagType::Int, 5, 0, 10);
    rt.tag("b", TagType::Int, 6, 0, 10);
    add_driver("plc1");
    comm_watch_configure(nullptr);
    json scr = { { "name", "k" }, { "scrollable", false }, { "children", json::parse(R"json([
        { "type": "numeric_display", "bind": "a", "input": true, "x": 10, "y": 20, "w": 120, "h": 36 },
        { "type": "numeric_display", "bind": "b", "input": true, "x": 150, "y": 20, "w": 120, "h": 36 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": "45%" } ])json") } };
    REQUIRE(ui().build_screen(scr, ""));
    REQUIRE(ui().build_screen(json{ { "name", "other" }, { "children", json::array() } }, ""));
    REQUIRE(ui().show_screen("k", "none"));
    uint32_t now = 1000;
    settle(now);
    rt.advance(50);
    REQUIRE(badge_lines() != nullptr);

    lv_obj_t* s = lv_screen_active();
    std::vector<lv_obj_t*> fields;
    lv_obj_t* kb = nullptr;
    std::function<void(lv_obj_t*)> walk = [&](lv_obj_t* o) {
        if(lv_obj_check_type(o, &lv_textarea_class)) fields.push_back(o);
        if(lv_obj_check_type(o, &lv_keyboard_class)) kb = o;
        for(uint32_t i = 0; i < lv_obj_get_child_count(o); i++) walk(lv_obj_get_child(o, static_cast<int32_t>(i)));
    };
    walk(s);
    REQUIRE(fields.size() == 2);
    REQUIRE(kb != nullptr);
    lv_obj_t* a = fields[0];
    lv_obj_t* b = fields[1];
    Finger f;
    f.tap(rt, a);
    REQUIRE(!lv_obj_is_hidden(kb));
    lv_obj_t* first = lv_keyboard_get_textarea(kb);
    CHECK(badge_lines() == nullptr);
    CHECK(badge_symbol() == nullptr);

    // a refused OK (130 is out of 0..10) keeps the keyboard open, and the badge away
    auto press = [&](const std::string& text) {
        for(uint32_t i = 0; i < 64; i++) {
            const char* t = lv_buttonmatrix_get_button_text(kb, i);
            if(!t) break;
            if(text == t) { lv_buttonmatrix_set_selected_button(kb, i); lv_obj_send_event(kb, LV_EVENT_VALUE_CHANGED, nullptr); return; }
        }
        FAIL("no key " << text);
    };
    press("9"); press("9");
    press(keyboard_done_text());
    CHECK(!lv_obj_is_hidden(kb));
    CHECK(badge_lines() == nullptr);
    CHECK(badge_symbol() == nullptr);

    // a problem that comes in meanwhile does not bring the badge over the band
    add_driver("plc2");
    settle(now);
    badge_poll(now += 100);
    CHECK(badge_lines() == nullptr);
    CHECK(badge_symbol() == nullptr);

    // another field: the keyboard stays open (the band follows), the badge stays away
    f.tap(rt, b);
    REQUIRE(!lv_obj_is_hidden(kb));
    CHECK(lv_keyboard_get_textarea(kb) != first);
    badge_poll(now += 100);
    CHECK(badge_lines() == nullptr);
    CHECK(badge_symbol() == nullptr);

    // typing for longer than the lines stay open on a project's screen: the time does not run while they are held
    badge_poll(now += kBadgeProjectScreenMs + 5000);
    CHECK(badge_lines() == nullptr);

    // closed (the Close key of the keyboard): back, what it was before (lines for the new problem) - for their time
    lv_obj_send_event(kb, LV_EVENT_CANCEL, nullptr);
    lv_obj_send_event(b, LV_EVENT_CANCEL, nullptr);
    REQUIRE(lv_obj_is_hidden(kb));
    badge_poll(now += 100);
    CHECK(badge_lines() != nullptr);
    badge_poll(now += kBadgeProjectScreenMs);
    CHECK(badge_lines() == nullptr);
    CHECK(badge_symbol() != nullptr);

    // the screen changes with the keyboard open: nothing stays held
    f.tap(rt, a);
    REQUIRE(!lv_obj_is_hidden(kb));
    CHECK(badge_lines() == nullptr);
    CHECK(badge_symbol() == nullptr);
    REQUIRE(ui().show_screen("other", "none"));
    rt.advance(50);
    badge_poll(now += 100);
    CHECK((badge_lines() != nullptr || badge_symbol() != nullptr));
}

TEST_CASE("badge: a popup closed with its keyboard open gives the badge back (Close action, back)")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    rt.tag("a", TagType::Int, 5, 0, 10);
    add_driver("plc1");
    comm_watch_configure(nullptr);
    REQUIRE(ui().build_screen(json{ { "name", "main" }, { "children", json::array() } }, ""));
    REQUIRE(ui().add_screen(json::parse(R"json({ "name": "pop", "popup": true, "w": 260, "h": 200, "scrollable": false, "children": [
        { "type": "numeric_display", "bind": "a", "input": true, "x": 0, "y": 0, "w": 120, "h": 36 },
        { "type": "keyboard", "align": "bottom_mid", "w": "100%", "h": 60 } ] })json"), ""));
    REQUIRE(ui().show_screen("main", "none"));
    uint32_t now = 1000;
    settle(now);
    rt.advance(50);
    REQUIRE((badge_lines() != nullptr || badge_symbol() != nullptr));
    REQUIRE(ui().open_popup("pop"));
    rt.advance(50);
    lv_obj_t* field = nullptr;
    lv_obj_t* kb = nullptr;
    std::function<void(lv_obj_t*)> walk = [&](lv_obj_t* o) {
        if(lv_obj_check_type(o, &lv_textarea_class)) field = o;
        if(lv_obj_check_type(o, &lv_keyboard_class)) kb = o;
        for(uint32_t i = 0; i < lv_obj_get_child_count(o); i++) walk(lv_obj_get_child(o, static_cast<int32_t>(i)));
    };
    walk(lv_layer_top());
    REQUIRE(field);
    REQUIRE(kb);
    Finger f;
    f.tap(rt, field);
    REQUIRE(!lv_obj_is_hidden(kb));
    badge_poll(now += 100);
    CHECK(badge_lines() == nullptr);
    CHECK(badge_symbol() == nullptr);
    ui().close_popup("");                                       // (the keyboard is still open in the closed popup)
    badge_poll(now += 100);
    CHECK((badge_lines() != nullptr || badge_symbol() != nullptr));
    ui().open_popup("pop");                                     // (open again: its keyboard is shown again)
    badge_poll(now += 100);
    CHECK(badge_lines() == nullptr);
    CHECK(badge_symbol() == nullptr);
    ui().close_popup("");
}

} // TEST_SUITE

TEST_CASE("badge: a \"comm_badge\" too small for the symbol, or mostly outside its panel, is no place: the sign is in the corner (#969)")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    badge_reset();
    const auto in_corner = [&](const char* widgets) {
        REQUIRE(ui().build_screen(json::parse(std::string(R"json({ "name": "p", "scrollable": false, "children": [ )json") + widgets + " ] }"), ""));
        REQUIRE(ui().show_screen("p", "none"));
        rt.advance(50);
        badge_reset();
        uint32_t now = 5000;
        badge_set(BadgeSource::Comm, { { "No connection: plc", "No connection: plc" } }, { "plc" }, now);
        badge_poll(now += 100);
        badge_poll(now += kBadgeOwnScreenMs);
        if(badge_lines()) lv_obj_send_event(badge_lines(), LV_EVENT_CLICKED, nullptr);     // (the corner's stay open)
        REQUIRE(badge_symbol() != nullptr);
        const bool corner = lv_obj_get_parent(badge_symbol()) == lv_layer_top();
        ui().unload_all();
        return corner;
    };
    CHECK_FALSE(in_corner(R"json({ "type": "comm_badge", "x": 10, "y": 10, "w": 30, "h": 28 })json"));
    CHECK(in_corner(R"json({ "type": "comm_badge", "x": 10, "y": 10, "w": 56, "h": 12 })json"));
    CHECK(in_corner(R"json({ "type": "comm_badge", "x": 10, "y": 10, "w": 10, "h": 44 })json"));
    CHECK(in_corner(R"json({ "type": "comm_badge", "x": -48, "y": 10, "w": 56, "h": 44 })json"));
    CHECK(in_corner(R"json({ "type": "panel", "x": 10, "y": 10, "w": 100, "h": 40, "style": { "pad": 0, "border_width": 0 },
        "children": [ { "type": "comm_badge", "x": 0, "y": 30, "w": 56, "h": 44 } ] })json"));
}

TEST_CASE("badge: the lines under a \"comm_badge\" stay on the display when there is room neither below nor above it (#969)")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    badge_reset();
    REQUIRE(ui().build_screen(json::parse(R"json({ "name": "mid", "children": [ { "type": "comm_badge", "x": 10, "y": 150, "w": 56, "h": 44 } ] })json"), ""));
    REQUIRE(ui().show_screen("mid", "none"));
    rt.advance(50);
    std::vector<BadgeLine> lines;
    for(int i = 0; i < 5; i++) lines.push_back({ "No connection: " + std::string(60, static_cast<char>('a' + i)), "No connection" });
    badge_set(BadgeSource::Comm, lines, { "plc" }, 5000);
    badge_poll(5100);
    REQUIRE(badge_lines() != nullptr);
    const lv_area_t l = area(badge_lines());
    CHECK(lv_obj_get_height(badge_lines()) > 130);                // (more than there is under or over the widget)
    CHECK(l.y1 >= 0);
    CHECK(l.y2 <= 319);
}

TEST_CASE("badge: a \"comm_badge\" widget is the place of the sign on a project's screen - the corner stays free (#722)")
{
    Runtime rt;
    Clean clean;
    Display display(480, 320);
    drivers().stop_all();
    badge_reset();
    Tag* n = rt.tag("n", TagType::Int, 0);
    REQUIRE(ui().build_screen(json::parse(R"json({ "name": "top", "children": [
        { "type": "comm_badge", "x": 10, "y": 10, "w": 56, "h": 44 },
        { "type": "button", "align": "top_right", "w": 100, "h": 60, "text": "Stop", "on_click": { "action": "inc", "tag": "n" } } ] })json"), ""));
    REQUIRE(ui().build_screen(json::parse(R"json({ "name": "low", "children": [
        { "type": "comm_badge", "align": "bottom_right", "w": 56, "h": 44 } ] })json"), ""));
    REQUIRE(ui().show_screen("top", "none"));
    rt.advance(50);
    lv_obj_t* slot = lv_obj_get_child(lv_screen_active(), 0);
    uint32_t now = 5000;
    badge_set(BadgeSource::Comm, { { "No connection: plc", "No connection: plc" } }, { "plc" }, now);
    rt.advance(50);
    badge_poll(now += 100);

    // the symbol in the widget, the lines under it - nothing in the corner
    REQUIRE(badge_symbol() != nullptr);
    CHECK(lv_obj_get_parent(badge_symbol()) == slot);
    REQUIRE(badge_lines() != nullptr);
    const lv_area_t s = area(slot), l = area(badge_lines());
    CHECK(l.y1 > s.y2);
    CHECK(l.x2 <= 479);
    Finger f;
    f.tap(rt, 470, 8);                                           // the button in the corner is the button's
    CHECK(n->get_number() == 1);
    CHECK(badge_lines() != nullptr);
    // the lines fold by themselves after a few seconds; the symbol stays in the widget
    badge_poll(now += kBadgeOwnScreenMs);
    CHECK(badge_lines() == nullptr);
    REQUIRE(badge_symbol() != nullptr);
    CHECK(lv_obj_get_parent(badge_symbol()) == slot);
    f.tap(rt, 470, 8);
    CHECK(n->get_number() == 2);
    // a tap on the symbol opens them
    f.tap(rt, badge_symbol());
    CHECK(badge_lines() != nullptr);
    CHECK(n->get_number() == 2);
    lv_obj_send_event(badge_lines(), LV_EVENT_CLICKED, nullptr);
    CHECK(badge_lines() == nullptr);

    // hidden (a "visible" bind): no place - the sign is in the corner again, it must be seen
    lv_obj_set_hidden(slot, true);
    badge_poll(now += 100);
    REQUIRE(badge_symbol() != nullptr);
    CHECK(area(badge_symbol()).x2 == 479);
    lv_obj_set_hidden(slot, false);
    badge_poll(now += 100);
    REQUIRE(badge_symbol() != nullptr);
    CHECK(lv_obj_get_parent(badge_symbol()) == slot);

    // under a popup (its backdrop on the top layer) it is no place either: the symbol is in the corner, in front
    lv_obj_t* cover = lv_obj_create(lv_layer_top());
    lv_obj_set_size(cover, lv_pct(100), lv_pct(100));
    badge_poll(now += 100);
    REQUIRE(badge_symbol() != nullptr);
    CHECK(lv_obj_get_parent(badge_symbol()) == lv_layer_top());
    CHECK(lv_obj_get_index(badge_symbol()) > lv_obj_get_index(cover));
    lv_obj_delete(cover);
    badge_poll(now += 100);
    REQUIRE(badge_symbol() != nullptr);
    CHECK(lv_obj_get_parent(badge_symbol()) == slot);

    // a short message over it (a flash band, a note: they take no tap and go by themselves) is no popup: the sign stays
    // in its place, the lines do not jump to the corner for a moment (#969)
    ui().flash(std::string(200, 'x'), 3000);
    lv_obj_update_layout(lv_layer_top());
    lv_obj_t* band = lv_obj_get_child(lv_layer_top(), -1);
    REQUIRE(band != nullptr);
    CHECK((area(band).x1 <= area(slot).x2 && area(slot).x1 <= area(band).x2));    // (it is over the slot)
    CHECK((area(band).y1 <= area(slot).y2 && area(slot).y1 <= area(band).y2));
    f.tap(rt, badge_symbol());
    REQUIRE(badge_lines() != nullptr);
    badge_poll(now += 100);
    REQUIRE(badge_symbol() != nullptr);
    CHECK(lv_obj_get_parent(badge_symbol()) == slot);
    REQUIRE(badge_lines() != nullptr);
    CHECK(area(badge_lines()).y1 > area(slot).y2);
    lv_obj_send_event(badge_lines(), LV_EVENT_CLICKED, nullptr);
    ui().flash("", 0);

    // at the bottom of the display: the lines open above it
    REQUIRE(ui().show_screen("low", "none"));
    rt.advance(50);
    lv_obj_t* low = lv_obj_get_child(lv_screen_active(), 0);
    REQUIRE(badge_symbol() != nullptr);
    CHECK(lv_obj_get_parent(badge_symbol()) == low);
    f.tap(rt, badge_symbol());
    REQUIRE(badge_lines() != nullptr);
    CHECK(area(badge_lines()).y2 < area(low).y1);
    CHECK(area(badge_lines()).x2 <= 479);
    badge_reset();
}
