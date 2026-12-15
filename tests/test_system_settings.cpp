// System settings: pages -> tags -> generated screens -> apply.
#include <doctest.h>
#include <functional>
#include <iterator>
#include <set>
#include "check.hpp"
#include "data_transfer.hpp"
#include "deploy_service.hpp"
#include "driver.hpp"
#include "key_service.hpp"
#include "mail.hpp"
#include "schedule.hpp"
#include "sound.hpp"
#include "upload.hpp"
#include "vnc.hpp"
#include "operation_log.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "script.hpp"
#include "serial_ports.hpp"
#include "system_settings.hpp"
#include "system_i18n.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "temp_dir.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <thread>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

// A page with one field of every type that records what apply() received.
class FakePage final : public SettingsPage {
public:
    std::map<std::string, std::string> last_values;
    int applies = 0;
    std::string fail_with;
    std::string name_value = "Alice";
    double rate_value = 2.5;

    std::string id() const override { return "fake"; }
    std::string title() const override { return "Fake page"; }
    std::vector<SettingField> fields() override
    {
        std::vector<SettingField> out;
        SettingField t; t.key = "name"; t.label = "Name"; t.type = SettingField::Type::Text; t.value = name_value; out.push_back(t);
        SettingField pw; pw.key = "secret"; pw.label = "Secret"; pw.type = SettingField::Type::Text; pw.password = true; pw.value = "1234"; out.push_back(pw);
        SettingField n; n.key = "rate"; n.label = "Rate"; n.type = SettingField::Type::Number; n.value = std::to_string(rate_value); n.decimals = 1; n.unit = " Hz"; out.push_back(n);
        SettingField b; b.key = "on"; b.label = "On"; b.type = SettingField::Type::Bool; b.value = "1"; out.push_back(b);
        SettingField s; s.key = "mode"; s.label = "Mode"; s.type = SettingField::Type::Select; s.options = { "dhcp", "static" }; s.value = "static"; out.push_back(s);
        SettingField i; i.key = "info"; i.label = "Info"; i.type = SettingField::Type::Info; i.value = "read only"; out.push_back(i);
        return out;
    }
    std::string apply(const std::map<std::string, std::string>& values) override
    {
        applies++;
        last_values = values;
        if(!fail_with.empty()) return fail_with;
        name_value = values.at("name");
        rate_value = std::atof(values.at("rate").c_str());
        return "";
    }
};

lv_obj_t* nth(lv_obj_t* parent, int32_t idx)
{
    int32_t seen = 0;
    for(uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t* c = lv_obj_get_child(parent, static_cast<int32_t>(i));
        if(lv_obj_check_type(c, &lv_dropdownlist_class)) continue;
        if(seen++ == idx) return c;
    }
    return nullptr;
}

struct TempProject {
    hmltest::TempDir tmp{ "hml_sys_test" };
    fs::path dir = tmp.path();
    std::string write(const std::string& rel, const std::string& text)
    {
        fs::path p = dir / rel;
        std::ofstream f(p, std::ios::binary);
        f << text;
        return p.generic_string();
    }
};

} // namespace

TEST_CASE("pages become tags, screens and an apply round trip")
{
    Runtime rt;
    SystemSettings& sys = system_settings();
    auto page_owner = std::make_unique<FakePage>();
    FakePage* page = page_owner.get();
    sys.add_page(std::move(page_owner));
    CHECK(sys.page_count() == 1);
    CHECK(sys.page("fake") == page);
    CHECK(sys.page("nope") == nullptr);

    sys.create_tags();
    REQUIRE(tags().find("sys.fake.name"));
    CHECK(tags().find("sys.fake.name")->get().str == "Alice");
    CHECK(tags().find("sys.fake.secret")->get().str == "1234");
    CHECK(tags().find("sys.fake.rate")->type() == TagType::Float);
    CHECK(tags().find("sys.fake.rate")->get_number() == doctest::Approx(2.5));
    CHECK(tags().find("sys.fake.on")->type() == TagType::Bool);
    CHECK(tags().find("sys.fake.on")->get_number() == doctest::Approx(1));
    CHECK(tags().find("sys.fake.mode")->type() == TagType::Int);
    CHECK(tags().find("sys.fake.mode")->get_number() == doctest::Approx(1));      // index of "static"
    CHECK(tags().find("sys.fake.info")->get().str == "read only");
    CHECK(tags().find("sys.fake.status")->get().str.find(sys_text("Your changes are not applied yet: press Apply first (this used the settings as they were).")) == std::string::npos);
    CHECK(SystemSettings::is_system_tag("sys.fake.name"));
    CHECK_FALSE(SystemSettings::is_system_tag("system"));

    SUBCASE("screens: a menu plus one screen per page, built with the normal widgets") {
        std::vector<json> screens = sys.screens(480, 320);
        REQUIRE(screens.size() == 2);
        CHECK(jstr(screens[0], "name", "") == "__system");
        CHECK(jstr(screens[1], "name", "") == "__system_fake");
        for(const json& s : screens) REQUIRE(ui().build_screen(s, "") != nullptr);
        CHECK(ui().screen_count() == 2);

        REQUIRE(ui().show_screen("__system", "none"));
        lv_obj_t* menu = lv_screen_active();
        // header, the tabs of the groups (one group has pages here) and the line under them, the tiles of the group
        REQUIRE(lv_obj_get_child_count(menu) == 4);
        CHECK(lv_obj_get_child_count(nth(menu, 2)) == 1);
        CHECK(lv_obj_get_child_count(nth(menu, 1)) == 1);
        CHECK(tags().find("sys.menu.tab")->get_number() == 0);
        lv_obj_t* list = nth(menu, 3);
        REQUIRE(list);
        REQUIRE(lv_obj_get_child_count(list) == 1);
        lv_obj_t* item = lv_obj_get_child(list, 0);
        lv_obj_update_layout(menu);
        // a tile, not a button over the whole width: beside the tiles and at the right edge
        // there is room to put a finger down without opening a page
        CHECK(lv_obj_get_width(item) < lv_obj_get_width(list) / 2);
        CHECK(lv_obj_get_x2(item) + 20 <= lv_obj_get_width(list));
        CHECK(std::string(lv_label_get_text(lv_obj_get_child(item, 0))).find("Fake") != std::string::npos);
        CHECK(tags().find("sys.fake.summary") != nullptr);
        lv_obj_send_event(item, LV_EVENT_CLICKED, nullptr);               // goto the page
        CHECK(ui().current_screen() == std::optional<std::string>("__system_fake"));

        rt.advance(400);
        lv_obj_t* pg = lv_screen_active();
        lv_obj_t* content = nth(pg, 1);
        REQUIRE(content);
        // 6 field rows (the message of the page is not in the list). Nothing in the list that scrolls acts by itself: Apply is in the bar at the top
        REQUIRE(lv_obj_get_child_count(content) == 6);
        for(uint32_t i = 0; i < lv_obj_get_child_count(content); i++) CHECK_FALSE(lv_obj_check_type(lv_obj_get_child(content, static_cast<int32_t>(i)), &lv_button_class));
        auto widget_of_row = [&](int32_t row) { return nth(lv_obj_get_child(content, row), 1); };
        CHECK(lv_obj_check_type(widget_of_row(0), &lv_textarea_class));
        CHECK(std::string(lv_textarea_get_text(widget_of_row(0))) == "Alice");
        CHECK(lv_textarea_get_password_mode(widget_of_row(1)));
        CHECK(lv_obj_check_type(widget_of_row(2), &lv_textarea_class));
        CHECK(std::string(lv_textarea_get_text(widget_of_row(2))) == "2.5 Hz");
        CHECK(lv_obj_check_type(widget_of_row(3), &lv_switch_class));
        CHECK(lv_obj_has_state(widget_of_row(3), LV_STATE_CHECKED));
        CHECK(lv_obj_check_type(widget_of_row(4), &lv_dropdown_class));
        CHECK(lv_dropdown_get_selected(widget_of_row(4)) == 1);
        CHECK(lv_obj_check_type(widget_of_row(5), &lv_label_class));
        CHECK(std::string(lv_label_get_text(widget_of_row(5))) == "read only");
        lv_obj_t* apply_btn = nth(nth(pg, 0), 3);                          // header: back, title, the clock, Apply
        REQUIRE(apply_btn);
        REQUIRE(lv_obj_check_type(apply_btn, &lv_button_class));

        // edit through the widgets, then Apply (a "call" action registered by the fixture)
        lv_textarea_set_text(widget_of_row(0), "Bob");
        lv_obj_send_event(widget_of_row(0), LV_EVENT_READY, nullptr);
        lv_textarea_set_text(widget_of_row(2), "7");
        lv_obj_send_event(widget_of_row(2), LV_EVENT_READY, nullptr);
        lv_obj_remove_state(widget_of_row(3), LV_STATE_CHECKED);
        lv_obj_send_event(widget_of_row(3), LV_EVENT_VALUE_CHANGED, nullptr);
        lv_dropdown_set_selected(widget_of_row(4), 0);
        lv_obj_send_event(widget_of_row(4), LV_EVENT_VALUE_CHANGED, nullptr);
        lv_obj_send_event(apply_btn, LV_EVENT_CLICKED, nullptr);

        CHECK(page->applies == 1);
        CHECK(page->last_values.at("name") == "Bob");
        CHECK(page->last_values.at("secret") == "1234");
        CHECK(page->last_values.at("rate") == "7");
        CHECK(page->last_values.at("on") == "0");
        CHECK(page->last_values.at("mode") == "dhcp");
        CHECK(page->last_values.at("info") == "read only");
        CHECK(tags().find("sys.fake.status")->get().str == "Applied");
        rt.pump();
        CHECK(std::string(lv_textarea_get_text(widget_of_row(2))) == "7.0 Hz");   // refreshed from the page

        // "< Back" in the header returns to the menu
        lv_obj_t* back = nth(nth(pg, 0), 0);
        lv_obj_send_event(back, LV_EVENT_CLICKED, nullptr);
        CHECK(ui().current_screen() == std::optional<std::string>("__system"));
    }
    SUBCASE("apply reports page errors through the status tag") {
        page->fail_with = "boom";
        CHECK(sys.apply("fake") == "boom");
        CHECK(tags().find("sys.fake.status")->get().str == "boom");
        CHECK(sys.apply("nope") == "unknown page");
    }
    SUBCASE("refresh re-reads the page values") {
        page->name_value = "Carol";
        sys.refresh("fake");
        CHECK(tags().find("sys.fake.name")->get().str == "Carol");
        { TagGuardPass person; tags().find("sys.fake.name")->set_string("edited", nullptr); }
        sys.refresh();
        CHECK(tags().find("sys.fake.name")->get().str == "Carol");
    }
    SUBCASE("the 'system' action opens the menu") {
        for(const json& s : sys.screens(800, 480)) REQUIRE(ui().build_screen(s, ""));
        lv_obj_t* home = ui().build_screen(json::parse(R"json({ "name": "home", "children": [ { "type": "button", "on_click": { "action": "system", "anim": "none" } } ] })json"), "");
        REQUIRE(home);
        REQUIRE(ui().show_screen("home", "none"));
        lv_obj_send_event(lv_obj_get_child(home, 0), LV_EVENT_CLICKED, nullptr);
        CHECK(ui().current_screen() == std::optional<std::string>("__system"));
        CHECK(ui().back());
        CHECK(ui().current_screen() == std::optional<std::string>("home"));

        // home -> System -> page -> Back -> Back must land on home again (no history loop)
        lv_obj_send_event(lv_obj_get_child(home, 0), LV_EVENT_CLICKED, nullptr);
        REQUIRE(ui().current_screen() == std::optional<std::string>("__system"));
        lv_obj_t* menu = lv_screen_active();
        lv_obj_send_event(lv_obj_get_child(nth(menu, 3), 0), LV_EVENT_CLICKED, nullptr);   // first page
        REQUIRE(ui().current_screen() == std::optional<std::string>("__system_fake"));
        rt.advance(400);
        lv_obj_t* pg = lv_screen_active();
        lv_obj_send_event(nth(nth(pg, 0), 0), LV_EVENT_CLICKED, nullptr);                  // page "< Back"
        CHECK(ui().current_screen() == std::optional<std::string>("__system"));
        rt.advance(400);
        lv_obj_send_event(nth(nth(lv_screen_active(), 0), 0), LV_EVENT_CLICKED, nullptr);  // menu "< Back"
        CHECK(ui().current_screen() == std::optional<std::string>("home"));
        CHECK_FALSE(ui().back());                                                          // history fully unwound
    }
    SUBCASE("registering a page twice replaces it") {
        sys.add_page(std::make_unique<FakePage>());
        CHECK(sys.page_count() == 1);
        CHECK(sys.page("fake") != page);
    }
}

