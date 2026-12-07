// What the HMI shows as a value, and what it writes, is what the machine holds / what the operator chose - or it
// says that it is not (review 4, the safety findings SAF5, SAF6, SAF8, SAF9, SAF11, SAF12, SAF14, SAF15, S18).
#include <doctest.h>
#include "screenshot.hpp"
#include <cstdlib>
#include "alarm.hpp"
#include "alarm_view.hpp"
#include "comm_watch.hpp"
#include "data_transfer.hpp"
#include "driver.hpp"
#include "locale_fmt.hpp"
#include "lvgl_fixture.hpp"
#include "operation_log.hpp"
#include "project.hpp"
#include "recipe.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "util.hpp"
#include "write_watch.hpp"

#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
#include <limits>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

// a driver with a connection that the test moves: up / down, and complete rounds of reading
class LinkDriver final : public Driver {
public:
    explicit LinkDriver(const char* name, bool cyclic = true) : cyclic_(cyclic) { set_name(name); link_set(false); }
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    bool link_polls_cyclically() const override { return cyclic_; }
    // (the connection counts as the read here: these tests are about what is shown and checked once it is there; a
    // connection before its first round of reading: test_comm_watch.cpp, tests/reconnect_read_first.hpp)
    bool link_reports_reads() const override { return false; }
    void link(bool on) { link_set(on); }
    void rounds(int n) { for(int i = 0; i < n; i++) link_polled(); }
    // a PLC that takes what it is written and is read at it at once (a tag it reads shows what is read: #483)
    void holds(Tag* t)
    {
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this && accept_write(tag, v)) tag.set_from_device(v, this); }, true);
    }
    using Driver::refuse_write;
private:
    bool cyclic_;
};
LinkDriver* add_driver(const char* name, bool cyclic = true)
{
    auto d = std::make_unique<LinkDriver>(name, cyclic);
    LinkDriver* raw = d.get();
    drivers().add(std::move(d));
    return raw;
}

struct TempDir {
    fs::path dir;
    TempDir()
    {
        static std::atomic<int> n{ 0 };
        dir = fs::temp_directory_path() / ("hml_values_test_" + std::to_string(n++) + "_" + std::to_string(static_cast<long long>(reinterpret_cast<std::uintptr_t>(this) & 0xFFFF)));
        fs::remove_all(dir);
        fs::create_directories(dir);
    }
    ~TempDir() { std::error_code ec; fs::remove_all(dir, ec); }
    std::string base() const { return dir.generic_string(); }
};

std::string tagstr(const char* name) { Tag* t = tags().find(name); return t ? t->get().format() : "?"; }
double tagnum(const char* name) { Tag* t = tags().find(name); return t ? t->get_number() : -999; }
std::string top_text()            // every label on the top layer (the badge, a note)
{
    std::string all;
    for(uint32_t i = 0; i < lv_obj_get_child_count(lv_layer_top()); i++) {
        lv_obj_t* o = lv_obj_get_child(lv_layer_top(), static_cast<int32_t>(i));
        if(lv_obj_check_type(o, &lv_label_class)) all += std::string(lv_label_get_text(o)) + "\n";
        for(uint32_t k = 0; k < lv_obj_get_child_count(o); k++)                  // (the lines of the sign: badge.hpp)
            if(lv_obj_t* l = lv_obj_get_child(o, static_cast<int32_t>(k)); lv_obj_check_type(l, &lv_label_class)) all += std::string(lv_label_get_text(l)) + "\n";
    }
    return all;
}

std::mutex g_log_mutex;
std::vector<std::string> g_log;
void capture(LogLevel, const std::string& msg) { std::lock_guard<std::mutex> l(g_log_mutex); g_log.push_back(msg); }
struct LogCapture {
    LogCapture() { { std::lock_guard<std::mutex> l(g_log_mutex); g_log.clear(); } set_log_sink(capture); }
    ~LogCapture() { set_log_sink(nullptr); }
    int count(const std::string& part) const
    {
        std::lock_guard<std::mutex> l(g_log_mutex);
        int n = 0;
        for(const std::string& m : g_log) if(m.find(part) != std::string::npos) n++;
        return n;
    }
};

} // namespace