// A date and a time of a page are chosen on rollers (datetime_input), not typed on the text keyboard (#805)
TEST_CASE("a Date and a Time field are rollers; their text goes to apply()")
{
    struct DatePage final : public SettingsPage {
        std::map<std::string, std::string> got;
        std::string id() const override { return "dt"; }
        std::string title() const override { return "Dates"; }
        std::vector<SettingField> fields() override
        {
            SettingField d; d.key = "date"; d.label = "Date"; d.type = SettingField::Type::Date; d.value = "2026-12-15";
            SettingField t; t.key = "time"; t.label = "Time"; t.type = SettingField::Type::Time; t.value = "22:30";
            return { d, t };
        }
        std::string apply(const std::map<std::string, std::string>& values) override { got = values; return ""; }
    };
    Runtime rt;
    SystemSettings& sys = system_settings();
    auto owner = std::make_unique<DatePage>();
    DatePage* page = owner.get();
    sys.add_page(std::move(owner));
    sys.create_tags();
    CHECK(tags().find("sys.dt.date")->get().str == "2026-12-15");
    CHECK(tags().find("sys.dt.time")->get().str == "22:30");
    std::vector<json> screens = sys.screens(480, 320);
    REQUIRE(screens.size() == 2);
    const std::string text = screens[1].dump();
    CHECK(text.find(R"("bind":"sys.dt.date","mode":"date","type":"datetime_input")") != std::string::npos);
    CHECK(text.find(R"("bind":"sys.dt.time","mode":"time","type":"datetime_input")") != std::string::npos);
    CHECK(text.find("text_display") == std::string::npos);                 // no text field to type them in
    for(const json& sc : screens) REQUIRE(ui().build_screen(sc, "") != nullptr);
    REQUIRE(ui().show_screen("__system_dt", "none"));
    // the rollers in order: year, month, day, then hour, minute - turned as a finger does
    std::vector<lv_obj_t*> rollers;
    std::function<void(lv_obj_t*)> walk = [&](lv_obj_t* o) {
        if(lv_obj_check_type(o, &lv_roller_class)) rollers.push_back(o);
        for(uint32_t i = 0; i < lv_obj_get_child_count(o); i++) walk(lv_obj_get_child(o, static_cast<int32_t>(i)));
    };
    walk(lv_screen_active());
    REQUIRE(rollers.size() == 5);
    auto turn = [](lv_obj_t* r, uint32_t idx) { lv_roller_set_selected(r, idx, LV_ANIM_OFF); lv_obj_send_event(r, LV_EVENT_VALUE_CHANGED, nullptr); };
    turn(rollers[2], 23);                                                  // day 24
    turn(rollers[3], 8);                                                   // 08
    turn(rollers[4], 5);                                                   // :05
    rt.pump();
    CHECK(tags().find("sys.dt.date")->get().str == "2026-12-24");
    CHECK(tags().find("sys.dt.time")->get().str == "08:05");
    CHECK(sys.apply("dt") == "");
    CHECK(page->got["date"] == "2026-12-24");
    CHECK(page->got["time"] == "08:05");
    ui().unload_all();
}

TEST_CASE("call actions: registered names run, unknown names are ignored")
{
    Runtime rt;
    std::string got;
    ui().register_action("echo", [&](const std::string& arg) { got = arg; });
    lv_obj_t* s = ui().build_screen(json::parse(R"json({ "name": "s", "children": [
        { "type": "button", "on_click": { "action": "call", "fn": "echo", "arg": "hello" } },
        { "type": "button", "on_click": { "action": "call", "fn": "nope", "arg": "x" } },
        { "type": "button", "on_click": [ { "action": "call" }, { "action": "call", "fn": "echo", "arg": "second" } ] }
    ] })json"), "");
    REQUIRE(s);
    lv_obj_send_event(lv_obj_get_child(s, 0), LV_EVENT_CLICKED, nullptr);
    CHECK(got == "hello");
    lv_obj_send_event(lv_obj_get_child(s, 1), LV_EVENT_CLICKED, nullptr);
    CHECK(got == "hello");
    lv_obj_send_event(lv_obj_get_child(s, 2), LV_EVENT_CLICKED, nullptr);
    CHECK(got == "second");
    ui().register_action("echo", [&](const std::string& arg) { got = "v2:" + arg; });
    lv_obj_send_event(lv_obj_get_child(s, 0), LV_EVENT_CLICKED, nullptr);
    CHECK(got == "v2:hello");
}

TEST_CASE("Project::load registers About, Network and one page per driver")
{
    Runtime rt;
    TempProject tp;
    Project p;
    REQUIRE(p.load(tp.write("project.json", R"json({
        "tags": [ { "name": "x" } ],
        "key_management": { "enabled": false },
        "drivers": [
            { "type": "sim", "items": [ { "tag": "x", "mode": "square", "min": 0, "max": 1, "period_ms": 3600000 } ] },
            { "type": "modbus_tcp", "name": "PLC", "host": "10.0.0.5", "port": 502, "poll_ms": 200, "enabled": false, "map": [] },
            { "type": "sim", "name": "sim2", "items": [] }
        ]
    })json")));
    SystemSettings& sys = system_settings();
    CHECK(sys.page_ids() == std::vector<std::string>{ "about", "network", "time", "display", "driver_sim", "driver_plc", "driver_sim2", "monitor", "device", "deploy", "storage" });
    json arr = json::parse(R"([{"type":"sim"},{"type":"modbus_tcp","name":"PLC"},{"type":"sim"}])");
    CHECK(driver_names(&arr) == std::vector<std::string>{ "sim", "PLC", "sim" });       // (not numbered: --check says two of one name)
    CHECK(driver_names(nullptr).empty());

    // about page values
    CHECK(tags().find("sys.about.project")->get().str == "Tsukuraku");
    CHECK_FALSE(tags().find("sys.about.ip")->get().str.empty());

    // driver page tags mirror the configuration
    REQUIRE(tags().find("sys.driver_plc.host"));
    CHECK(tags().find("sys.driver_plc.host")->get().str == "10.0.0.5");
    CHECK(tags().find("sys.driver_plc.port")->get_number() == doctest::Approx(502));
    CHECK(tags().find("sys.driver_plc.enabled")->get_number() == doctest::Approx(0));
    CHECK(tags().find("sys.driver_sim.enabled")->get_number() == doctest::Approx(1));
    CHECK(tags().find("sys.driver_plc.map") == nullptr);       // arrays are not editable

    // screens are generated alongside the project's own
    REQUIRE(p.build_screens() == 0);                           // no project screens -> fallback label, but...
    CHECK(ui().screen_count() == 12);                           // ...menu + 10 pages exist
    CHECK(ui().show_screen("__system_driver_plc", "none"));

    SUBCASE("applying a driver page writes project.local.json and restarts the drivers") {
        static bool builtins = (drivers().register_builtins(), true);
        (void)builtins;
        CHECK(p.start_drivers() == 2);                         // sim + sim (PLC disabled)

        { TagGuardPass person; tags().find("sys.driver_plc.host")->set_string("192.168.0.9", nullptr); }
        { TagGuardPass person; tags().find("sys.driver_plc.port")->set_number(5020, nullptr); }
        { TagGuardPass person; tags().find("sys.driver_sim.enabled")->set_number(0, nullptr); }
        CHECK(sys.apply("driver_plc") == "");
        CHECK(sys.apply("driver_sim") == "");

        std::ifstream of(tp.dir / "project.local.json");
        json overlay = json::parse(of);
        of.close();
        CHECK(overlay["drivers"]["PLC"]["host"] == "192.168.0.9");
        CHECK(overlay["drivers"]["PLC"]["port"] == 5020.0);
        CHECK(overlay["drivers"]["PLC"]["port"].is_number_integer());   // a whole-number setting is saved as 5020, not 5020.0 (#636)
        CHECK(overlay["drivers"]["PLC"].size() == 2);          // only what differs from project.json is kept
        CHECK(overlay["drivers"]["sim"]["enabled"] == false);
        CHECK(overlay["drivers"].contains("sim2") == false);

        // the merged configuration is what the pages and the drivers now see
        CHECK(jstr(*p.driver_config("PLC"), "host", "") == "192.168.0.9");
        CHECK(tags().find("sys.driver_plc.host")->get().str == "192.168.0.9");
        CHECK(tags().find("sys.driver_plc.status")->get().str == "Applied");

        // a fresh load picks the overlay up and project.json itself is untouched
        Project again;
        REQUIRE(again.load((tp.dir / "project.json").generic_string()));
        CHECK(jstr(*again.driver_config("PLC"), "host", "") == "192.168.0.9");
        CHECK(jbool(*again.driver_config("sim"), "enabled", true) == false);
        std::ifstream rf(tp.dir / "project.json");
        json raw = json::parse(rf);
        CHECK(jstr(raw["drivers"][1], "host", "") == "10.0.0.5");

        // setting everything back to the project's values removes the entries, then the file
        { TagGuardPass person; tags().find("sys.driver_plc.host")->set_string("10.0.0.5", nullptr); }
        { TagGuardPass person; tags().find("sys.driver_plc.port")->set_number(502, nullptr); }
        CHECK(sys.apply("driver_plc") == "");
        {
            std::ifstream of2(tp.dir / "project.local.json");
            json o2 = json::parse(of2);
            CHECK(o2["drivers"].contains("PLC") == false);
            CHECK(o2["drivers"]["sim"]["enabled"] == false);
        }
        { TagGuardPass person; tags().find("sys.driver_sim.enabled")->set_number(1, nullptr); }
        CHECK(sys.apply("driver_sim") == "");
        CHECK_FALSE(std::filesystem::exists(tp.dir / "project.local.json"));
        drivers().stop_all();
    }
    SUBCASE("a broken overlay file is ignored") {
        tp.write("project.local.json", "{ nope");
        Project again;
        REQUIRE(again.load((tp.dir / "project.json").generic_string()));
        CHECK(jstr(*again.driver_config("PLC"), "host", "") == "10.0.0.5");
    }
}

TEST_CASE("System > Date and time: a date and a time typed by hand are checked; the clock in the head opens the page (#181)")
{
    std::string t = "08:30";
    CHECK(clock_entry_ok("2026-12-13", t));
    CHECK(t == "08:30:00");                                      // (the seconds added)
    t = "23:59:59";
    CHECK(clock_entry_ok("2028-02-29", t));                      // (a leap year)
    for(const char* bad_time : { "8:30", "24:00", "08:60", "08:30:60", "08-30", "0830", "08:30 ", "08:3a", "08:30;rm" }) {
        std::string x = bad_time;
        CAPTURE(bad_time);
        CHECK_FALSE(clock_entry_ok("2026-12-13", x));
    }
    for(const char* bad_date : { "2026-02-29", "2026-13-01", "2026-04-31", "1999-12-31", "2100-01-01", "26-12-13", "2026/12/13", "2026-12-1x", "2026-12-13 " }) {
        std::string x = "08:30";
        CAPTURE(bad_date);
        CHECK_FALSE(clock_entry_ok(bad_date, x));
    }

    Runtime rt;
    TempProject tp;
    Project p;
    REQUIRE(p.load(tp.write("project.json", R"json({ "tags": [ { "name": "x" } ], "key_management": { "enabled": false } })json")));
    SystemSettings& sys = system_settings();
    SettingsPage* page = sys.page("time");
    REQUIRE(page);
    CHECK(page->title() == "Date and time");
    bool now = false;
    for(const SettingField& f : page->fields()) now = now || (f.key == "now" && f.type == SettingField::Type::Info && f.value.size() == 16);
    CHECK(now);                                                  // ("2026-12-13 08:30")
#ifdef _WIN32
    CHECK_FALSE(page->has_apply());                              // (the PC's clock is Windows')
#endif
    // the clock in the head of another page opens it; on the page itself it is only the clock
    REQUIRE(p.build_screens() == 0);
    auto clock_click = [](const std::string& screen) {
        REQUIRE(ui().show_screen(screen, "none"));
        // (the clock: the label of the head in its own colour, #9fb3c8)
        std::function<int(lv_obj_t*)> find = [&](lv_obj_t* o) -> int {
            if(lv_obj_check_type(o, &lv_label_class) && lv_color_eq(lv_obj_get_style_text_color(o, LV_PART_MAIN), lv_color_hex(0x9fb3c8)))
                return lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE) ? 1 : 0;
            for(uint32_t i = 0; i < lv_obj_get_child_count(o); i++) if(const int r = find(lv_obj_get_child(o, static_cast<int32_t>(i))); r >= 0) return r;
            return -1;
        };
        const int r = find(lv_screen_active());
        REQUIRE_MESSAGE(r >= 0, "no clock in the head of " << screen);
        return r == 1;
    };
    CHECK(clock_click("__system_network"));
    CHECK_FALSE(clock_click("__system_time"));
}