TEST_SUITE("safety") {

// ================================================================ SAF14: every kind of binding shows a stale value

TEST_CASE("stale: every kind of binding of a device tag is greyed while its driver is away - a lamp is a colour or a \"visible\" too")
{
    Runtime rt;
    Tag* run = rt.tag("run", TagType::Bool, 1);
    Tag* level = rt.tag("level", TagType::Int, 3);
    rt.tag("names", std::string("a\nb"));
    rt.tag("local", TagType::Int, 1);
    Tag* limit = rt.tag("limit", TagType::Int, 2);
    for(const char* n : { "run", "level", "names", "limit" }) tags().find(n)->set_device_driver("plc");
    LinkDriver* drv = add_driver("plc");
    drv->link(true);
    comm_watch_configure(nullptr);

    // one widget for every property "bind" knows (ui_binding.cpp parse_bindings), each on a tag of the PLC
    const std::vector<std::pair<const char*, const char*>> kinds = {
        { "text", R"({ "type": "label", "bind": { "text": "level" } })" },
        { "value", R"({ "type": "bar", "bind": { "value": "level" } })" },
        { "checked", R"({ "type": "led", "bind": { "checked": "run" } })" },
        { "on", R"({ "type": "switch", "bind": { "on": "run" } })" },
        { "visible", R"({ "type": "label", "text": "RUN", "bind": { "visible": "run" } })" },
        { "hidden", R"({ "type": "label", "text": "STOP", "bind": { "hidden": { "tag": "run", "invert": true } } })" },
        { "enabled", R"({ "type": "button", "text": "GO", "bind": { "enabled": "run" } })" },
        { "disabled", R"({ "type": "button", "text": "GO", "bind": { "disabled": { "tag": "run", "invert": true } } })" },
        { "bg_color", R"({ "type": "label", "text": "LAMP", "bind": { "bg_color": { "tag": "run", "map": { "true": "#00ff00", "false": "#555555" } } } })" },
        { "text_color", R"({ "type": "label", "text": "LAMP", "bind": { "text_color": { "tag": "level", "map": { "3": "#ff0000", "default": "#ffffff" } } } })" },
        { "border_color", R"({ "type": "panel", "bind": { "border_color": { "tag": "run", "map": { "true": "#00ff00" } } } })" },
        { "image_recolor", R"({ "type": "image", "bind": { "image_recolor": { "tag": "run", "map": { "true": "#00ff00" } } } })" },
        { "options", R"({ "type": "dropdown", "bind": { "options": "names" } })" },
        { "src", R"({ "type": "image", "bind": { "src": { "tag": "level", "map": { "default": "x.png" } } } })" },
        { "animate when", R"({ "type": "label", "text": "BLINK", "animate": { "preset": "blink", "when": "run" } })" },
        { "compared with a PLC tag", R"({ "type": "label", "text": "HIGH", "bind": { "visible": { "tag": "local", "gt": { "tag": "limit" } } } })" },
        { "bind: tag (panel = visible)", R"({ "type": "panel", "bind": "run" })" },
    };
    json children = json::array();
    for(const auto& k : kinds) children.push_back(json::parse(k.second));
    children.push_back(json::parse(R"({ "type": "label", "bind": { "bg_color": { "tag": "local", "map": { "1": "#00ff00" } } } })"));    // not the PLC's
    json scr = { { "name", "st" }, { "children", children } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("st", "none"));
    (void)run; (void)level; (void)limit;
    // (the list of a dropdown is a child of the screen too: not one of the widgets)
    std::vector<lv_obj_t*> widgets;
    for(uint32_t i = 0; i < lv_obj_get_child_count(s); i++)
        if(lv_obj_t* o = lv_obj_get_child(s, static_cast<int32_t>(i)); !lv_obj_check_type(o, &lv_dropdownlist_class)) widgets.push_back(o);
    REQUIRE(widgets.size() == kinds.size() + 1);

    auto stale = [&](size_t i) { return lv_obj_has_state(widgets[i], LV_STATE_USER_4); };
    comm_watch_poll(1000);
    for(size_t i = 0; i <= kinds.size(); i++) { CAPTURE(i); CHECK_FALSE(stale(i)); }
    drv->link(false);
    comm_watch_poll(2000);
    if(const char* shots = std::getenv("HML_STALE_SHOTS"); shots && *shots) {          // (to look at them: a picture, each in its cell)
        lv_display_set_resolution(hmltest::Lvgl::get().disp, 800, 480);
        for(uint32_t i = 0; i < lv_obj_get_child_count(s); i++) {
            lv_obj_t* o = lv_obj_get_child(s, static_cast<int32_t>(i));
            if(lv_obj_check_type(o, &lv_dropdownlist_class)) continue;
            lv_obj_set_pos(o, static_cast<int32_t>(i % 5) * 160 + 4, static_cast<int32_t>(i / 5) * 118 + 4);
            if(lv_obj_get_width(o) > 152) lv_obj_set_width(o, 152);
            if(lv_obj_get_height(o) > 110) lv_obj_set_height(o, 110);
        }
        hmltest::Lvgl::get().render();
        save_screenshot(hmltest::Lvgl::get().disp, std::string(shots) + "/bindings.png");
        lv_display_set_resolution(hmltest::Lvgl::get().disp, 320, 240);
    }
    for(size_t i = 0; i < kinds.size(); i++) {
        CAPTURE(kinds[i].first);
        CHECK(stale(i));
        // drawn greyed: veiled, or a button in the one grey of a stale button (review 5, Z3)
        CHECK((lv_obj_get_style_recolor_opa(widgets[i], LV_PART_MAIN) > LV_OPA_TRANSP || lv_color_eq(lv_obj_get_style_bg_color(widgets[i], LV_PART_MAIN), lv_color_hex(0x4d4d4d))));
    }
    CHECK_FALSE(stale(kinds.size()));                                          // (a tag no driver reads: never)
    drv->link(true);
    comm_watch_poll(3000);
    for(size_t i = 0; i < kinds.size(); i++) { CAPTURE(kinds[i].first); CHECK_FALSE(stale(i)); }

    comm_watch_configure(nullptr);
    ui().unload_all();
    drivers().stop_all();
}

// ================================================================ a stale widget hides what it covers (issue 423)

TEST_CASE("stale: a greyed lamp is as solid as before - the one it covers does not show through; a text alone is drawn faint")
{
    Runtime rt;
    rt.tag("run", TagType::Bool, 1);
    tags().find("run")->set_device_driver("plc");
    LinkDriver* drv = add_driver("plc");
    drv->link(true);
    comm_watch_configure(nullptr);
    // "HIGH" (red, shown while run) lies on "NORMAL" (green): the usual way to make a lamp of two states
    json scr = json::parse(R"({ "name": "lamp", "style": { "bg_color": "#ffffff" }, "children": [
        { "type": "label", "text": "NORMAL", "x": 10, "y": 10, "w": 100, "h": 40, "style": { "bg_color": "#00ff00", "bg_opa": 100, "radius": 0 } },
        { "type": "panel", "x": 10, "y": 10, "w": 100, "h": 40, "style": { "bg_color": "#ff0000", "bg_opa": 100, "radius": 0, "border_width": 0 },
          "bind": { "visible": "run" }, "children": [ { "type": "label", "text": "HIGH", "align": "center" } ] },
        { "type": "panel", "x": 10, "y": 60, "w": 100, "h": 40, "style": { "bg_opa": 0, "border_width": 0 },
          "bind": { "visible": "run" }, "children": [ { "type": "label", "text": "A", "style": { "bg_color": "#0000ff", "bg_opa": 100 } } ] },
        { "type": "label", "x": 10, "y": 110, "bind": { "text": "run" } }
    ] })");
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("lamp", "none"));
    lv_obj_t* high = lv_obj_get_child(s, 1);
    lv_obj_t* group = lv_obj_get_child(s, 2);
    lv_obj_t* text = lv_obj_get_child(s, 3);

    // the colour of one point of the picture (a 24 bit BMP, the last row first)
    struct Rgb { int r, g, b; };
    auto pixel = [&](int x, int y) {
        hmltest::Lvgl& lv = hmltest::Lvgl::get();
        lv.render();
        const std::filesystem::path out = std::filesystem::temp_directory_path() / "hml_stale_lamp.bmp";
        REQUIRE(save_screenshot_bmp(lv.disp, out.generic_string()));
        std::ifstream f(out, std::ios::binary);
        const std::vector<unsigned char> bmp((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        f.close();
        std::error_code ec;
        std::filesystem::remove(out, ec);
        const int w = lv_display_get_horizontal_resolution(lv.disp), h = lv_display_get_vertical_resolution(lv.disp);
        const size_t row = (static_cast<size_t>(w) * 3 + 3) & ~static_cast<size_t>(3);
        REQUIRE(bmp.size() == 54 + row * static_cast<size_t>(h));
        const unsigned char* p = &bmp[54 + row * static_cast<size_t>(h - 1 - y) + static_cast<size_t>(x) * 3];
        return Rgb{ p[2], p[1], p[0] };
    };

    comm_watch_poll(1000);
    Rgb c = pixel(14, 30);                              // (left of the text)
    CHECK(c.r == 255);
    CHECK(c.g == 0);

    drv->link(false);
    comm_watch_poll(2000);
    REQUIRE(lv_obj_has_state(high, LV_STATE_USER_4));
    CHECK(lv_obj_get_style_opa(high, LV_PART_MAIN) == LV_OPA_COVER);            // solid
    c = pixel(14, 30);
    CHECK(c.r < 230);                                   // greyed: red on its way to grey ...
    CHECK(c.r > 150);
    CHECK(c.g < 110);                                   // ... and none of the green below it (40 % of red over green: 153)
    CHECK(c.b < 110);
    // something in it fills a place: solid too
    REQUIRE(lv_obj_has_state(group, LV_STATE_USER_4));
    CHECK(lv_obj_get_style_opa(group, LV_PART_MAIN) == LV_OPA_COVER);
    // a text and nothing else: faint as well - a grey text alone would read as a value
    REQUIRE(lv_obj_has_state(text, LV_STATE_USER_4));
    CHECK(lv_obj_get_style_opa(text, LV_PART_MAIN) < LV_OPA_COVER);
    CHECK(lv_obj_get_style_recolor_opa(text, LV_PART_MAIN) > LV_OPA_TRANSP);

    drv->link(true);
    comm_watch_poll(3000);
    c = pixel(14, 30);
    CHECK(c.r == 255);
    CHECK(c.g == 0);
    for(lv_obj_t* o : { high, group, text }) {
        CHECK_FALSE(lv_obj_has_state(o, LV_STATE_USER_4));
        CHECK(lv_obj_get_style_opa(o, LV_PART_MAIN) == LV_OPA_COVER);
        CHECK(lv_obj_get_style_recolor_opa(o, LV_PART_MAIN) == LV_OPA_TRANSP);
    }

    comm_watch_configure(nullptr);
    ui().unload_all();
    drivers().stop_all();
}

// ================================================================ SAF11: a tag the device gives no value for

TEST_CASE("no value: a tag whose read the PLC refuses, or that never got a value, is greyed and counted; its alarm says it is not checked")
{
    Runtime rt;
    TempDir t;
    LogCapture log;
    Tag* estop = rt.tag("estop", TagType::Bool, 0);
    Tag* press = rt.tag("press", TagType::Int, 0);
    Tag* temp = rt.tag("temp", TagType::Float, 20);
    for(Tag* x : { estop, press, temp }) { x->set_device_driver("plc"); x->set_device_fed(true); }
    LinkDriver* drv = add_driver("plc");
    comm_watch_configure(nullptr);
    json acfg = json::parse(R"~({ "items": [ { "name": "estop", "tag": "estop", "severity": "critical", "message": "Emergency stop" },
                                             { "name": "hot", "tag": "temp", "condition": "gt", "value": 80, "message": "Too hot" } ] })~");
    REQUIRE(alarms().load(&acfg, t.base()) == 2);
    json scr = { { "name", "nv" }, { "children", json::parse(R"json([
        { "type": "led", "bind": "estop" }, { "type": "label", "bind": { "text": "press" } }, { "type": "label", "bind": { "text": "temp" } } ])json") } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("nv", "none"));
    auto stale = [&](int i) { return lv_obj_has_state(lv_obj_get_child(s, i), LV_STATE_USER_4); };

    // connected; the first rounds are not through: nothing is said yet (it may be on its way)
    drv->link(true);
    comm_watch_poll(1000);
    temp->set_number_from_device(25, drv);
    drv->rounds(1);
    comm_watch_poll(1500);
    CHECK(tagnum("sys.comm.no_value") == 0);
    CHECK_FALSE(stale(0));
    // two complete rounds, and "estop" and "press" still hold their initial values: no value
    drv->rounds(1);
    comm_watch_poll(2000);
    CHECK(tagnum("sys.comm.no_value") == 2);
    CHECK(tagstr("sys.comm.no_value_tags") == "estop, press");
    CHECK(stale(0));
    CHECK(stale(1));
    CHECK_FALSE(stale(2));                                   // (temp has its value)
    CHECK(tag_no_value(*estop));
    CHECK_FALSE(tag_no_value(*temp));
    CHECK(comm_watch_text().find("No value: estop, press") != std::string::npos);
    CHECK(top_text().find("No value") != std::string::npos);
    // the alarm on it: said, counted, shown - it waited for ever without a word
    CHECK(tagnum("sys.alarm.unchecked") == 1);
    CHECK(alarms().unchecked_count() == 1);
    CHECK(comm_watch_text().find("Alarms not checked: 1") != std::string::npos);
    CHECK(log.count("alarm 'estop' is NOT CHECKED: the device gives no value for its tag 'estop'") == 1);
    CHECK(log.count("tag 'press' (driver 'plc'): the device gives no value") == 1);
    comm_watch_poll(2500);
    CHECK(log.count("alarm 'estop' is NOT CHECKED") == 1);  // (once)

    // the values come: all back
    estop->set_number_from_device(0, drv);
    press->set_number_from_device(7, drv);
    comm_watch_poll(3000);
    CHECK(tagnum("sys.comm.no_value") == 0);
    CHECK(tagnum("sys.alarm.unchecked") == 0);
    CHECK_FALSE(stale(0));
    CHECK(comm_watch_text().empty());
    CHECK(log.count("alarm 'estop' is checked again") == 1);

    // a read that is refused later (Tag::set_device_refused - the Modbus driver at an exception): at once
    temp->set_device_refused(true);
    comm_watch_poll(3500);
    CHECK(stale(2));
    CHECK(tagnum("sys.comm.no_value") == 1);
    CHECK(tagnum("sys.alarm.unchecked") == 1);               // "hot" keeps its state and says so
    temp->set_number_from_device(26, drv);                   // a value: the refusal is over
    CHECK_FALSE(temp->device_refused());
    comm_watch_poll(4000);
    CHECK_FALSE(stale(2));

    // not connected: "No connection" says it, not "No value"
    temp->set_device_refused(true);
    drv->link(false);
    comm_watch_poll(5000);
    comm_watch_poll(5000 + kCommGraceMs);
    CHECK(tagnum("sys.comm.no_value") == 0);
    CHECK(comm_watch_text().find("No connection: plc") != std::string::npos);
    CHECK(comm_watch_text().find("No value") == std::string::npos);
    CHECK(stale(2));

    // a driver that does not read in rounds (OPC UA): kNoValueMs after it connected
    Tag* node = rt.tag("node", TagType::Int, 0);
    node->set_device_driver("ua");
    node->set_device_fed(true);
    LinkDriver* ua = add_driver("ua", false);
    ua->link(true);
    comm_watch_poll(10000);
    comm_watch_poll(10000 + kNoValueMs - 1);
    CHECK_FALSE(tag_no_value(*node));
    comm_watch_poll(10000 + kNoValueMs);
    CHECK(tag_no_value(*node));

    alarms().clear();
    project().stop_logs();
    comm_watch_configure(nullptr);
    ui().unload_all();
    drivers().stop_all();
}

// ================================================================ SAF5: the check after a recipe write

TEST_CASE("recipes: \"written and checked\" only for values read from the device after the write - a lost connection is \"not checked\"")
{
    Runtime rt;
    TempDir t;
    uint32_t clock = 1000;
    Tag* a = rt.tag("a", TagType::Int, 0);
    Tag* b = rt.tag("b", TagType::Int, 0);
    Tag* c = rt.tag("c", TagType::Int, 0);
    for(Tag* x : { a, b, c }) x->set_device_driver("plc");
    drivers().stop_all();
    LinkDriver* drv = add_driver("plc");
    for(Tag* x : { a, b, c }) drv->holds(x);
    drv->link(true);
    drv->rounds(1);
    REQUIRE(rt.wait_writable());                             // (read once: before that a recipe is not written either - #452 BUG-9)
    recipes().set_clock([&] { return clock; });
    json cfg = json::parse(R"~({ "verify_ms": 1000, "books": [ { "name": "p", "items": ["a", "b", "c"],
        "recipes": [ { "name": "B", "values": { "a": 201, "b": 202, "c": 203 } } ] } ] })~");
    REQUIRE(recipes().load(&cfg, t.base()) == 1);
    auto status = [] { return tagstr("sys.recipe.status"); };
    auto written = [] { return tagstr("sys.recipe.p.written"); };

    SUBCASE("the connection drops in the middle of the write: not checked, not in use; checked for real when it is back") {
        REQUIRE(recipes().write("p", "B") == "");
        rt.pump();
        CHECK(written() == "");                              // (not known yet)
        drv->link(false);                                    // two values went out, the third did not: the tags hold all three
        clock += 1100; recipes().poll();
        CHECK(status() == "'B' NOT checked: connection lost - not confirmed: a, b, c");
        CHECK(written() == "");
        CHECK_FALSE(recipes().verifying());
        // back: what the driver reads now is the PLC's - c never arrived
        drv->link(true);
        recipes().poll();
        c->set_number_from_device(103, drv);
        drv->rounds(1); recipes().poll();
        CHECK(status().find("NOT checked") != std::string::npos);      // (one round: maybe not all read yet)
        drv->rounds(1); recipes().poll();
        CHECK(status() == "'B': the PLC holds other values: c = 103 (not 203)");
        CHECK(written() == "");
    }
    SUBCASE("the connection dropped and came back before the check: the values read after it came back count") {
        REQUIRE(recipes().write("p", "B") == "");
        rt.pump();
        drv->link(false); recipes().poll();
        drv->link(true); recipes().poll();
        drv->rounds(1);
        clock += 1100; recipes().poll();
        CHECK(recipes().verifying());                        // (one round since it is back: not yet)
        drv->rounds(1); recipes().poll();
        CHECK(status() == "'B' written and checked");        // (the PLC held them: the driver read nothing else)
        CHECK(written() == "B");
    }
    SUBCASE("connected all the time: checked when two rounds of reading are through, not before") {
        REQUIRE(recipes().write("p", "B") == "");
        rt.pump();
        drv->rounds(1);
        clock += 1100; recipes().poll();
        CHECK(recipes().verifying());                        // (the round under way at the write does not count)
        CHECK(written() == "");
        drv->rounds(1);
        recipes().poll();
        CHECK(status() == "'B' written and checked");
        CHECK(written() == "B");
        // the PLC did not take one value
        REQUIRE(recipes().write("p", "B") == "");
        rt.pump();
        CHECK(written() == "");
        b->set_number_from_device(7, drv);
        drv->rounds(2);
        clock += 1100; recipes().poll();
        CHECK(status() == "'B': the PLC holds other values: b = 7 (not 202)");
        CHECK(written() == "");
    }
    SUBCASE("connected, but the driver never gets through a round: not checked after the wait") {
        REQUIRE(recipes().write("p", "B") == "");
        clock += 1100; recipes().poll();
        CHECK(recipes().verifying());
        clock += Recipes::kVerifyWaitMs + 100; recipes().poll();
        CHECK(status() == "'B' NOT checked: no answer from the device - not confirmed: a, b, c");
        CHECK(written() == "");
    }
    SUBCASE("a value whose read the PLC refuses is not checked") {
        REQUIRE(recipes().write("p", "B") == "");
        rt.pump();                                           // (sent, and a and b read at it: #483)
        c->set_device_refused(true);
        drv->rounds(2);
        clock += 1100 + Recipes::kVerifyWaitMs; recipes().poll();
        CHECK(status() == "'B' NOT checked: no answer from the device - not confirmed: c");
    }
    SUBCASE("no check asked for (verify_ms 0), or no device: in use at once, as before") {
        cfg["verify_ms"] = 0;
        REQUIRE(recipes().load(&cfg, t.base()) == 1);
        REQUIRE(recipes().write("p", "B") == "");
        CHECK(written() == "B");
        cfg["verify_ms"] = 1000;
        REQUIRE(recipes().load(&cfg, t.base()) == 1);
        for(Tag* x : { a, b, c }) x->set_device_driver("");
        REQUIRE(recipes().write("p", "B") == "");
        CHECK(written() == "B");
        clock += 1100; recipes().poll();
        CHECK(status() == "'B' written and checked");
    }

    recipes().clear();
    recipes().set_clock(nullptr);
    operation_log().clear();
    drivers().stop_all();
}

// ================================================================ SAF6: a value that does not fit its address

TEST_CASE("a value that does not fit: every type has its range, the edges fit, one past them does not; a text has its length")
{
    struct Row { const char* type; double lo, hi; };
    const Row rows[] = { { "u8", 0, 255 }, { "s8", -128, 127 }, { "u16", 0, 65535 }, { "s16", -32768, 32767 },
                         { "u32", 0, 4294967295.0 }, { "s32", -2147483648.0, 2147483647.0 } };
    for(const Row& r : rows) {
        CAPTURE(r.type);
        CHECK(Driver::raw_range_problem(r.type, r.lo).empty());
        CHECK(Driver::raw_range_problem(r.type, r.hi).empty());
        CHECK(Driver::raw_range_problem(r.type, r.hi + 0.4).empty());          // (rounds to the edge)
        CHECK(Driver::raw_range_problem(r.type, r.lo - 0.4).empty());
        CHECK_FALSE(Driver::raw_range_problem(r.type, r.hi + 0.5).empty());    // (rounds to one past it: it wrapped to the other end)
        CHECK_FALSE(Driver::raw_range_problem(r.type, r.lo - 0.5).empty());
        CHECK_FALSE(Driver::raw_range_problem(r.type, r.hi + 1).empty());
        CHECK_FALSE(Driver::raw_range_problem(r.type, r.lo - 1).empty());
        CHECK_FALSE(Driver::raw_range_problem(r.type, 1e30).empty());
        for(double none : { std::nan(""), std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity() })
            CHECK(Driver::raw_range_problem(r.type, none) == "not a finite number");
    }
    CHECK(Driver::raw_range_problem("s16", 40000) == "40000 does not fit s16 (-32768 .. 32767)");
    CHECK(Driver::raw_range_problem("u8", 300) == "300 does not fit u8 (0 .. 255)");
    // 64 bit: what a double can say of them
    CHECK(Driver::raw_range_problem("u64", 0).empty());
    CHECK(Driver::raw_range_problem("u64", 1.8e19).empty());
    CHECK_FALSE(Driver::raw_range_problem("u64", -1).empty());
    CHECK_FALSE(Driver::raw_range_problem("u64", 1.9e19).empty());
    CHECK(Driver::raw_range_problem("s64", -9.2e18).empty());
    CHECK(Driver::raw_range_problem("s64", 9.2e18).empty());
    CHECK_FALSE(Driver::raw_range_problem("s64", 9.3e18).empty());
    CHECK_FALSE(Driver::raw_range_problem("s64", -9.3e18).empty());
    // a float: beyond its largest; a double and a bit: only what is no number
    CHECK(Driver::raw_range_problem("float", 3.4e38).empty());
    CHECK_FALSE(Driver::raw_range_problem("float", 3.5e38).empty());
    CHECK(Driver::raw_range_problem("double", 1e300).empty());
    CHECK(Driver::raw_range_problem("", 5).empty());
    CHECK_FALSE(Driver::raw_range_problem("double", std::nan("")).empty());
    CHECK_FALSE(Driver::raw_range_problem("", std::nan("")).empty());
    // a text longer than the address holds
    CHECK(Driver::text_length_problem("LOT-2026", 8).empty());
    CHECK(Driver::text_length_problem("", 1).empty());
    CHECK(Driver::text_length_problem("LOT-2026-A", 8) == "the text has 10 characters, the address holds 8");
}

TEST_CASE("a write a driver did not send because the value does not fit is said on the screen, not only in the log")
{
    Runtime rt;
    LogCapture log;
    LinkDriver* drv = add_driver("plc");
    drv->link(true);
    write_watch_reset();
    CHECK_FALSE(drv->refuse_write("speed", ""));             // nothing wrong: written
    write_watch_poll(millis());
    CHECK(write_watch_text().empty());
    CHECK(drv->refuse_write("speed", Driver::raw_range_problem("s16", 40000)));
    CHECK(drv->refuse_write("state", Driver::raw_range_problem("u8", 300)));
    CHECK(log.count("fake: writing 'speed': 40000 does not fit s16 (-32768 .. 32767) - not written") == 1);
    write_watch_poll(millis());
    CHECK(write_watch_text().find("Not sent: state (does not fit the address), speed (does not fit the address)") != std::string::npos);
    CHECK(top_text().find("Not sent: state (does") != std::string::npos);     // (the display of the tests is 320 px wide: two lines of 192 px, then dots)
    write_watch_reset();
    drivers().stop_all();
}

TEST_CASE("a widget does not write a tag whose device is away: the tag keeps its value, the widget shows it again, the screen says so")
{
    // (the actions refused already; a switch, a slider or a field still changed the tag on the HMI, as if the PLC had it)
    Runtime rt;
    Tag* run = rt.tag("run", TagType::Bool, 0);
    Tag* sp = rt.tag("sp", TagType::Int, 40);
    Tag* local = rt.tag("local", TagType::Bool, 0);
    run->set_device_driver("plc");
    sp->set_device_driver("plc");
    LinkDriver* drv = add_driver("plc");
    drv->holds(run);
    drv->holds(sp);
    write_watch_reset();
    json scr = { { "name", "off" }, { "children", json::parse(R"json([
        { "type": "switch", "bind": "run" }, { "type": "slider", "min": 0, "max": 100, "bind": "sp" },
        { "type": "numeric_display", "bind": "sp", "input": true }, { "type": "switch", "bind": "local" } ])json") } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("off", "none"));
    lv_obj_t* sw = lv_obj_get_child(s, 0);
    lv_obj_t* slider = lv_obj_get_child(s, 1);
    lv_obj_t* field = lv_obj_get_child(s, 2);
    lv_obj_t* sw_local = lv_obj_get_child(s, 3);
    auto turn = [](lv_obj_t* o) { lv_obj_add_state(o, LV_STATE_CHECKED); lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, nullptr); };

    turn(sw);                                                // not connected
    CHECK(run->get_number() == 0);
    CHECK_FALSE(lv_obj_has_state(sw, LV_STATE_CHECKED));     // back to what the tag says
    lv_slider_set_value(slider, 90, LV_ANIM_OFF);
    lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, nullptr);
    CHECK(sp->get_number() == 40);
    CHECK(lv_slider_get_value(slider) == 40);
    lv_textarea_set_text(field, "77");
    lv_obj_send_event(field, LV_EVENT_READY, nullptr);
    CHECK(sp->get_number() == 40);
    CHECK(std::string(lv_textarea_get_text(field)) == "40");
    write_watch_poll(millis());
    CHECK(write_watch_text().find("sp (no connection)") != std::string::npos);
    CHECK(write_watch_text().find("run (no connection)") != std::string::npos);
    turn(sw_local);                                          // a tag of no device: as ever
    CHECK(local->get_number() == 1);

    drv->link(true);                                         // connected: written
    drv->rounds(1);
    REQUIRE(rt.wait_writable());                                // (and read once: before that it is not written either - #452 BUG-9)
    turn(sw);
    rt.pump();                                               // (written, and read at it: #483)
    rt.pump();
    CHECK(run->get_number() == 1);
    lv_textarea_set_text(field, "77");
    lv_obj_send_event(field, LV_EVENT_READY, nullptr);
    rt.pump();
    rt.pump();
    CHECK(sp->get_number() == 77);

    write_watch_reset();
    ui().unload_all();
    drivers().stop_all();
}

// ================================================================ SAF9 (a field that writes at every key), S18

TEST_CASE("textarea: showing its tag is no entry - nothing is written back, and a refused write that shows the tag again ends (review 5)")
{
    Runtime rt;
    Tag* f = rt.tag("f", TagType::Float, 1234.5678);
    Tag* note = rt.tag("note", std::string("abc"));
    for(const char* n : { "f", "note" }) tags().find(n)->set_device_driver("plc");
    LinkDriver* drv = add_driver("plc");
    drv->link(true);
    comm_watch_configure(nullptr);

    lv_obj_t* s = ui().build_screen(json::parse(R"({ "name": "ta", "children": [
        { "type": "textarea", "one_line": true, "bind": { "text": "f" } },
        { "type": "textarea", "one_line": true, "bind": { "text": { "tag": "f", "format": "%.1f" } } },
        { "type": "textarea", "one_line": true, "bind": { "text": "note" } }
    ] })"), "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("ta", "none"));
    comm_watch_poll(1000);
    // the PLC gives values: they are shown, rounded as the format says - and the tag keeps what the PLC said
    f->set_number(1234.5678, nullptr); rt.pump();
    f->set_number(12.34, nullptr); rt.pump();
    CHECK(std::string(lv_textarea_get_text(lv_obj_get_child(s, 1))) == "12.3");
    CHECK(f->get_number() == 12.34);
    f->set_number(1234.5678, nullptr); rt.pump();
    CHECK(f->get_number() == 1234.5678);   // (it was 1234.57: the shown text, written back)

    // the device is away: a value that still comes (a script, another widget) is shown - it ran into itself without end
    drv->link(false);
    comm_watch_poll(2000);
    note->set_string("xyz", nullptr); rt.pump();
    f->set_number(5, nullptr); rt.pump();
    CHECK(std::string(lv_textarea_get_text(lv_obj_get_child(s, 2))) == "xyz");
    CHECK(note->get().str == "xyz");
    CHECK(f->get_number() == 5);

    comm_watch_configure(nullptr);
    ui().unload_all();
    drivers().stop_all();
}

TEST_CASE("textarea with a level and a bind: a user below the level - the screen is built (it ran into itself without end; review 5)")
{
    Runtime rt;
    rt.tag("note", std::string("a"));
    const json users_cfg = json::parse(R"({ "list": [ { "name": "op", "level": 1, "pin": "1111" } ] })");
    users().load(&users_cfg, nullptr, "");
    lv_obj_t* s = ui().build_screen(json::parse(R"({ "name": "lv", "children": [
        { "type": "textarea", "level": 2, "bind": { "text": "note" } },
        { "type": "textarea", "level": 2, "level_deny": "hide", "bind": { "text": "note" } }
    ] })"), "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("lv", "none"));
    tags().find("note")->set_string("b", nullptr); rt.pump();
    CHECK(std::string(lv_textarea_get_text(lv_obj_get_child(s, 0))) == "b");
    ui().unload_all();
    users().load(nullptr, nullptr, "");
}

TEST_CASE("textarea on a number tag: only a whole number is written - \"-\" on the way to \"-5\" and an emptied field wrote 0")
{
    Runtime rt;
    Tag* n = rt.tag("n", TagType::Int, 42);
    Tag* f = rt.tag("f", TagType::Float, 1.5);
    Tag* txt = rt.tag("txt", std::string("abc"));
    json scr = { { "name", "ta" }, { "children", json::parse(R"json([
        { "type": "textarea", "bind": "n" }, { "type": "textarea", "bind": { "value": "f" } }, { "type": "textarea", "bind": "txt" } ])json") } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("ta", "none"));
    lv_obj_t* tn = lv_obj_get_child(s, 0);
    lv_obj_t* tf = lv_obj_get_child(s, 1);
    lv_obj_t* tt = lv_obj_get_child(s, 2);
    auto type = [](lv_obj_t* ta, const char* text) { lv_textarea_set_text(ta, text); lv_obj_send_event(ta, LV_EVENT_VALUE_CHANGED, nullptr); };

    for(const char* bad : { "", "-", ".", "+", "1.2.3", "12abc", "1e", "nan", "inf", "0x10" }) {
        CAPTURE(bad);
        type(tn, bad);
        type(tf, bad);
        CHECK(n->get_number() == 42);
        CHECK(f->get_number() == doctest::Approx(1.5));
        CHECK(std::string(lv_textarea_get_text(tn)) == bad);           // what is typed stays: it is on its way
        CHECK((top_text().find("not a number") != std::string::npos) == (*bad != '\0'));     // said, except for an empty field
    }
    type(tn, "-5");
    CHECK(n->get_number() == -5);
    CHECK(top_text().find("not a number") == std::string::npos);      // (the note goes with the first good number)
    type(tf, "-0.25");
    CHECK(f->get_number() == doctest::Approx(-0.25));
    type(tt, "-");                                                     // a text tag takes any text
    CHECK(txt->get().format() == "-");
    ui().unload_all();
}

TEST_CASE("tag: what is not a number (NaN, an infinity) is not written to a bool or an int tag - it became true / an integer nobody chose")
{
    Runtime rt;
    LogCapture log;
    Tag* b = rt.tag("b", TagType::Bool, 0);
    Tag* i = rt.tag("i", TagType::Int, 7);
    Tag* f = rt.tag("f", TagType::Float, 1);
    const double nan = std::nan(""), inf = std::numeric_limits<double>::infinity();
    for(double none : { nan, inf, -inf }) {
        CHECK_FALSE(b->set_number(none, nullptr));
        CHECK_FALSE(i->set_number(none, nullptr));
        CHECK_FALSE(i->set_number_from_device(none, nullptr));
        CHECK(b->get_number() == 0);
        CHECK(i->get_number() == 7);
    }
    for(double huge : { 1e19, -1e19, 9.3e18 }) {                       // beyond a 64 bit integer
        CHECK_FALSE(i->set_number(huge, nullptr));
        CHECK(i->get_number() == 7);
    }
    CHECK(i->set_number(9e18, nullptr));
    CHECK(i->set_number(7, nullptr));
    CHECK(log.count("tag 'b' (bool)") == 1);                           // said once per tag
    CHECK(log.count("tag 'i' (int)") == 1);
    CHECK(f->set_number(nan, nullptr));                                // a float tag can hold it (a broken sensor is shown as such)
    CHECK(std::isnan(f->get_number()));
    CHECK(b->set_number(1, nullptr));                                  // numbers go on as ever
    CHECK(i->set_number(8, nullptr));
}

// ================================================================ SAF12: shelving and a clock that was set back

TEST_CASE("alarm shelving: with the clock set back it still ends after its own length; the list shows the day when the end is not today")
{
    Runtime rt;
    TempDir t;
    LogCapture log;
    int64_t now = LogDb::now_ms();
    alarms().set_clock([&] { return now; });
    Tag* temp = rt.tag("temp", TagType::Float, 20);
    json cfg = json::parse(R"~({ "shelve_minutes": [30, 60], "items": [ { "name": "hot", "tag": "temp", "condition": "gt", "value": 50, "message": "Too hot" } ] })~");
    REQUIRE(alarms().load(&cfg, t.base()) == 1);
    rt.advance(1600);
    REQUIRE(alarms().shelve("hot", 30, "op"));
    const int64_t until = alarms().status("hot")->shelved_until_ms;
    CHECK(until == now + 30 * 60000);

    SUBCASE("while it runs: the clock goes back a year - the end is 30 minutes from the new now, not a year and 30 minutes") {
        now -= 365LL * 86400000;
        rt.advance(1100);                                    // (the timer looks every second)
        REQUIRE(alarms().status("hot")->shelved);
        CHECK(alarms().status("hot")->shelved_until_ms == now + 30 * 60000);
        CHECK(log.count("the clock was set back") == 1);
        temp->set_number(60, nullptr); rt.pump();
        CHECK_FALSE(alarms().active("hot"));                 // still shelved ...
        now += 30 * 60000 + 1000;
        rt.advance(1100);
        CHECK_FALSE(alarms().status("hot")->shelved);        // ... and back when its time is up
        CHECK(alarms().active("hot"));
    }
    SUBCASE("over a restart: read back with the clock a year behind - capped, and the capped end is what the next restart reads") {
        now -= 365LL * 86400000;
        REQUIRE(alarms().load(&cfg, t.base()) == 1);
        REQUIRE(alarms().status("hot")->shelved);
        const int64_t capped = alarms().status("hot")->shelved_until_ms;
        CHECK(capped <= now + 1440LL * 60000);               // (the row's own time is the real clock's here: the longest shelving)
        CHECK(capped > now);
        REQUIRE(alarms().load(&cfg, t.base()) == 1);
        CHECK(alarms().status("hot")->shelved_until_ms == capped);     // not pushed out again at every start
        now = capped + 1000;
        rt.advance(1100);
        CHECK_FALSE(alarms().status("hot")->shelved);
    }
    SUBCASE("a clock that goes forward ends it early, as before; one that stays leaves the end alone") {
        rt.advance(3000);
        CHECK(alarms().status("hot")->shelved_until_ms == until);
        CHECK(log.count("the clock was set back") == 0);
        now += 31 * 60000;
        rt.advance(1100);
        CHECK_FALSE(alarms().status("hot")->shelved);
    }

    // what the list says: the time today, with the day otherwise (in the order of the locale)
    const int64_t noon = LogDb::now_ms() / 86400000 * 86400000 + 12 * 3600000;       // (a moment well inside a day, whatever the zone)
    const std::string today = shelved_until_text(noon + 60000, noon);
    CHECK(today.size() == 5);
    CHECK(today[2] == ':');
    const std::string tomorrow = shelved_until_text(noon + 86400000, noon);
    CHECK(tomorrow.size() > 5);
    CHECK(tomorrow.substr(tomorrow.size() - 5) == shelved_until_text(noon, noon));    // the same time of day, after the day
    CHECK(tomorrow.find(LogDb::format_time(noon + 86400000).substr(8, 2)) != std::string::npos);
    const std::string next_year = shelved_until_text(noon + 400LL * 86400000, noon);
    CHECK(next_year.find(LogDb::format_time(noon + 400LL * 86400000).substr(0, 4)) != std::string::npos);     // another year: with the year
    CHECK(shelved_until_text(0, noon).empty());

    alarms().set_clock(nullptr);
    alarms().clear();
    project().stop_logs();
}

// ================================================================ SAF15: which alarm the banner shows

TEST_CASE("alarm banner and sys.alarm.latest: the most severe first, then an unacknowledged one, then the newest")
{
    Runtime rt;
    TempDir t;
    Tag* crit = rt.tag("crit", TagType::Bool, 0);
    Tag* crit2 = rt.tag("crit2", TagType::Bool, 0);
    Tag* warn = rt.tag("warn", TagType::Bool, 0);
    Tag* info = rt.tag("info", TagType::Bool, 0);
    json cfg = json::parse(R"~({ "flood_count": 0, "items": [
        { "name": "crit", "tag": "crit", "severity": "critical", "message": "Emergency stop" },
        { "name": "crit2", "tag": "crit2", "severity": "critical", "message": "Guard open" },
        { "name": "warn", "tag": "warn", "severity": "warning", "message": "Filter" },
        { "name": "info", "tag": "info", "severity": "info", "message": "Door" } ] })~");
    REQUIRE(alarms().load(&cfg, t.base()) == 4);
    rt.advance(1600);
    json scr = { { "name", "bn" }, { "children", json::parse(R"json([ { "type": "alarm_banner", "w": 600, "h": 36 } ])json") } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("bn", "none"));
    auto banner = [&] { rt.advance(300); return std::string(lv_label_get_text(lv_obj_get_child(lv_obj_get_child(s, 0), 0))); };
    auto raise = [&](Tag* x) { x->set_number(1, nullptr); rt.pump(); rt.advance(20); };

    raise(crit);
    raise(warn);                                             // newer, less severe: it took the banner
    CHECK(tagstr("sys.alarm.latest") == "Emergency stop");
    CHECK(tagstr("sys.alarm.latest_severity") == "critical");
    CHECK(banner().find("Emergency stop") != std::string::npos);
    CHECK(banner().find("(+1)") != std::string::npos);
    raise(info);
    CHECK(tagstr("sys.alarm.latest") == "Emergency stop");
    // acknowledged, still active: the most severe stays first
    REQUIRE(alarms().ack("crit", "op"));
    CHECK(tagstr("sys.alarm.latest") == "Emergency stop");
    CHECK(banner().find("Emergency stop") != std::string::npos);
    // of the same severity: the unacknowledged one, then the newest
    raise(crit2);
    CHECK(tagstr("sys.alarm.latest") == "Guard open");
    CHECK(banner().find("Guard open") != std::string::npos);
    REQUIRE(alarms().ack("crit2", "op"));
    CHECK(tagstr("sys.alarm.latest") == "Guard open");       // both acknowledged: the newer
    // the critical ones gone: the warning, before the newer info
    crit->set_number(0, nullptr); crit2->set_number(0, nullptr); rt.pump();
    CHECK(tagstr("sys.alarm.latest") == "Filter");
    CHECK(banner().find("Filter") != std::string::npos);

    ui().unload_all();
    alarms().clear();
    project().stop_logs();
}