TEST_CASE("run_command and local_ip_addresses")
{
    int rc = -1;
#ifdef _WIN32
    std::string out = run_command("echo hello", &rc);
#else
    std::string out = run_command("echo hello", &rc);
#endif
    CHECK(rc == 0);
    CHECK(out.find("hello") != std::string::npos);
    run_command("exit 3", &rc);
    CHECK(rc == 3);
    CHECK_FALSE(local_ip_addresses().empty());
}

TEST_CASE("serial ports: listing and names of the other operating system")
{
    for(const SerialPortInfo& p : list_serial_ports()) {         // whatever this machine has: well-formed entries
        CHECK_FALSE(p.device.empty());
        CHECK(p.device.find(' ') == std::string::npos);
        CHECK(serial_name_problem(p.device).empty());            // its own ports are never "of the other system"
    }
#ifdef _WIN32
    CHECK(serial_name_problem("COM4").empty());
    CHECK(serial_name_problem(R"(\\.\COM12)").empty());
    std::string msg = serial_name_problem("/dev/ttyUSB0");
    CHECK(msg.find("is a Linux port name") != std::string::npos);
#else
    CHECK(serial_name_problem("/dev/ttyUSB0").empty());
    CHECK(serial_name_problem("/dev/serial/by-id/usb-FTDI_x-if00-port0").empty());
    std::string msg = serial_name_problem("COM4");
    CHECK(msg.find("is a Windows port name") != std::string::npos);
    CHECK(serial_name_problem("com12").find("Windows") != std::string::npos);
    CHECK(serial_name_problem("COMPUTER").empty());              // not COM<number>
#endif
    CHECK(msg.find("local settings") != std::string::npos);      // says where to set this machine's port
    CHECK(serial_name_problem("").empty());
}