// ================================================================ review 5, SAF5 / SAF10: alarms that are not checked

namespace {
bool alarm_active(const char* name)
{
    for(const AlarmStatus& a : alarms().current()) if(a.name == name) return a.active;
    return false;
}
std::string texts_under(lv_obj_t* o)
{
    std::string all;
    if(lv_obj_check_type(o, &lv_label_class)) all += std::string(lv_label_get_text(o)) + "\n";
    for(uint32_t i = 0; i < lv_obj_get_child_count(o); i++) all += texts_under(lv_obj_get_child(o, static_cast<int32_t>(i)));
    return all;
}
}

TEST_CASE("alarm: a suppress_tag without a value - its address refused, its device away - does not suppress; the alarm comes and counts as not checked")
{
    Runtime rt;
    TempDir t;
    LogCapture log;
    Tag* estop = rt.tag("estop", TagType::Bool, 0);
    Tag* running = rt.tag("running", TagType::Bool, 0);
    Tag* mode = rt.tag("mode", TagType::Int, 0);
    Tag* limit = rt.tag("limit", TagType::Int, 0);
    for(Tag* x : { estop, running, limit }) { x->set_device_driver("plc"); x->set_device_fed(true); }
    mode->set_device_driver("drive");
    mode->set_device_fed(true);
    LinkDriver* plc = add_driver("plc");
    LinkDriver* drive = add_driver("drive");
    comm_watch_configure(nullptr);
    // "estop": suppressed while the machine is NOT running; "estop2": suppressed in mode 0 (a tag of another device)
    json acfg = json::parse(R"~({ "items": [
        { "name": "estop", "tag": "estop", "severity": "critical", "message": "Emergency stop", "suppress_tag": "running", "suppress_condition": "false" },
        { "name": "estop2", "tag": "estop", "message": "Emergency stop 2", "suppress_tag": "mode", "suppress_condition": "eq", "suppress_value": 0 } ] })~");
    REQUIRE(alarms().load(&acfg, t.base()) == 2);
    plc->link(true);
    drive->link(true);
    comm_watch_poll(1000);
    estop->set_number_from_device(1, plc);
    rt.pump();
    // the start: the suppress tags were not read yet - the alarms wait for them (not raised for a moment at every start)
    CHECK_FALSE(alarm_active("estop"));
    CHECK_FALSE(alarm_active("estop2"));
    CHECK(tagnum("sys.alarm.unchecked") == 0);

    // the PLC refuses the address of "running": it held its initial 0 = "not running" = suppressed, for ever, without a word
    running->set_device_refused(true);
    comm_watch_poll(1500);
    rt.pump();
    CHECK(alarm_active("estop"));
    CHECK_FALSE(alarm_active("estop2"));                     // (its suppress tag may still come)
    CHECK(tagnum("sys.alarm.unchecked") == 1);
    CHECK(comm_watch_text().find("Alarms not checked: 1") != std::string::npos);
    CHECK(log.count("alarm 'estop' is NOT CHECKED: the device gives no value for its tag 'running'") == 1);
    CHECK(log.count("alarm 'estop': its suppress_tag 'running' has no value") == 1);
    comm_watch_poll(2000);
    CHECK(log.count("alarm 'estop': its suppress_tag 'running' has no value") == 1);      // (once)

    // its value comes: suppressed again as the project says (not running), and raised when the machine runs
    running->set_number_from_device(0, plc);
    mode->set_number_from_device(0, drive);
    rt.pump();
    comm_watch_poll(2500);
    rt.pump();
    CHECK_FALSE(alarm_active("estop"));
    CHECK_FALSE(alarm_active("estop2"));                     // (mode 0: suppressed)
    CHECK(tagnum("sys.alarm.unchecked") == 0);
    running->set_number_from_device(1, plc);
    rt.pump();
    CHECK(alarm_active("estop"));

    // the device of the other suppress tag goes away: the last value it gave does not suppress for ever
    drive->link(false);
    comm_watch_poll(3000);
    rt.pump();
    CHECK_FALSE(alarm_active("estop2"));                     // (a short drop: the grace time)
    comm_watch_poll(3000 + kCommGraceMs);
    rt.pump();
    CHECK(alarm_active("estop2"));
    CHECK(tagnum("sys.alarm.unchecked") == 1);
    CHECK(log.count("alarm 'estop2': its suppress_tag 'mode' has no value") == 1);
    // ... and it is back
    drive->link(true);
    comm_watch_poll(8000);
    rt.pump();
    CHECK_FALSE(alarm_active("estop2"));
    CHECK(tagnum("sys.alarm.unchecked") == 0);

    alarms().clear();
    project().stop_logs();
    comm_watch_configure(nullptr);
    drivers().stop_all();
}