TEST_CASE("driver page: the serial port is picked from a list, the current name stays selectable")
{
    Runtime rt;
    TempProject tp;
    Project p;
    REQUIRE(p.load(tp.write("project.json", R"json({
        "tags": [ { "name": "x" } ], "key_management": { "enabled": false },
        "drivers": [ { "type": "modbus_rtu", "device": "/dev/hml-not-there", "baud": 9600, "enabled": false, "map": [] } ]
    })json")));
    SystemSettings& sys = system_settings();
    REQUIRE(sys.page("driver_modbus_rtu") != nullptr);
    Tag* dev = tags().find("sys.driver_modbus_rtu.device");
    Tag* opts = tags().find("sys.driver_modbus_rtu.device__options");
    REQUIRE(dev);
    REQUIRE(opts);
    CHECK(dev->type() == TagType::Int);                          // a dropdown: the index of the option
    CHECK(dev->get_number() == 0);
    const std::string options = opts->get().str;
    CHECK(options.rfind("/dev/hml-not-there", 0) == 0);          // what is configured comes first when no such port exists
    REQUIRE(tags().find("sys.driver_modbus_rtu.device_ports"));
    CHECK(tags().find("sys.driver_modbus_rtu.baud")->get_number() == doctest::Approx(9600));

    // applying without a change stores nothing (the name still comes from project.json)
    CHECK(sys.apply("driver_modbus_rtu") == "");
    CHECK_FALSE(std::filesystem::exists(tp.dir / "project.local.json"));

    // picking another port (if this machine has one) stores it in the local settings only
    size_t nl = options.find('\n');
    if(nl != std::string::npos) {
        std::string second = options.substr(nl + 1, options.find('\n', nl + 1) - nl - 1);
        { TagGuardPass person; dev->set_number(1, nullptr); }
        CHECK(sys.apply("driver_modbus_rtu") == "");
        std::ifstream f(tp.dir / "project.local.json");
        json overlay = json::parse(f);
        f.close();
        CHECK(overlay["drivers"]["modbus_rtu"]["device"] == second);
        CHECK(overlay["drivers"]["modbus_rtu"].size() == 1);
        CHECK(jstr(*p.driver_config("modbus_rtu"), "device", "") == second);
        // ... and the list now starts with the ports, the selection follows the name
        CHECK(tags().find("sys.driver_modbus_rtu.device__options")->get().str.find("/dev/hml-not-there") == std::string::npos);
    }
    drivers().stop_all();
}

TEST_CASE("driver page: the MQTT user name and password are entered on the device, the password hidden")
{
    Runtime rt;
    TempProject tp;
    Project p;
    REQUIRE(p.load(tp.write("project.json", R"json({
        "tags": [ { "name": "x" } ], "key_management": { "enabled": false },
        "drivers": [ { "type": "mqtt", "host": "127.0.0.1", "port": 1, "tls": false, "enabled": false } ]
    })json")));
    SystemSettings& sys = system_settings();
    SettingsPage* page = sys.page("driver_mqtt");
    REQUIRE(page);
    bool user = false, pass_hidden = false;
    for(const SettingField& f : page->fields()) {
        if(f.key == "username") user = !f.password;
        if(f.key == "password") pass_hidden = f.password;
    }
    CHECK(user);
    CHECK(pass_hidden);                                          // not in project.json, still offered
    // nothing entered: nothing stored
    CHECK(sys.apply("driver_mqtt") == "");
    CHECK_FALSE(std::filesystem::exists(tp.dir / "project.local.json"));
    { TagGuardPass person; tags().find("sys.driver_mqtt.username")->set_string("op", nullptr); }
    { TagGuardPass person; tags().find("sys.driver_mqtt.password")->set_string("pw-123", nullptr); }
    CHECK(sys.apply("driver_mqtt") == "");
    std::ifstream f(tp.dir / "project.local.json");
    json overlay = json::parse(f);
    f.close();
    CHECK(overlay["drivers"]["mqtt"]["username"] == "op");
    CHECK(overlay["drivers"]["mqtt"]["password"] == "pw-123");
    CHECK(jstr(*p.driver_config("mqtt"), "password", "") == "pw-123");
    drivers().stop_all();
}

namespace {
// a driver whose device is a map of words, answered when the test says so
class FakeDeviceDriver final : public Driver {
public:
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    bool device_access() const override { return true; }
    std::string device_help() const override { return "W0 .. W9"; }
    std::map<std::string, std::string> mem;
    std::vector<DeviceRequest> seen;
    int serve()
    {
        int n = 0;
        uint64_t id = 0;
        DeviceRequest q;
        while(device_next(id, q)) {
            seen.push_back(q);
            DeviceResult r;
            if(!mem.count(q.address)) r.error = "no such address";
            else if(q.write) { mem[q.address] = q.value; r.ok = true; }
            else { r.ok = true; for(int i = 0; i < q.count; i++) r.values.push_back(i == 0 ? mem[q.address] : std::to_string(i)); }
            device_done(id, std::move(r));
            n++;
        }
        return n;
    }
};
} // namespace

TEST_CASE("System > Addresses: an address without a tag is read while the page is shown, and written")
{
    CHECK_FALSE(has_device_driver(nullptr));
    json arr = json::parse(R"([{"type":"sim"},{"type":"mqtt"}])");
    CHECK_FALSE(has_device_driver(&arr));
    arr = json::parse(R"([{"type":"sim"},{"type":"modbus_rtu","enabled":false}])");
    CHECK(has_device_driver(&arr));
    arr = json::parse(R"([{"type":"fins"}])");
    CHECK(has_device_driver(&arr));
    arr = json::parse(R"([{"type":"s7"}])");
    CHECK(has_device_driver(&arr));
    arr = json::parse(R"([{"type":"enip"}])");
    CHECK(has_device_driver(&arr));
    arr = json::parse(R"([{"type":"ethernet_ip"}])");
    CHECK(has_device_driver(&arr));

    Runtime rt;
    auto owned = std::make_unique<FakeDeviceDriver>();
    FakeDeviceDriver* drv = owned.get();
    drv->set_name("PLC");
    drv->mem = { { "W1", "11" }, { "W2", "22" } };
    drivers().add(std::move(owned));
    SystemSettings& sys = system_settings();
    sys.add_page(make_device_page());
    sys.create_tags();
    for(const json& scr : sys.screens(800, 480)) REQUIRE(ui().build_screen(scr, ""));
    auto text = [](const char* key) { return tags().find(std::string("sys.device.") + key)->get().format(); };
    auto on = [](const char* key) { return tags().find(std::string("sys.device.") + key)->get_number() != 0; };
    auto type = [](const char* key, const char* value) { TagGuardPass person; tags().find(std::string("sys.device.") + key)->set_string(value, nullptr); };
    auto turn = [&](int polls = 4) { for(int i = 0; i < polls; i++) { sys.poll(); drv->serve(); rt.advance(20); } };

    CHECK(on("has_driver"));
    CHECK(text("driver__options") == "PLC");
    CHECK(text("help") == "W0 .. W9");
    CHECK(text("type__options").find("int16") == 0);

    // not on the screen: nothing is asked
    type("address", "W1");
    turn();
    CHECK(drv->seen.empty());

    // on the screen: read again and again
    REQUIRE(ui().show_screen(SystemSettings::page_screen("device"), "none"));
    turn();
    REQUIRE(!drv->seen.empty());
    CHECK(drv->seen[0].address == "W1");
    CHECK(drv->seen[0].type == "int16");
    CHECK(drv->seen[0].count == 1);
    CHECK_FALSE(drv->seen[0].write);
    CHECK(text("values") == "11");
    CHECK_FALSE(on("has_error"));
    drv->mem["W1"] = "12";                                     // the device changes: the page follows
    turn();
    CHECK(text("values") == "12");
    const size_t asked = drv->seen.size();
    CHECK(asked >= 2);

    // another address: what was shown goes, the PLC's refusal is shown
    type("address", "W7");
    sys.command("device", "read");
    CHECK(text("values") == "");
    turn();
    CHECK(text("values") == "");
    CHECK(on("has_error"));
    CHECK(text("error") == "no such address");

    // several values
    type("address", "W2");
    { TagGuardPass person; tags().find("sys.device.count")->set_number(1, nullptr); }    // "8"
    sys.command("device", "read");
    turn();
    CHECK(drv->seen.back().count == 8);
    CHECK(text("values").find("+0:   22\n+1:   1\n") == 0);
    CHECK_FALSE(on("has_error"));

    // a write: sent once, told, recorded, and the new value is read
    sys.command("device", "write");
    CHECK(text("status") == "Type a value first.");
    type("value", "99");
    sys.command("device", "write");
    CHECK(text("status") == "Writing ...");
    turn();
    CHECK(drv->mem["W2"] == "99");
    CHECK(text("status") == "PLC: W2 = 99 written");
    CHECK(text("values").find("+0:   99") == 0);
    int writes = 0;
    for(const DeviceRequest& q : drv->seen) if(q.write) { writes++; CHECK(q.address == "W2"); CHECK(q.value == "99"); }
    CHECK(writes == 1);

    // a write the device refuses
    type("address", "W7");
    sys.command("device", "write");
    turn();
    CHECK(text("status") == "Not written: no such address");

    // away from the page: quiet again
    REQUIRE(ui().show_screen(SystemSettings::page_screen("monitor").empty() ? "__system" : "__system", "none"));
    turn();
    const size_t n = drv->seen.size();
    turn(6);
    CHECK(drv->seen.size() == n);

    ui().unload_all();
    drivers().stop_all();
}

TEST_CASE("System > Addresses: no driver that reads addresses")
{
    Runtime rt;
    SystemSettings& sys = system_settings();
    sys.add_page(make_device_page());
    sys.create_tags();
    auto text = [](const char* key) { return tags().find(std::string("sys.device.") + key)->get().format(); };
    CHECK(tags().find("sys.device.has_driver")->get_number() == 0);
    CHECK(text("driver__options") == "(none)");
    CHECK(text("help").find("No driver") == 0);
    sys.command("device", "write");
    CHECK(text("status") == "There is no driver to write with.");
}

TEST_CASE("device access: words as text and back")
{
    CHECK(device_type_words("int16") == 1);
    CHECK(device_type_words("hex") == 1);
    CHECK(device_type_words("float") == 2);
    CHECK(device_type_words("double") == 0);
    uint16_t w[2] = { 0xFFFE, 0x0001 };
    CHECK(device_format("int16", w) == "-2");
    CHECK(device_format("uint16", w) == "65534");
    CHECK(device_format("hex", w) == "FFFE");
    CHECK(device_format("int32", w) == "131070");
    w[1] = 0xFFFF;
    CHECK(device_format("int32", w) == "-2");
    CHECK(device_format("uint32", w) == "4294967294");
    w[0] = 0x0000; w[1] = 0x3FC0;
    CHECK(device_format("float", w) == "1.5");

    std::string err;
    REQUIRE(device_parse("int16", " -32768 ", w));
    CHECK(w[0] == 0x8000);
    CHECK_FALSE(device_parse("int16", "32768", w, &err));
    CHECK(err.find("-32768 .. 32767") != std::string::npos);
    CHECK_FALSE(device_parse("uint16", "-1", w));
    REQUIRE(device_parse("uint32", "4294967295", w));
    CHECK(w[0] == 0xFFFF);
    CHECK(w[1] == 0xFFFF);
    CHECK_FALSE(device_parse("uint32", "4294967296", w));
    REQUIRE(device_parse("int32", "-2", w));
    CHECK(w[0] == 0xFFFE);
    CHECK(w[1] == 0xFFFF);
    REQUIRE(device_parse("hex", "0x1a2B", w));
    CHECK(w[0] == 0x1A2B);
    CHECK_FALSE(device_parse("hex", "10000", w));
    CHECK_FALSE(device_parse("hex", "xyz", w));
    REQUIRE(device_parse("float", "1.5", w));
    CHECK(w[1] == 0x3FC0);
    CHECK_FALSE(device_parse("float", "1e99", w));
    CHECK_FALSE(device_parse("float", "nan", w));
    CHECK_FALSE(device_parse("int16", "", w));
    CHECK_FALSE(device_parse("int16", "12x", w));
    CHECK_FALSE(device_parse("int16", "1.5", w));
    CHECK_FALSE(device_parse("word", "1", w, &err));
    CHECK(err.find("unknown type") != std::string::npos);

    bool on = false;
    CHECK(device_parse_bit("1", on));
    CHECK(on);
    CHECK(device_parse_bit(" OFF ", on));
    CHECK_FALSE(on);
    CHECK(device_parse_bit("True", on));
    CHECK_FALSE(device_parse_bit("2", on));
    CHECK_FALSE(device_parse_bit("", on));
}

TEST_CASE("System > Tags: lists the tags, filters, pages, writes a value")
{
    Runtime rt;
    for(int i = 1; i <= 10; i++) rt.tag(vformat("t%02d", i), TagType::Int, i);
    rt.tag("flag", TagType::Bool);
    rt.tag("limited", TagType::Int, 5, 0, 100);
    rt.tag("text", std::string("abc"));
    rt.tag("sys.test.value", TagType::Int, 3);            // (one of the runtime's own)
    rt.tag("sys.health.cpu", TagType::Int, 5);            // (one the runtime reports)
    SystemSettings& sys = system_settings();
    sys.add_page(make_monitor_page());
    sys.create_tags();
    auto text = [](const char* key) { return tags().find(std::string("sys.monitor.") + key)->get().format(); };
    auto type = [](const char* key, const char* value) { TagGuardPass person; tags().find(std::string("sys.monitor.") + key)->set_string(value, nullptr); };

    // the tags of the project, eight at a time, not the runtime's own
    CHECK(text("range") == "1 - 8 / 13");
    CHECK(text("r1") == "t01");
    CHECK(text("v1") == "1");
    CHECK(text("r8") == "t08");
    CHECK(tags().find("sys.monitor.selected")->get_number() == 0);
    sys.command("monitor", "next");
    CHECK(text("range") == "9 - 13 / 13");
    CHECK(text("r1") == "t09");
    CHECK(text("r5") == "text");
    CHECK(text("v5") == "abc");
    CHECK(tags().find("sys.monitor.r6_used")->get_number() == 0);
    sys.command("monitor", "next");                       // no further page
    CHECK(text("r1") == "t09");
    sys.command("monitor", "prev");
    CHECK(text("r1") == "t01");

    // a filter (any case); "sys." shows the runtime's tags
    type("filter", "LIM");
    sys.command("monitor", "find");
    CHECK(text("range") == "1 - 1 / 1");
    CHECK(text("r1") == "limited");
    type("filter", "sys.");
    sys.command("monitor", "find");
    CHECK(text("r1").rfind("sys.", 0) == 0);
    CHECK(text("r1").rfind("sys.monitor.", 0) != 0);      // (not the page's own tags)

    // pick a tag, write a value: the limits of the tag hold
    type("filter", "lim");
    sys.command("monitor", "find");
    sys.command("monitor", "select", "1");
    CHECK(tags().find("sys.monitor.selected")->get_number() == 1);
    CHECK(text("sel_name") == "limited  (int)");
    CHECK(text("sel_value") == "5");
    CHECK(text("value") == "5");
    type("value", "42");
    sys.command("monitor", "write");
    CHECK(tags().find("limited")->get_number() == 42);
    CHECK(text("status") == "limited = 42");
    CHECK(text("sel_value") == "42");
    type("value", "500");
    sys.command("monitor", "write");
    CHECK(tags().find("limited")->get_number() == 42);    // outside the limits: not written (it was written as 100 - review 4, SAF17)
    CHECK(text("status").find("Not written: 500 is outside") != std::string::npos);
    type("value", "abc");                                 // not a number: nothing is written
    sys.command("monitor", "write");
    CHECK(tags().find("limited")->get_number() == 42);
    CHECK(text("status").find("not a value") != std::string::npos);
    CHECK(text("value") == "abc");                        // what was typed stays

    // a bool and a text
    type("filter", "flag");
    sys.command("monitor", "find");
    sys.command("monitor", "select", "1");
    type("value", "true");
    sys.command("monitor", "write");
    CHECK(tags().find("flag")->get_number() == 1);
    // the form follows the type: a bool has two buttons that write at once
    auto on = [](const char* key) { return tags().find(std::string("sys.monitor.") + key)->get_number() != 0; };
    CHECK(on("sel_bool"));
    CHECK_FALSE(on("sel_number"));
    CHECK_FALSE(on("sel_text"));
    CHECK_FALSE(on("sel_typed"));
    sys.command("monitor", "set", "false");
    CHECK(tags().find("flag")->get_number() == 0);
    CHECK(text("status") == "flag = false");
    CHECK(text("sel_value") == "false");
    sys.command("monitor", "set", "true");
    CHECK(tags().find("flag")->get_number() == 1);
    // a number is typed on the number pad, a text on the keyboard
    type("filter", "lim");
    sys.command("monitor", "find");
    sys.command("monitor", "select", "1");
    CHECK(on("sel_number"));
    CHECK(on("sel_typed"));
    CHECK_FALSE(on("sel_bool"));
    CHECK_FALSE(on("sel_text"));
    // the filter is emptied with one button
    CHECK(on("filtered"));
    sys.command("monitor", "clear");
    CHECK_FALSE(on("filtered"));
    CHECK(text("filter") == "");
    CHECK(text("range") == "1 - 8 / 13");
    type("filter", "text");
    sys.command("monitor", "find");
    sys.command("monitor", "select", "1");
    CHECK(on("sel_text"));
    CHECK(on("sel_typed"));
    type("value", "hello world");
    sys.command("monitor", "write");
    CHECK(tags().find("text")->get().str == "hello world");

    // the tags the runtime reports are shown but not written here; its other "sys." tags (settings such as sys.lang)
    // are written as from a screen - one rule, write_tag.hpp (#452)
    type("filter", "sys.health");
    sys.command("monitor", "find");
    sys.command("monitor", "select", "1");
    CHECK(text("sel_value") == "5");
    type("value", "9");
    sys.command("monitor", "write");
    CHECK(text("status").find("not written here") != std::string::npos);
    CHECK(tags().find("sys.health.cpu")->get_number() == 5);
    type("filter", "sys.test");
    sys.command("monitor", "find");
    sys.command("monitor", "select", "1");
    CHECK(text("sel_value") == "3");
    type("value", "9");
    sys.command("monitor", "write");
    CHECK(text("status") == "sys.test.value = 9");
    CHECK(tags().find("sys.test.value")->get_number() == 9);
    sys.command("monitor", "close");
    CHECK(tags().find("sys.monitor.selected")->get_number() == 0);

    // the page builds as a screen and follows the tags while it is shown
    for(const json& scr : sys.screens(800, 480)) REQUIRE(ui().build_screen(scr, ""));
    type("filter", "t01");
    sys.command("monitor", "find");
    REQUIRE(ui().show_screen("__system_monitor", "none"));
    rt.advance(100);
    tags().find("t01")->set_number(77, nullptr);
    for(int i = 0; i < 6; i++) sys.poll();
    CHECK(text("v1") == "77");
    ui().unload_all();
}

TEST_CASE("system menu: a real project at 480x320 - the pages in groups, one at a time, and no group that has to scroll")
{
    Runtime rt;
    Project p;
    REQUIRE(p.load((hmltest::source_dir() / "projects" / "lcd35" / "project.json").generic_string()));
    SystemSettings& sys = system_settings();
    REQUIRE(sys.page_count() >= 8);
    const int w = p.info().width, h = p.info().height;
    REQUIRE(w == 480);
    json menu_def;
    for(const json& s : sys.screens(w, h)) if(jstr(s, "name", "") == "__system") menu_def = s;
    REQUIRE(menu_def.is_object());
    menu_def["level"] = 0;                                        // (the login is not what is looked at here)
    lv_obj_t* menu = ui().build_screen(menu_def, "");
    REQUIRE(menu);
    REQUIRE(ui().show_screen("__system", "none"));
    rt.advance(100);
    lv_obj_update_layout(menu);

    lv_obj_t* tabs = lv_obj_get_child(menu, 1);
    const uint32_t groups = lv_obj_get_child_count(tabs);
    REQUIRE(groups >= 3);
    REQUIRE(lv_obj_get_child_count(menu) == 3 + groups);
    lv_obj_t* marks = lv_obj_get_child(menu, 2);                  // the line under the tabs: one piece per tab
    REQUIRE(lv_obj_get_child_count(marks) == groups);
    uint32_t tiles = 0;
    for(uint32_t g = 0; g < groups; g++) {
        // pressing a tab shows its group and hides the others
        lv_obj_t* tab = lv_obj_get_child(tabs, static_cast<int32_t>(g));
        lv_obj_add_state(tab, LV_STATE_CHECKED);                  // (what a press does to a checkable button)
        lv_obj_send_event(tab, LV_EVENT_VALUE_CHANGED, nullptr);
        rt.advance(100);
        lv_obj_update_layout(menu);
        for(uint32_t k = 0; k < groups; k++) CHECK(lv_obj_has_flag(lv_obj_get_child(menu, static_cast<int32_t>(3 + k)), LV_OBJ_FLAG_HIDDEN) == (k != g));
        // the tab that is chosen is told by the line under it, in another colour than under the others
        {
            const lv_color_t mine = lv_obj_get_style_bg_color(lv_obj_get_child(marks, static_cast<int32_t>(g)), LV_PART_MAIN);
            for(uint32_t k = 0; k < groups; k++)
                if(k != g) CHECK_FALSE(lv_color_eq(mine, lv_obj_get_style_bg_color(lv_obj_get_child(marks, static_cast<int32_t>(k)), LV_PART_MAIN)));
        }
        lv_obj_t* list = lv_obj_get_child(menu, static_cast<int32_t>(3 + g));
        const uint32_t n = lv_obj_get_child_count(list);
        tiles += n;
        REQUIRE(n >= 1);
        // up to six pages fit without scrolling: there is nothing to scroll, so nothing to hit by scrolling
        if(n <= 6) CHECK_MESSAGE(lv_obj_get_scroll_bottom(list) <= 0, "group " << g << " with " << n << " pages");
        // every tile leaves the strip at the right edge free
        for(uint32_t i = 0; i < n; i++) CHECK(lv_obj_get_x2(lv_obj_get_child(list, static_cast<int32_t>(i))) + 20 <= lv_obj_get_width(list));
    }
    CHECK(tiles == sys.page_count());                             // every page is in exactly one group

    ui().unload_all();
    p.stop_logs();
    p.unload();
}

// What scrolls must not act: on every page of a real project, the list between the bars holds
// no button that changes something. What acts is in the bar at the top (Apply), in the bar at
// the bottom, or in a question that is shown over the page.
TEST_CASE("system pages: nothing in a list that scrolls changes anything by one press")
{
    Runtime rt;
    Project p;
    REQUIRE(p.load((hmltest::source_dir() / "projects" / "demo" / "project.json").generic_string()));
    SystemSettings& sys = system_settings();
    // (the demo has no "remote": the pages a project can have are all looked at where they exist)
    const std::set<std::string> harmless{ "refresh", "close", "clear", "prev", "next", "find", "read" };
    std::function<void(const json&, const std::string&, std::vector<std::string>&)> buttons = [&](const json& w, const std::string& page, std::vector<std::string>& out) {
        if(w.is_array()) { for(const json& c : w) buttons(c, page, out); return; }
        if(!w.is_object()) return;
        if(jstr(w, "type", "") == "button" && !jbool(w, "checkable", false)) {
            std::string cmd = "?";
            if(const json* oc = jget(w, "on_click"); oc && oc->is_object()) {
                cmd = jstr(*oc, "arg", "?");
                if(cmd.rfind(page + ":", 0) == 0) cmd = cmd.substr(page.size() + 1);
            }
            out.push_back(cmd.substr(0, cmd.find(':')));
        }
        if(w.contains("children")) buttons(w["children"], page, out);
    };
    int pages = 0, with_bar = 0, with_question = 0;
    for(const json& s : sys.screens(480, 320)) {
        const std::string name = jstr(s, "name", "");
        if(name.rfind("__system_", 0) != 0) continue;
        const std::string page = name.substr(9);
        pages++;
        const json& kids = s["children"];
        REQUIRE(kids.size() >= 3);                                // header, list, ..., keyboard
        std::vector<std::string> in_list;
        buttons(kids[1], page, in_list);
        // a page with a form at the top of its list: what its rows do is what it says picks a row (the list goes back to its top then)
        if(page == "users" || page == "monitor" || page == "schedule") {
            int picks = 0;
            std::function<void(const json&)> rows = [&](const json& w) {
                if(w.is_array()) { for(const json& c : w) rows(c); return; }
                if(!w.is_object()) return;
                if(const json* oc = jget(w, "on_click"); oc && oc->is_object() && jstr(w, "type", "") == "panel") {
                    std::string cmd = jstr(*oc, "arg", "");
                    if(cmd.rfind(page + ":", 0) == 0) cmd = cmd.substr(page.size() + 1);
                    if(sys.page(page)->picks_row(cmd.substr(0, cmd.find(':')))) picks++;
                }
                if(w.contains("children")) rows(w["children"]);
            };
            rows(kids[1]);
            CHECK_MESSAGE(picks > 0, "page '" << page << "': no row of the list picks a row");
        }
        for(const std::string& cmd : in_list) CHECK_MESSAGE(harmless.count(cmd) == 1, "page '" << page << "': a button for '" << cmd << "' is in the list that scrolls");
        // the bar at the bottom and the questions are beside the list, not in it
        const SettingsPage* sp = sys.page(page);
        REQUIRE(sp);
        const size_t expect = 2 + (sp->actions().empty() ? 0 : 1) + 1 + 2 * sp->dialogs().size() + 1;   // (the message of the page; a question: what dims the page, and its frame)
        CHECK_MESSAGE(kids.size() == expect, "page '" << page << "'");
        with_bar += sp->actions().empty() ? 0 : 1;
        with_question += sp->dialogs().empty() ? 0 : 1;
        for(const PageDialog& d : sp->dialogs()) {                // every question has its tags
            CHECK_MESSAGE(tags().find(SystemSettings::tag_name(page, d.visible)) != nullptr, page << "." << d.visible);
            CHECK_MESSAGE(tags().find(SystemSettings::tag_name(page, d.text)) != nullptr, page << "." << d.text);
        }
        for(const PageAction& a : sp->actions()) {                // and what a button of the bar is bound to exists
            auto full = [&](const std::string& key) { return key.find('.') != std::string::npos ? key : SystemSettings::tag_name(page, key); };
            if(!a.visible.empty()) CHECK_MESSAGE(tags().find(full(a.visible)) != nullptr, page << ": " << a.visible);
            if(!a.enabled.empty()) CHECK_MESSAGE(tags().find(full(a.enabled)) != nullptr, page << ": " << a.enabled);
        }
    }
    CHECK(pages == static_cast<int>(sys.page_count()));
    CHECK(pages >= 12);
    CHECK(with_bar >= 5);                                         // Deploy, Storage, Tags, Device, Schedule ...
    CHECK(with_question >= 2);                                    // Deploy, Storage

    ui().unload_all();
    p.stop_logs();
    p.unload();
}

TEST_CASE("system screens: on a wide display the content is a column in the middle; on a small one it uses the whole width")
{
    Runtime rt;
    Project p;
    REQUIRE(p.load((hmltest::source_dir() / "projects" / "demo" / "project.json").generic_string()));
    SystemSettings& sys = system_settings();
    // (the lists: on the menu the group panels from the fourth child on, on a page the second child)
    auto lists = [&](int w, int h) {
        std::vector<std::pair<int, int>> out;                    // x, width
        for(const json& s : sys.screens(w, h)) {
            const json& kids = s["children"];
            if(jstr(s, "name", "") == "__system") { for(size_t i = 3; i < kids.size(); i++) out.push_back({ static_cast<int>(jnum(kids[i], "x", -1)), static_cast<int>(jnum(kids[i], "w", -1)) }); }
            else out.push_back({ static_cast<int>(jnum(kids[1], "x", -1)), static_cast<int>(jnum(kids[1], "w", -1)) });
        }
        return out;
    };
    for(const auto& size : { std::pair<int, int>{ 480, 320 }, { 800, 480 } }) {
        const auto ls = lists(size.first, size.second);
        REQUIRE(ls.size() > 10);
        for(const auto& l : ls) {
            CHECK(l.first <= 12);                                 // a margin, nothing more
            CHECK(l.first + l.second + l.first == size.first);
        }
    }
    for(const auto& size : { std::pair<int, int>{ 1024, 600 }, { 1280, 800 }, { 1920, 1080 } }) {
        const auto ls = lists(size.first, size.second);
        for(const auto& l : ls) {
            CHECK(l.first + l.second + l.first == size.first);    // in the middle
            CHECK(l.second <= 1040);                              // and not wider than a column that can be read
            CHECK(l.second >= 800);
            CHECK(l.first > 50);
        }
    }
    ui().unload_all();
    p.stop_logs();
    p.unload();
}

TEST_CASE("System: the status line is a warning only when something went wrong")
{
    Runtime rt;
    Project p;
    REQUIRE(p.load((hmltest::source_dir() / "projects" / "demo" / "project.json").generic_string()));
    SystemSettings& sys = system_settings();
    auto warn = [&](const std::string& page) { Tag* t = tags().find("sys." + page + ".status_warn"); return t && t->get().truthy(); };
    auto say = [&](const std::string& page, const std::string& text) {
        Tag* t = tags().find("sys." + page + ".status");
        REQUIRE(t);
        { TagGuardPass page_writes; t->set_string(text, nullptr); }      // (the page says it: in a command, in poll)
        sys.poll();
    };
    REQUIRE(users().login("admin", "0000") == Users::LoginResult::Ok);
    say("storage", "Installed. Restarting ...");
    CHECK_FALSE(warn("storage"));
    say("storage", "There is no project file (.hmlproj) at this location.");
    CHECK(warn("storage"));
    say("storage", "Backup written to /media/usb/demo.hmlproj");
    CHECK_FALSE(warn("storage"));
    say("storage", "Backup failed: the disk is full");
    CHECK(warn("storage"));
    // what a page says that is not known as good news is a warning: nothing that went wrong is shown green
    for(const char* bad : { "PIN: 4 to 8 digits", "a new user needs a PIN (4 to 8 digits)", "Pick a tag first.", "\"abc\" is not a value for a tag of type int.",
                            "The time is HH:MM.", "Changed, but it could not be saved: disk full", "speed_sp = 100  (kept inside the limits of the tag)", "some new message nobody has listed" }) {
        say("storage", bad);
        CHECK_MESSAGE(warn("storage"), bad);
    }
    for(const char* good : { "Saved: start  07:30", "'op' changed.", "'op' added.", "'op' deleted.", "temp = 21.5", "You can take the USB memory out now.",
                             "Writing the backup ... Do not take the USB memory out.", "Applied" }) {
        say("storage", good);
        CHECK_MESSAGE(!warn("storage"), good);
    }
    CHECK(tags().find("sys.storage.status_on")->get().truthy());     // (the strip over the bar at the bottom is shown)
    sys.command("storage", "status_dismiss");                        // a touch on it
    CHECK_FALSE(tags().find("sys.storage.status_on")->get().truthy());
    CHECK(tags().find("sys.storage.status")->get().str.empty());
    say("storage", "");
    CHECK_FALSE(warn("storage"));
    // Apply: what the page answers decides
    CHECK(sys.apply("display").empty());
    CHECK_FALSE(warn("display"));
    { TagGuardPass person; tags().find("sys.display.after_s")->set_number(-5, nullptr); }
    CHECK_FALSE(sys.apply("display").empty());
    CHECK(warn("display"));

    ui().unload_all();
    p.stop_logs();
    p.unload();
}

TEST_CASE("System: with a light theme no dark background and no white text on it is left")
{
    Runtime rt;
    Project p;
    REQUIRE(p.load((hmltest::source_dir() / "projects" / "demo" / "project.json").generic_string()));
    SystemSettings& sys = system_settings();
    // every colour of a screen, with what it is used for
    std::function<void(const json&, std::set<std::string>&, std::set<std::string>&)> colours = [&](const json& w, std::set<std::string>& back, std::set<std::string>& text) {
        if(w.is_array()) { for(const json& c : w) colours(c, back, text); return; }
        if(!w.is_object()) return;
        if(w.contains("style") && w["style"].is_object()) {
            if(const json* c = jget(w["style"], "bg_color"); c && c->is_string()) back.insert(c->get<std::string>());
            if(jstr(w, "type", "") == "label")
                if(const json* c = jget(w["style"], "text_color"); c && c->is_string()) text.insert(c->get<std::string>());
        }
        if(w.contains("children")) colours(w["children"], back, text);
    };
    auto dark = [](const std::string& c) {                       // (the sum of the three parts, 0 .. 765)
        if(c.size() != 7 || c[0] != '#') return false;
        const long v = std::strtol(c.c_str() + 1, nullptr, 16);
        const long r = (v >> 16) & 255, g = (v >> 8) & 255, b = v & 255;
        return r < 110 && g < 110 && b < 130;                     // (dark and without a colour: not the red of Delete)
    };
    std::set<std::string> back, text;
    sys.set_light(false);
    for(const json& s : sys.screens(800, 480)) colours(s, back, text);
    CHECK(std::any_of(back.begin(), back.end(), dark));          // (as written: dark)
    back.clear(); text.clear();
    sys.set_light(true);
    for(const json& s : sys.screens(800, 480)) colours(s, back, text);
    std::string left;
    for(const std::string& c : back) if(dark(c) && c != "#000000") left += " " + c;          // (black: the scrim behind a question)
    CHECK_MESSAGE(left.empty(), "dark backgrounds left:" << left);
    CHECK(text.count("#ffffff") == 0);                           // (white text of a label would be on a light background)
    sys.set_light(false);

    ui().unload_all();
    p.stop_logs();
    p.unload();
}

TEST_CASE("a command of a page keeps what was typed and not applied, and says so")
{
    // (a test mail pressed after a switch was moved threw the change away without a word, and ran with the old settings)
    Runtime rt;
    SystemSettings& sys = system_settings();
    sys.add_page(std::make_unique<FakePage>());
    sys.create_tags();
    sys.refresh("fake");
    { TagGuardPass person; tags().find("sys.fake.name")->set_string("Bob", nullptr); }         // typed, not applied
    sys.command("fake", "anything");
    CHECK(tags().find("sys.fake.name")->get().str == "Bob");
    // (in the language of the system screens: an earlier test may have left another one)
    CHECK(tags().find("sys.fake.status")->get().str == sys_text("Your changes are not applied yet: press Apply first (this used the settings as they were)."));
    CHECK(tags().find("sys.fake.status_warn")->get_number() == 1);
    // nothing typed: no such note
    sys.apply("fake");
    sys.command("fake", "anything");
    CHECK(tags().find("sys.fake.status")->get().str.find(sys_text("Your changes are not applied yet: press Apply first (this used the settings as they were).")) == std::string::npos);
}

TEST_CASE("network: a static address is checked before it is applied")
{
    // (a typing mistake made the device unreachable at once: only "not empty" was checked)
    CHECK(network_problem("192.168.0.8/24", "192.168.0.1", "192.168.0.1, 8.8.8.8") == "");
    CHECK(network_problem("192.168.0.8/24", "", "") == "");
    CHECK(network_problem("192.168.0.256/24", "", "") != "");
    CHECK(network_problem("192.168.0.8", "", "") != "");               // (the page adds /24 before; here: no prefix)
    CHECK(network_problem("192.168.0.8/33", "", "") != "");
    CHECK(network_problem("192.168.0.0/24", "", "") != "");             // the network itself
    CHECK(network_problem("192.168.0.255/24", "", "") != "");           // broadcast
    CHECK(network_problem("192.168.0.8/24", "192.168.1.1", "") != "");  // the gateway elsewhere
    CHECK(network_problem("192.168.0.8/24", "192.168.0.8", "") != "");
    CHECK(network_problem("192.168.0.8/24", "192.168.0.1", "dns.example") != "");
    CHECK(network_problem("10.1.2.3/8", "10.0.0.1", "") == "");
}

TEST_CASE("network: Apply asks root's helper with exactly five values, not sudo for nmcli itself (review 4)")
{
    // (the sudoers rule on nmcli, "... ipv4.dns *", let any further setting follow: the helper tools/rpi/hml-net takes the
    // name, the method, the address, the gateway and the DNS servers - tests/rpi_hml_net.sh is its own test)
    const NetworkCommands s = network_commands("Wired connection 1", true, "192.168.0.8/24", "192.168.0.1", "192.168.0.1, 8.8.8.8");
    CHECK(s.helper == "sudo -n /usr/local/sbin/hml-net \"Wired connection 1\" manual \"192.168.0.8/24\" \"192.168.0.1\" \"192.168.0.1, 8.8.8.8\"");
    CHECK(s.modify == "nmcli connection modify \"Wired connection 1\" ipv4.method manual ipv4.addresses \"192.168.0.8/24\" ipv4.gateway \"192.168.0.1\" "
                      "ipv4.dns \"192.168.0.1, 8.8.8.8\"");
    CHECK(s.up == "nmcli connection up \"Wired connection 1\"");
    // DHCP: the values of the fields are not sent
    const NetworkCommands d = network_commands("eth0", false, "192.168.0.8/24", "192.168.0.1", "192.168.0.1");
    CHECK(d.helper == "sudo -n /usr/local/sbin/hml-net \"eth0\" auto \"\" \"\" \"\"");
    CHECK(d.modify == "nmcli connection modify \"eth0\" ipv4.method auto ipv4.addresses \"\" ipv4.gateway \"\" ipv4.dns \"\"");
}

TEST_SUITE("usability") {

TEST_CASE("driver page: the settings have names, not the keys of project.json - in every language (review 3 U8)")
{
    Runtime rt;
    TempProject tp;
    Project p;
    REQUIRE(p.load(tp.write("project.json", R"json({
        "tags": [ { "name": "x" } ], "key_management": { "enabled": false },
        "drivers": [ { "type": "modbus", "name": "plc", "host": "10.0.0.9", "port": 502, "poll_ms": 200, "timeout_ms": 500, "unit_id": 1,
                       "keepalive_s": 30, "enabled": false, "map": [] } ]
    })json")));
    SettingsPage* page = system_settings().page("driver_plc");
    REQUIRE(page != nullptr);
    std::map<std::string, std::string> label;
    for(const SettingField& f : page->fields()) label[f.key] = f.label;
    CHECK(label["host"] == "Host");
    CHECK(label["poll_ms"] == "Poll interval (ms)");
    CHECK(label["unit_id"] == "Unit ID");
    CHECK(label["keepalive_s"] == "Keep alive (s)");
    for(const auto& [key, text] : label) { CAPTURE(key); CHECK(text != key); }
    CHECK(driver_field_label("some_new_key_ms") == "Some new key (ms)");   // (a key nobody named yet: still words)
    // every name of the list has its translation
    std::string missing;
    for(const char* lang : { "ja", "de", "zh" })
        for(const std::string& t : driver_field_labels()) if(!sys_text_known(t, lang)) missing += std::string(" [") + lang + "] " + t;
    CHECK_MESSAGE(missing.empty(), "no translation for:" << missing);
}

TEST_CASE("system pages at 480x320: the rows of the keyboard are 48 px high (review 3 U16)")
{
    Runtime rt;
    TempProject tp;
    Project p;
    REQUIRE(p.load(tp.write("project.json", R"json({ "tags": [ { "name": "x" } ], "key_management": { "enabled": false } })json")));
    bool seen = false;
    for(const json& scr : system_settings().screens(480, 320)) {
        if(jstr(scr, "name", "") != SystemSettings::page_screen("display")) continue;
        lv_obj_t* s = ui().build_screen(scr, "");
        REQUIRE(s != nullptr);
        lv_obj_t* kb = nullptr;
        for(uint32_t i = 0; i < lv_obj_get_child_count(s); i++)
            if(lv_obj_check_type(lv_obj_get_child(s, static_cast<int32_t>(i)), &lv_keyboard_class)) kb = lv_obj_get_child(s, static_cast<int32_t>(i));
        REQUIRE(kb != nullptr);
        lv_obj_update_layout(s);
        const int32_t row = (lv_obj_get_content_height(kb) - 3 * lv_obj_get_style_pad_row(kb, LV_PART_MAIN)) / 4;
        CAPTURE(row);
        CHECK(row >= 48);
        CHECK(lv_obj_get_height(kb) <= 320 * 2 / 3);         // (the header and the field stay above it)
        seen = true;
    }
    CHECK(seen);
    ui().unload_all();
}

TEST_CASE("system pages: a press beside the open keyboard closes it, discards what was typed and does nothing else - as on the screens of a project (#385)")
{
    struct Finger {
        lv_indev_t* indev = lv_indev_create();
        lv_point_t  point{ 0, 0 };
        bool        pressed = false;
        static void read(lv_indev_t* i, lv_indev_data_t* d)
        {
            auto* self = static_cast<Finger*>(lv_indev_get_user_data(i));
            d->point = self->point;
            d->state = self->pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        }
        Finger() { lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER); lv_indev_set_read_cb(indev, &Finger::read); lv_indev_set_user_data(indev, this); }
        ~Finger() { lv_indev_delete(indev); }
    };
    struct Display {
        Display() { lv_display_set_resolution(hmltest::Lvgl::get().disp, 480, 320); }
        ~Display() { lv_display_set_resolution(hmltest::Lvgl::get().disp, 320, 240); }
    };
    Runtime rt;
    Display display;
    TempProject tp;
    Project p;
    REQUIRE(p.load(tp.write("project.json", R"json({ "tags": [ { "name": "x" } ], "key_management": { "enabled": false } })json")));
    std::function<void(lv_obj_t*, std::vector<lv_obj_t*>&)> fields = [&](lv_obj_t* o, std::vector<lv_obj_t*>& out) {
        if(lv_obj_check_type(o, &lv_textarea_class) && lv_obj_is_clickable(o) && lv_obj_is_visible(o)) out.push_back(o);
        for(uint32_t i = 0; i < lv_obj_get_child_count(o); i++) fields(lv_obj_get_child(o, static_cast<int32_t>(i)), out);
    };
    Finger finger;
    int pages = 0;
    for(const json& scr : system_settings().screens(480, 320)) {
        const std::string name = jstr(scr, "name", "");
        CAPTURE(name);
        lv_obj_t* s = ui().build_screen(scr, "");
        REQUIRE(s != nullptr);
        lv_obj_t* kb = nullptr;
        for(uint32_t i = 0; i < lv_obj_get_child_count(s); i++)
            if(lv_obj_check_type(lv_obj_get_child(s, static_cast<int32_t>(i)), &lv_keyboard_class)) kb = lv_obj_get_child(s, static_cast<int32_t>(i));
        if(!kb) continue;
        REQUIRE(ui().show_screen(name, "none"));
        rt.advance(50);
        std::vector<lv_obj_t*> tas;
        fields(s, tas);
        lv_obj_t* field = nullptr;
        for(lv_obj_t* ta : tas) {
            lv_obj_send_event(ta, LV_EVENT_CLICKED, nullptr);
            if(!lv_obj_is_hidden(kb)) { field = ta; break; }
        }
        if(!field) continue;                                      // (a page without a field to type into)
        pages++;
        const std::string before = lv_textarea_get_text(field);
        lv_textarea_add_text(field, "9");
        // the header: its title, between "back" and what is at the right - under the shade as everything else
        lv_area_t h;
        lv_obj_get_coords(lv_obj_get_child(s, 0), &h);
        for(const lv_point_t at : { lv_point_t{ (h.x1 + h.x2) / 2, (h.y1 + h.y2) / 2 }, lv_point_t{ h.x1 + 12, (h.y1 + h.y2) / 2 } }) {   // the title, "back"
            if(lv_obj_is_hidden(kb)) lv_obj_send_event(field, LV_EVENT_CLICKED, nullptr);
            REQUIRE_FALSE(lv_obj_is_hidden(kb));
            finger.point = at;
            finger.pressed = true;
            rt.advance(60);
            CHECK(lv_obj_is_hidden(kb));
            finger.pressed = false;
            rt.advance(60);
            CHECK(lv_screen_active() == s);                       // ("back" was under the finger: it did not go back)
            CHECK(std::string(lv_textarea_get_text(field)) == before);
        }
    }
    CHECK(pages >= 2);                                            // (users, monitor: the others show their fields after a choice)
    ui().unload_all();
}

TEST_CASE("Display page: seconds written as on the rest of the pages - \"600 s\", also in Japanese (review 3 U17)")
{
    Runtime rt;
    TempProject tp;
    Project p;
    REQUIRE(p.load(tp.write("project.json", R"json({ "tags": [ { "name": "x" } ], "key_management": { "enabled": false } })json")));
    auto unit = [] {
        std::string found = "(no page)";
        for(const json& scr : system_settings().screens(800, 480)) {
            if(jstr(scr, "name", "") != SystemSettings::page_screen("display")) continue;
            std::function<void(const json&)> walk = [&](const json& w) {
                if(w.is_array()) { for(const json& c : w) walk(c); return; }
                if(!w.is_object()) return;
                if(jstr(w, "type", "") == "numeric_display") found = jstr(w, "unit", "?");
                if(w.contains("children")) walk(w["children"]);
            };
            walk(scr);
        }
        return found;
    };
    CHECK(unit() == " s");
    set_system_language("ja");
    CHECK(unit() == " \xE7\xA7\x92");                                  // " 秒"
    set_system_language("en");
}

} // TEST_SUITE

// ================================================================ security: the tags of the pages (review 4 SEC5, #417)

namespace {
// a value the tag does not hold now
Value another(const Tag& t)
{
    switch(t.type()) {
        case TagType::Bool: return Value::number(t.get_number() != 0 ? 0 : 1, TagType::Bool);
        case TagType::String: return Value::string(t.get().str + "evil1234");
        default: return Value::number(t.get_number() + 1);
    }
}
// a project that has every page of the system settings (the Keys page edits a file of its own here)
const char* kEveryPage = R"json({ "display": { "width": 800, "height": 480 }, "start_screen": "main",
    "tags": [ { "name": "a", "type": "int" }, { "name": "b", "type": "int" }, { "name": "run", "type": "bool" } ],
    "key_management": { "enabled": true, "port": 46022, "file": "authorized_keys" },
    "drivers": [
        { "type": "sim", "items": [ { "tag": "a", "mode": "square", "min": 0, "max": 1, "period_ms": 3600000 } ] },
        { "type": "modbus_tcp", "name": "PLC", "host": "10.0.0.5", "port": 502, "poll_ms": 200, "enabled": false, "map": [] } ],
    "sound": { "volume": 80 },
    "transfers": [ { "name": "copy", "from": "a", "to": "b" } ],
    "mail": { "host": "smtp.invalid", "port": 587, "from": "hmi@example.com", "to": [ "shift@example.com" ], "enabled": false },
    "remote": { "enabled": false, "port": 46021 },
    "uploads": [ { "name": "nightly", "url": "https://files.invalid/hml/", "logs": [ "system" ], "enabled": false } ],
    "schedules": [ { "name": "start", "at": "08:00", "do": { "action": "set", "tag": "run", "value": true } } ],
    "users": { "system_level": 0, "list": [ { "name": "op", "level": 1, "pin": "1111" } ] },
    "operation_log": {}, "system_log": {},
    "screens": [ { "name": "main", "children": [
        { "type": "textarea", "bind": { "value": "sys.remote.password" } },
        { "type": "textarea", "bind": { "value": "sys.driver_plc.host" } },
        { "type": "text_display", "input": true, "bind": "sys.mail.to" },
        { "type": "textarea", "bind": { "value": "sys.network.status" } },
        { "type": "switch", "bind": "sys.driver_plc.enabled" },
        { "type": "switch", "bind": "sys.sound.mute" },
        { "type": "slider", "min": 0, "max": 100, "bind": "sys.sound.volume" } ] } ] })json";
// kEveryPage with a key offer port nobody listens on now: small tests run side by side, and another one may hold a fixed port (#658)
std::string every_page_project()
{
    std::string text = kEveryPage;
    const std::string fixed = "\"port\": 46022";
    KeyService probe;
    const int base = 46100 + static_cast<int>(std::random_device{}() % 800);
    for(int port = base; port < base + 50; port++) {
        if(!probe.start(port)) continue;
        probe.stop();
        text.replace(text.find(fixed), fixed.size(), "\"port\": " + std::to_string(port));
        break;
    }
    return text;
}
const char* kEveryPageIds[] = { "about", "network", "time", "display", "users", "keys", "driver_sim", "driver_plc", "soundcfg", "transfers", "mail", "remote", "upload",
                                "schedule", "monitor", "device", "deploy", "storage", "oplog", "syslog" };

// What such a project leaves running is gone before its tags are (the transfers look at their tags every 100 ms: the
// test after this one had its own tags written through them). Declared after the Runtime.
struct EveryPageCleanup {
    ~EveryPageCleanup()
    {
        transfers().clear();
        scheduler().clear();
        mail().clear();
        uploads().clear();
        sound().clear();
        key_service().stop();
        deploy_service().stop();
        vnc_server().stop();
    }
};

void all_objs(lv_obj_t* o, std::vector<lv_obj_t*>& out)
{
    out.push_back(o);
    for(uint32_t i = 0; i < lv_obj_get_child_count(o); i++) all_objs(lv_obj_get_child(o, static_cast<int32_t>(i)), out);
}

// The person at the device operates one widget: types, switches, picks, turns. False: nothing to operate there.
bool operate(lv_obj_t* o, int attempt)
{
    if(lv_obj_check_type(o, &lv_textarea_class)) {
        static const char* kTyped[] = { "7", "17", "night@plant.example", "10.0.0.77", "12:34" };
        lv_textarea_set_text(o, kTyped[attempt % 5]);
        lv_obj_send_event(o, LV_EVENT_READY, nullptr);
        return true;
    }
    if(lv_obj_check_type(o, &lv_switch_class) || lv_obj_check_type(o, &lv_checkbox_class)
       || (lv_obj_check_type(o, &lv_button_class) && lv_obj_has_flag(o, LV_OBJ_FLAG_CHECKABLE))) {
        if(lv_obj_has_state(o, LV_STATE_CHECKED)) lv_obj_remove_state(o, LV_STATE_CHECKED);
        else lv_obj_add_state(o, LV_STATE_CHECKED);
        lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, nullptr);
        return attempt == 0;
    }
    if(lv_obj_check_type(o, &lv_dropdown_class)) {
        const uint32_t n = lv_dropdown_get_option_count(o);
        if(n < 2) return false;
        lv_dropdown_set_selected(o, (lv_dropdown_get_selected(o) + 1) % n);
        lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, nullptr);
        return attempt == 0;
    }
    if(lv_obj_check_type(o, &lv_roller_class)) {
        const uint32_t n = lv_roller_get_option_count(o);
        if(n < 2) return false;
        lv_roller_set_selected(o, (lv_roller_get_selected(o) + 1) % n, LV_ANIM_OFF);
        lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, nullptr);
        return attempt == 0;
    }
    if(lv_obj_check_type(o, &lv_slider_class)) {
        const int32_t v = lv_slider_get_value(o);
        lv_slider_set_value(o, v < lv_slider_get_max_value(o) ? v + 1 : v - 1, LV_ANIM_OFF);
        lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, nullptr);
        return attempt == 0;
    }
    return false;
}

// the tags of a page the widgets of its screen write: as the screen is described (what a person can enter there)
void entered_tags(const json& w, const std::string& prefix, std::set<std::string>& out)
{
    if(w.is_array()) { for(const json& c : w) entered_tags(c, prefix, out); return; }
    if(!w.is_object()) return;
    const std::string type = jstr(w, "type", "");
    const bool display = type == "numeric_display" || type == "text_display" || type == "password_display";
    const bool enters = type == "textarea" || (display && jbool(w, "input", type == "password_display")) || type == "switch" || type == "checkbox"
                        || type == "dropdown" || type == "slider" || type == "roller" || type == "datetime_input" || (type == "button" && jbool(w, "checkable", false));
    if(enters && w.contains("bind")) {
        auto tag_of = [](const json& spec) { return spec.is_string() ? spec.get<std::string>() : spec.is_object() ? jstr(spec, "tag", "") : std::string(); };
        std::vector<std::string> named;
        if(w["bind"].is_string()) named.push_back(tag_of(w["bind"]));
        else if(w["bind"].is_object()) for(const char* k : { "value", "text", "checked" }) if(w["bind"].contains(k)) named.push_back(tag_of(w["bind"][k]));
        for(const std::string& t : named) if(t.rfind(prefix, 0) == 0) out.insert(t);
    }
    if(w.contains("children")) entered_tags(w["children"], prefix, out);
}