TEST_CASE("alarms of a device that is away are not checked: counted, said once in the log, and a banner or list with nothing to show says so - not \"No alarms\"")
{
    Runtime rt;
    TempDir t;
    LogCapture log;
    Tag* estop = rt.tag("estop", TagType::Bool, 0);
    Tag* temp = rt.tag("temp", TagType::Float, 20);
    Tag* max = rt.tag("max", TagType::Float, 80);
    Tag* local = rt.tag("local", TagType::Bool, 0);          // (no device: always checked)
    for(Tag* x : { estop, temp }) { x->set_device_driver("plc"); x->set_device_fed(true); }
    max->set_device_driver("other");                         // the limit "hot" compares with: another device
    max->set_device_fed(true);
    LinkDriver* plc = add_driver("plc");
    LinkDriver* other = add_driver("other");
    // (as with "comm_alarm": false - no "No connection" alarm - and "comm_warning": false or the badge folded)
    const json off = false;
    comm_watch_configure(&off);
    json acfg = json::parse(R"~({ "items": [ { "name": "estop", "tag": "estop", "severity": "critical", "message": "Emergency stop" },
                                             { "name": "hot", "tag": "temp", "condition": "gt", "value_tag": "max", "message": "Too hot" },
                                             { "name": "door", "tag": "local", "message": "Door open" } ] })~");
    REQUIRE(alarms().load(&acfg, t.base()) == 3);
    json scr = { { "name", "al" }, { "children", json::parse(R"json([ { "type": "alarm_banner", "w": 400 }, { "type": "alarm_list", "y": 50, "w": 400, "h": 200 } ])json") } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("al", "none"));
    plc->link(true);
    other->link(true);
    estop->set_number_from_device(0, plc);
    temp->set_number_from_device(25, plc);
    max->set_number_from_device(80, other);
    comm_watch_poll(1000);
    rt.advance(700);
    CHECK(tagnum("sys.alarm.unchecked") == 0);
    CHECK(texts_under(s).find("No alarms") != std::string::npos);
    CHECK(texts_under(s).find("not checked") == std::string::npos);

    // the PLC goes: its alarms keep their state - nothing can be checked, and the screen said "No alarms"
    plc->link(false);
    comm_watch_poll(2000);
    CHECK(tagnum("sys.alarm.unchecked") == 0);               // (a short drop: the grace time)
    comm_watch_poll(2000 + kCommGraceMs);
    rt.advance(700);
    CHECK(tagnum("sys.alarm.unchecked") == 2);
    CHECK(alarms().unchecked_count() == 2);
    CHECK(top_text().empty());                               // (the badge is off)
    const std::string shown = texts_under(s);
    CHECK(shown.find("No alarms") == std::string::npos);
    CHECK(texts_under(lv_obj_get_child(s, 0)).find("Alarms not checked: 2") != std::string::npos);     // the banner
    CHECK(texts_under(lv_obj_get_child(s, 1)).find("Alarms not checked: 2") != std::string::npos);     // the list
    CHECK(log.count("2 alarm(s) are NOT CHECKED: no connection to the device of their tags ('plc')") == 1);
    comm_watch_poll(9000);
    CHECK(log.count("NOT CHECKED") == 1);                    // (one line, once)

    // an alarm that is there is shown as ever; the list still says what is not checked
    local->set_number(1, nullptr);
    rt.advance(700);
    CHECK(texts_under(lv_obj_get_child(s, 0)).find("Door open") != std::string::npos);
    CHECK(texts_under(lv_obj_get_child(s, 1)).find("Door open") != std::string::npos);
    CHECK(texts_under(lv_obj_get_child(s, 1)).find("Alarms not checked: 2") != std::string::npos);
    local->set_number(0, nullptr);
    alarms().ack_all("");
    rt.advance(700);

    // back: checked again; then only the device of the limit goes - the alarm that compares with it is not checked
    plc->link(true);
    comm_watch_poll(10000);
    rt.advance(700);
    CHECK(tagnum("sys.alarm.unchecked") == 0);
    CHECK(texts_under(lv_obj_get_child(s, 0)).find("No alarms") != std::string::npos);
    CHECK(log.count("the alarms of the device(s) that were away are checked again") == 1);
    other->link(false);
    comm_watch_poll(11000);
    comm_watch_poll(11000 + kCommGraceMs);
    rt.advance(700);
    CHECK(tagnum("sys.alarm.unchecked") == 1);
    CHECK(texts_under(lv_obj_get_child(s, 0)).find("Alarms not checked: 1") != std::string::npos);

    alarms().clear();
    project().stop_logs();
    comm_watch_configure(nullptr);
    ui().unload_all();
    drivers().stop_all();
}

TEST_CASE("a value is old when its device is away - an MQTT subscribe, the PLC that reads it, the PLC it is only written to - not when the broker it is published by is")
{
    Runtime rt;
    TempDir t;
    LogCapture log;
    Tag* temp = rt.tag("temp", TagType::Float, 0);           // from the broker (subscribe)
    Tag* level = rt.tag("level", TagType::Int, 0);           // read by A ("ro")
    Tag* note = rt.tag("note", TagType::Int, 0);             // the HMI's, published
    Tag* sp = rt.tag("sp", TagType::Int, 0);                 // only written to B ("wo")
    const json cfg = json::parse(R"~([
        { "name": "mq", "type": "mqtt", "subscribe": [ { "tag": "temp" } ], "publish": [ "note", "temp" ] },
        { "name": "B", "type": "modbus_tcp", "map": [ { "tag": "sp", "addr": 6, "access": "wo" } ] },
        { "name": "A", "type": "modbus_tcp", "map": [ { "tag": "level", "addr": 1, "access": "ro" } ] } ])~");
    mark_device_drivers(&cfg);                                // (as Project does - test_project.cpp checks that it does)
    CHECK(temp->write_driver().empty());                     // (#453: written freely, never the broker's)
    CHECK(level->write_driver() == "A");                     // (a read-only row: the write is refused there)
    LinkDriver* mq = add_driver("mq", false);
    LinkDriver* a = add_driver("A");
    LinkDriver* b = add_driver("B");
    comm_watch_configure(nullptr);
    json acfg = json::parse(R"~({ "items": [ { "name": "hot", "tag": "temp", "condition": "gt", "value": 50, "message": "Too hot" },
                                             { "name": "high", "tag": "level", "condition": "gt", "value": 5, "message": "Too high" },
                                             { "name": "many", "tag": "note", "condition": "gt", "value": 5, "message": "Many" },
                                             { "name": "big", "tag": "sp", "condition": "gt", "value": 5, "message": "Big" } ] })~");
    REQUIRE(alarms().load(&acfg, t.base()) == 4);
    json scr = { { "name", "fed" }, { "children", json::parse(R"json([ { "type": "label", "bind": { "text": "temp" } },
        { "type": "label", "y": 30, "bind": { "text": "level" } }, { "type": "label", "y": 60, "bind": { "text": "note" } },
        { "type": "label", "y": 90, "bind": { "text": "sp" } } ])json") } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("fed", "none"));
    auto stale = [&](int i) { return lv_obj_has_state(lv_obj_get_child(s, i), LV_STATE_USER_4); };
    for(LinkDriver* d : { mq, a, b }) d->link(true);
    temp->set_number_from_device(60, mq);
    level->set_number_from_device(9, a);
    note->set_number(9, nullptr);
    sp->set_number(9, nullptr);
    comm_watch_poll(1000);
    rt.advance(700);
    CHECK(alarms().active("hot"));
    CHECK(alarms().active("high"));
    CHECK(tagnum("sys.alarm.unchecked") == 0);
    for(int i = 0; i < 4; i++) CHECK_FALSE(stale(i));

    // the broker goes: the value that came from it is old - greyed, its alarm not checked (#453 had it white and checked)
    mq->link(false);
    comm_watch_poll(2000);
    CHECK(stale(0));
    CHECK_FALSE(stale(2));                                   // (published only: the HMI's, never greyed)
    comm_watch_poll(2000 + kCommGraceMs);
    rt.advance(700);
    CHECK(tagnum("sys.alarm.unchecked") == 1);
    CHECK(log.count("1 alarm(s) are NOT CHECKED: no connection to the device of their tags ('mq')") == 1);
    mq->link(true);
    comm_watch_poll(9000);
    rt.advance(700);
    CHECK_FALSE(stale(0));
    CHECK(tagnum("sys.alarm.unchecked") == 0);

    // B goes: "level" is A's - white, checked; "sp" (written only to B) is greyed
    b->link(false);
    comm_watch_poll(10000);
    comm_watch_poll(10000 + kCommGraceMs);
    rt.advance(700);
    CHECK_FALSE(stale(1));
    CHECK(stale(3));                                         // (what the HMI asked of B: not known to be held - as before #453)
    CHECK(tagnum("sys.alarm.unchecked") == 1);               // ("big")
    b->link(true);
    comm_watch_poll(20000);
    rt.advance(700);
    CHECK(tagnum("sys.alarm.unchecked") == 0);
    // the PLC that reads it goes: old - greyed, not checked
    a->link(false);
    comm_watch_poll(21000);
    comm_watch_poll(21000 + kCommGraceMs);
    rt.advance(700);
    CHECK(stale(1));
    CHECK_FALSE(stale(3));
    CHECK(tagnum("sys.alarm.unchecked") == 1);
    CHECK(log.count("1 alarm(s) are NOT CHECKED: no connection to the device of their tags ('A')") == 1);

    alarms().clear();
    project().stop_logs();
    comm_watch_configure(nullptr);
    ui().unload_all();
    drivers().stop_all();
    mark_device_drivers(nullptr);
}

}