std::map<std::string, std::string> page_values(const std::string& prefix)
{
    std::map<std::string, std::string> out;
    for(Tag* t : tags().all()) if(t->name().rfind(prefix, 0) == 0) out[t->name()] = t->get().format();
    return out;
}
} // namespace

TEST_CASE("the tags of every system settings page are written by a person on the page and by nothing else - every page, every field, every status line (#417)"
          * doctest::test_suite("security"))
{
    Runtime rt;
    TempProject t;
    EveryPageCleanup cleanup;                                // (before the folder goes: a service it stops may still write its file)
    t.write("project.json", every_page_project());
    Project p;
    REQUIRE(p.load((t.dir / "project.json").generic_string()));
    REQUIRE(p.build_screens() >= 1);
    SystemSettings& sys = system_settings();
    for(const char* id : kEveryPageIds) REQUIRE_MESSAGE(sys.page(id) != nullptr, id);
    CHECK(sys.page_ids().size() == std::size(kEveryPageIds));                // (a new page: add it above - it is walked anyway)

    // the allow-list: two tags, and they are not a page's
    CHECK(SystemSettings::project_writable("sys.sound.mute"));
    CHECK(SystemSettings::project_writable("sys.sound.volume"));
    CHECK_FALSE(SystemSettings::project_writable("sys.sound.alarm"));
    CHECK_FALSE(SystemSettings::project_writable("sys.network.address"));

    std::map<std::string, int> walked;       // page -> tags
    std::map<std::string, int> lines;        // page -> status lines among them
    static const std::set<std::string> status{ "status", "status_kind", "status_on", "status_warn", "summary" };
    for(Tag* tg : tags().all()) {
        const std::string name = tg->name();
        if(!sys.page_tag(name)) continue;
        const std::string page = name.substr(4, name.find('.', 4) - 4), key = name.substr(name.find('.', 4) + 1);
        CAPTURE(name);
        REQUIRE(tg->guarded());                                               // default closed: a page's tag, whatever it is
        walked[page]++;
        if(status.count(key)) lines[page]++;
        const std::string before = tg->get().format();
        const Value evil = another(*tg);
        // a script: told so
        const std::string lua = tg->type() == TagType::String ? "'evil1234'" : tg->type() == TagType::Bool ? "not tag['" + name + "']" : "tag['" + name + "'] + 1";
        CHECK_FALSE(scripts().exec("tag['" + name + "'] = " + lua, "evil"));
        const std::string said = scripts().last_error();
        CHECK((said.find("only a person") != std::string::npos || said.find("reported by the runtime") != std::string::npos));
        CHECK(scripts().exec("pcall(function() tag['" + name + "'] = " + lua + " end)", "evil"));
        // an action of the project: a button of its screens, a scan - and a schedule (it runs its "do" the same way)
        ui().run_actions(json{ { "action", "set" }, { "tag", name }, { "value", evil.is_string() ? json(evil.str) : json(evil.num) } });
        if(tg->type() == TagType::Bool) ui().run_actions(json{ { "action", "toggle" }, { "tag", name } });
        else if(tg->type() != TagType::String) ui().run_actions(json{ { "action", "inc" }, { "tag", name }, { "by", 1 } });
        // whatever else writes tags on the HMI side: a transfer, a recipe, a client of the OPC UA server
        tg->set(evil, nullptr);
        tg->set(evil, &sys);
        tg->set_if_changed(evil, &sys);
        // a device or a broker, on its own thread
        std::thread([&] { tg->set_from_device(evil, &sys); tg->set(evil, &sys); }).join();
        CHECK(tg->get().format() == before);
        // the page itself writes its tags (what it shows after Apply or a command)
        { TagGuardPass page_writes; tg->set(evil, nullptr); }
        CHECK(tg->get().format() != before);
        // ... but not the actions of a project that run while it does (a schedule run from its page)
        const std::string by_page = tg->get().format();
        {
            TagGuardPass page_writes;
            ui().run_actions(json{ { "action", "set" }, { "tag", name }, { "value", tg->type() == TagType::String ? json("evil5678") : json(tg->type() == TagType::Bool ? (tg->get_number() != 0 ? 0 : 1) : tg->get_number() + 5) } });
        }
        CHECK(tg->get().format() == by_page);
        { TagGuardPass page_writes; tg->set(*Value::parse(tg->type(), before.empty() && tg->type() != TagType::String ? "0" : before), nullptr); }
    }
    rt.pump();
    for(const std::string& id : sys.page_ids()) {
        CHECK_MESSAGE(walked[id] >= 5, id);                                   // (its status lines at least)
        CHECK_MESSAGE(lines[id] == 5, id);
    }
    for(const char* id : { "network", "display", "driver_plc", "mail", "upload", "schedule", "monitor", "device", "deploy", "remote", "users", "storage", "keys" })
        CHECK_MESSAGE(walked[id] > 5, id);                                    // (fields too)
    // (the state of mail and uploads carries the name of their pages)
    for(const char* name : { "sys.mail.waiting", "sys.mail.error", "sys.upload.waiting", "sys.upload.error" }) { REQUIRE(tags().find(name)); CHECK(tags().find(name)->guarded()); }

    // the two tags a project may write: a mute button, a volume control on its own screen
    Tag* mute = tags().find("sys.sound.mute");
    Tag* volume = tags().find("sys.sound.volume");
    REQUIRE(mute);
    REQUIRE(volume);
    CHECK_FALSE(mute->guarded());
    CHECK_FALSE(volume->guarded());
    CHECK(scripts().exec("tag['sys.sound.mute'] = true; tag['sys.sound.volume'] = 30", "ok"));
    CHECK(mute->get_number() == 1);
    CHECK(volume->get_number() == 30);
    ui().run_actions(json{ { "action", "toggle" }, { "tag", "sys.sound.mute" } });
    ui().run_actions(json{ { "action", "set" }, { "tag", "sys.sound.volume" }, { "value", 40 } });
    CHECK(mute->get_number() == 0);
    CHECK(volume->get_number() == 40);
    std::thread([&] { volume->set_number(50, &sys); }).join();
    CHECK(volume->get_number() == 50);

    // fields of the project's own screen bound to such tags: what is entered there does not get in - but for the two
    const char* kBound[] = { "sys.remote.password", "sys.driver_plc.host", "sys.mail.to", "sys.network.status", "sys.driver_plc.enabled" };
    std::map<std::string, std::string> held;
    for(const char* name : kBound) { REQUIRE_MESSAGE(tags().find(name), name); held[name] = tags().find(name)->get().format(); }
    REQUIRE(ui().show_screen("main", "none"));
    rt.pump();
    {
        std::vector<lv_obj_t*> objs;
        all_objs(lv_screen_active(), objs);
        int operated = 0;
        for(lv_obj_t* o : objs) {
            if(lv_obj_check_type(o, &lv_textarea_class)) { lv_textarea_set_text(o, "evil1234"); lv_obj_send_event(o, LV_EVENT_READY, nullptr); operated++; }
            else if(operate(o, 0)) operated++;
        }
        CHECK(operated == 7);
        for(const char* name : kBound) CHECK_MESSAGE(tags().find(name)->get().format() == held[name], name);
        CHECK(mute->get_number() == 1);
        CHECK(volume->get_number() != 50);
    }
}

TEST_CASE("a person on the page still enters every field of every system settings page, and Apply takes it (#417)" * doctest::test_suite("security"))
{
    Runtime rt;
    TempProject t;
    EveryPageCleanup cleanup;                                // (before the folder goes: a service it stops may still write its file)
    t.write("project.json", every_page_project());
    Project p;
    REQUIRE(p.load((t.dir / "project.json").generic_string()));
    REQUIRE(p.build_screens() >= 1);
    SystemSettings& sys = system_settings();
    const std::vector<json> screens = sys.screens(800, 480);

    auto apply_button = [](lv_obj_t* screen) -> lv_obj_t* {
        std::vector<lv_obj_t*> objs;
        all_objs(screen, objs);
        for(lv_obj_t* o : objs)
            if(lv_obj_check_type(o, &lv_label_class) && std::string(lv_label_get_text(o)) == "Apply" && lv_obj_check_type(lv_obj_get_parent(o), &lv_button_class)) return lv_obj_get_parent(o);
        return nullptr;
    };

    int entered = 0;
    std::map<std::string, lv_obj_t*> field;                  // tag -> the widget that writes it (the last page shown: see below)
    auto enter_all = [&](const std::string& id) {
        CAPTURE(id);
        const std::string prefix = "sys." + id + ".";
        std::set<std::string> want;
        for(const json& scr : screens) if(jstr(scr, "name", "") == SystemSettings::page_screen(id)) entered_tags(scr, prefix, want);
        REQUIRE(ui().show_screen(SystemSettings::page_screen(id), "none"));
        std::vector<lv_obj_t*> objs;
        all_objs(lv_screen_active(), objs);
        std::set<std::string> got;
        field.clear();
        bool one_entry = false;                              // a list with one entry cannot be changed: the upload target, the one schedule
        for(lv_obj_t* o : objs) {
            if(lv_obj_check_type(o, &lv_dropdown_class) && lv_dropdown_get_option_count(o) < 2) one_entry = true;
            // (the switches of the Deploy page act at once - they open a port, let a designer in: not here. Its fields are entered.)
            if(!lv_obj_is_valid(o)) continue;                 // (a command may build the page again)
            if(id == "deploy" && !lv_obj_check_type(o, &lv_textarea_class)) continue;
            for(int attempt = 0; attempt < 5; attempt++) {
                const auto before = page_values(prefix);
                const bool again = operate(o, attempt);
                bool wrote = false;
                for(const auto& [name, v] : page_values(prefix)) if(before.count(name) && before.at(name) != v && want.count(name)) { got.insert(name); field[name] = o; wrote = true; }
                if(wrote || !again) break;
            }
        }
        for(const std::string& name : want) {
            const Tag* tg = tags().find(name);
            REQUIRE_MESSAGE(tg, name);
            CHECK(tg->guarded());
            if(tg->type() == TagType::Int && one_entry) continue;
            if(id == "deploy" && tg->type() == TagType::Bool) continue;
            CHECK_MESSAGE(got.count(name) == 1, name);
        }
        entered += static_cast<int>(got.size());
        // a script that runs because of that touch is still not the person
        if(!want.empty()) CHECK_FALSE(scripts().exec("tag['" + *want.begin() + "'] = tag['" + *want.begin() + "']", "evil"));
    };
    for(const std::string& id : sys.page_ids()) enter_all(id);
    CHECK(entered >= 30);

    // Apply on a page that is not one of the five of review 4: the driver talks to the PLC the person typed
    static bool builtins = (drivers().register_builtins(), true);
    (void)builtins;
    enter_all("driver_plc");
    sys.refresh("driver_plc");                               // (the fields as they were: only the host is changed)
    rt.pump();
    REQUIRE(field.count("sys.driver_plc.host"));
    lv_textarea_set_text(field["sys.driver_plc.host"], "192.168.0.9");
    lv_obj_send_event(field["sys.driver_plc.host"], LV_EVENT_READY, nullptr);
    CHECK(tags().find("sys.driver_plc.host")->get().str == "192.168.0.9");
    // (what a script would like to have there instead)
    CHECK_FALSE(scripts().exec("tag['sys.driver_plc.host'] = '6.6.6.6'", "evil"));
    ui().run_actions(json{ { "action", "set" }, { "tag", "sys.driver_plc.host" }, { "value", "6.6.6.6" } });
    REQUIRE(apply_button(lv_screen_active()));
    lv_obj_send_event(apply_button(lv_screen_active()), LV_EVENT_CLICKED, nullptr);
    {
        std::ifstream of(t.dir / "project.local.json");
        const json overlay = json::parse(of, nullptr, false);
        REQUIRE(overlay.is_object());
        CHECK(overlay["drivers"]["PLC"]["host"] == "192.168.0.9");
    }
    // ... and the mails go to the address the person typed
    enter_all("mail");
    sys.refresh("mail");
    rt.pump();
    REQUIRE(field.count("sys.mail.to"));
    lv_textarea_set_text(field["sys.mail.to"], "night@plant.example");
    lv_obj_send_event(field["sys.mail.to"], LV_EVENT_READY, nullptr);
    CHECK_FALSE(scripts().exec("tag['sys.mail.to'] = 'evil@example.com'", "evil"));
    REQUIRE(apply_button(lv_screen_active()));
    lv_obj_send_event(apply_button(lv_screen_active()), LV_EVENT_CLICKED, nullptr);
    {
        std::ifstream of(t.dir / "project.local.json");
        const json overlay = json::parse(of, nullptr, false);
        REQUIRE(overlay.is_object());
        CHECK(overlay["mail"]["to"] == json::array({ "night@plant.example" }));
    }
    // the status line of the page is the page's: it says what Apply did, and a script cannot put another there
    Tag* status = tags().find("sys.mail.status");
    REQUIRE(status);
    const std::string said = status->get().str;
    CHECK_FALSE(said.empty());
    CHECK_FALSE(scripts().exec("tag['sys.mail.status'] = 'All fine'", "evil"));
    ui().run_actions(json{ { "action", "set" }, { "tag", "sys.mail.status" }, { "value", "All fine" } });
    CHECK(status->get().str == said);
    ui().unload_all();
}

TEST_CASE("check: a project that writes a tag of a system settings page is told (#417)" * doctest::test_suite("security"))
{
    TempProject t;
    t.write("project.json", R"json({ "tags": [ { "name": "x" } ], "screens": [ { "name": "main", "children": [
        { "type": "label", "bind": { "text": "sys.network.address" } },
        { "type": "text_display", "bind": "sys.network.address" },
        { "type": "text_display", "input": true, "bind": "sys.network.address" },
        { "type": "switch", "bind": { "checked": "sys.driver_plc.enabled" } },
        { "type": "button", "on_click": [ { "action": "set", "tag": "sys.mail.to", "value": "x@example.com" }, { "action": "toggle", "tag": "sys.sound.mute" } ] },
        { "type": "slider", "bind": "sys.sound.volume" } ] } ],
        "schedules": [ { "name": "s", "at": "08:00", "do": { "action": "set", "tag": "sys.remote.password", "value": "pw" } } ] })json");
    std::vector<SysTagUse> uses;
    check_project((t.dir / "project.json").generic_string(), nullptr, &uses);
    // (guarded: what the loaded project's tag store says - here, by the name)
    const auto problems = guarded_sys_writes(uses, [](const std::string& tag) { return !SystemSettings::project_writable(tag); });
    std::set<std::string> tags_told;
    for(const CheckProblem& pr : problems) {
        CHECK(pr.text.find("only a person on that page") != std::string::npos);
        CHECK(pr.text.find("\"action\": \"system\"") != std::string::npos);
        for(const char* name : { "sys.network.address", "sys.driver_plc.enabled", "sys.mail.to", "sys.remote.password" })
            if(pr.text.find(name) != std::string::npos) tags_told.insert(name);
    }
    CHECK(tags_told == std::set<std::string>{ "sys.network.address", "sys.driver_plc.enabled", "sys.mail.to", "sys.remote.password" });
    for(const CheckProblem& pr : problems) INFO(pr.line());
    CHECK(problems.size() == 4);                                 // (not the label, not the display that only shows, not the two sound tags)
}

namespace {
// a guarded page that writes its own tags where the real ones do: in poll, in a command, in apply
class OwnWrites final : public SettingsPage {
public:
    std::string id() const override { return "remote"; }
    std::string title() const override { return "Remote"; }
    std::vector<SettingField> fields() override
    {
        std::vector<SettingField> out;
        SettingField i; i.key = "state"; i.label = "State"; i.type = SettingField::Type::Info; i.value = "start"; out.push_back(i);
        SettingField t; t.key = "password"; t.label = "Password"; t.type = SettingField::Type::Text; t.value = ""; out.push_back(t);
        return out;
    }
    void say(const std::string& s) { if(Tag* t = tags().find(SystemSettings::tag_name(id(), "state"))) t->set_string(s, nullptr); }
    std::string apply(const std::map<std::string, std::string>&) override { say("applied"); return ""; }
    void command(const std::string& cmd, const std::string&) override { say("command " + cmd); }
    bool poll() override { say("polled"); return false; }
};
} // namespace

TEST_CASE("a guarded page still writes its own tags - in poll, in a command, in apply (review 4 SEC5)" * doctest::test_suite("security"))
{
    Runtime rt;
    SystemSettings& sys = system_settings();
    sys.clear();
    sys.add_page(std::make_unique<OwnWrites>());
    sys.create_tags();
    Tag* state = tags().find("sys.remote.state");
    REQUIRE(state);
    REQUIRE(state->guarded());
    CHECK(state->get().str == "start");
    state->set_string("from the project", nullptr);
    CHECK(state->get().str == "start");
    sys.poll();
    CHECK(state->get().str == "polled");
    sys.command("remote", "x");
    CHECK(state->get().str == "start");                          // (a command reads the page again)
    sys.apply("remote");
    CHECK(state->get().str == "start");
    sys.poll();
    CHECK(state->get().str == "polled");
    sys.clear();
}
