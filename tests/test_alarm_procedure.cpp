// The procedure of an alarm (#366): steps of a text and a picture, a contact; marked in the lists, opened from the
// mark, one step per page, recorded in the operation log (alarm.hpp, alarm_view.hpp).
#include <doctest.h>
#include "alarm.hpp"
#include "alarm_view.hpp"
#include "lvgl_fixture.hpp"
#include "operation_log.hpp"
#include "project.hpp"
#include "texts.hpp"
#include "ui.hpp"
#include "users.hpp"

#include <atomic>
#include <filesystem>
#include <cstdlib>
#include <fstream>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

// A 3x2 RGBA PNG (LVGL keeps only an image source it can decode)
const uint8_t kPng3x2[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x03,
    0x00, 0x00, 0x00, 0x02, 0x08, 0x06, 0x00, 0x00, 0x00, 0x9d, 0x74, 0x66, 0x1a, 0x00, 0x00, 0x00, 0x11, 0x49, 0x44, 0x41,
    0x54, 0x78, 0xda, 0x63, 0xf8, 0xcf, 0xc0, 0xf0, 0x1f, 0x86, 0x19, 0x90, 0x39, 0x00, 0x9b, 0x7e, 0x0b, 0xf5, 0x0f, 0x5f,
    0x26, 0x22, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
};

struct Fixture {
    Runtime rt;
    fs::path dir;
    Fixture()
    {
        static std::atomic<int> n{ 0 };
        dir = fs::temp_directory_path() / ("hml_alarm_procedure_test_" + std::to_string(n++));
        fs::remove_all(dir);
        fs::create_directories(dir / "assets");
        std::ofstream f(dir / "assets" / "valve.png", std::ios::binary);
        f.write(reinterpret_cast<const char*>(kPng3x2), sizeof(kPng3x2));
        json oc = json::object();
        REQUIRE(operation_log().load(&oc, base()));
        register_alarm_actions();
    }
    ~Fixture()
    {
        close_dialogs();
        ui().unload_all();
        alarms().clear();
        texts().clear();
        project().stop_logs();
        users().clear();
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    std::string base() const { return dir.generic_string(); }
    int load(const char* cfg)
    {
        json c = json::parse(cfg);
        const int n = alarms().load(&c, base());
        rt.advance(1600);                                // (a tag no driver reads: raised after the settle time)
        return n;
    }
    static void close_dialogs() { lv_obj_clean(lv_layer_top()); }
};

const char* kCfg = R"~({ "items": [
    { "name": "hot", "tag": "temp", "condition": "gt", "value": 50, "message": "Cooling water too hot", "severity": "critical",
      "procedure": { "steps": [ { "text": "@check_valve", "image": "assets/valve.png" }, "Clean the filter F-2",
                                { "image": "assets/missing.png" }, { "text": "" } ],
                     "contact": "Maintenance, ext. 123" } },
    { "name": "door", "tag": "door", "message": "Door open", "severity": "warning" } ] })~";

lv_obj_t* show(const char* name, const json& widgets)
{
    json scr = { { "name", name }, { "children", widgets } };
    lv_obj_t* s = ui().build_screen(scr, "/base");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen(name, "none"));
    return s;
}

// the dialog: overlay > box > [head (title, step), content, contact?, buttons (close, gap, back, next, done)]
struct Dialog {
    lv_obj_t* box = nullptr;
    explicit Dialog(lv_obj_t* overlay) { box = overlay ? lv_obj_get_child(overlay, 0) : nullptr; }
    lv_obj_t* head() const { return lv_obj_get_child(box, 0); }
    std::string step() const { return lv_label_get_text(lv_obj_get_child(head(), 1)); }
    std::string title() const { return lv_label_get_text(lv_obj_get_child(head(), 0)); }
    lv_obj_t* content() const { return lv_obj_get_child(box, 1); }
    lv_obj_t* buttons() const { return lv_obj_get_child(box, static_cast<int32_t>(lv_obj_get_child_count(box)) - 1); }
    lv_obj_t* button(int i) const { return lv_obj_get_child(buttons(), i); }   // 0 close, 2 back, 3 next, 4 done
    std::string content_text() const
    {
        std::string s;
        for(uint32_t i = 0; i < lv_obj_get_child_count(content()); i++) {
            lv_obj_t* c = lv_obj_get_child(content(), static_cast<int32_t>(i));
            s += lv_obj_check_type(c, &lv_label_class) ? std::string(lv_label_get_text(c)) : lv_obj_check_type(c, &lv_image_class) ? std::string("[image]") : "?";
            s += "|";
        }
        return s;
    }
};
lv_obj_t* overlay() { return lv_obj_get_child_count(lv_layer_top()) ? lv_obj_get_child(lv_layer_top(), -1) : nullptr; }

std::vector<std::string> operations(const std::string& target)
{
    std::vector<std::string> out;
    for(const Operation& o : operation_log().query()) if(o.kind == "alarm" && o.target == target) out.push_back(o.new_value);
    return out;
}

} // namespace

TEST_SUITE("functional suitability") {

TEST_CASE("alarm procedure: read from the item, texts resolved, empty steps left out")
{
    Fixture f;
    f.rt.tag("temp", TagType::Float, 70);
    f.rt.tag("door", TagType::Bool, 1);
    texts().load(json::parse(R"~({ "texts": { "check_valve": { "en": "Is valve V-3 open?" } } })~"));
    REQUIRE(f.load(kCfg) == 2);
    CHECK(alarms().status("hot")->has_procedure);
    CHECK_FALSE(alarms().status("door")->has_procedure);
    CHECK_FALSE(alarms().procedure("door"));
    CHECK_FALSE(alarms().procedure("nothing"));
    auto p = alarms().procedure("hot");
    REQUIRE(p);
    REQUIRE(p->steps.size() == 3);                       // (the step with neither text nor image is left out)
    CHECK(p->steps[0].text == "Is valve V-3 open?");
    CHECK(p->steps[0].image == "assets/valve.png");
    CHECK(p->steps[1].text == "Clean the filter F-2");
    CHECK(p->steps[2].image == "assets/missing.png");
    CHECK(p->contact == "Maintenance, ext. 123");
    CHECK(alarms().base_dir() == f.base());

    // at most kAlarmProcedureMaxSteps; a procedure without steps is none
    json many = json::array();
    for(int i = 0; i < 30; i++) many.push_back("step " + std::to_string(i));
    json cfg = { { "items", json::array({ { { "name", "a" }, { "tag", "door" }, { "procedure", { { "steps", many } } } },
                                          { { "name", "b" }, { "tag", "door" }, { "procedure", { { "contact", "x" } } } } }) } };
    REQUIRE(alarms().load(&cfg, f.base()) == 2);
    CHECK(alarms().procedure("a")->steps.size() == kAlarmProcedureMaxSteps);
    CHECK_FALSE(alarms().status("b")->has_procedure);
}

TEST_CASE("alarm procedure: the mark in the list opens it (no acknowledge); pages, Back / Next / Done; the operation log")
{
    Fixture f;
    f.rt.tag("temp", TagType::Float, 70);
    f.rt.tag("door", TagType::Bool, 1);
    REQUIRE(f.load(kCfg) == 2);
    lv_obj_t* s = show("alarms", json::parse(R"~([ { "type": "alarm_list", "w": 300, "h": 200, "columns": ["message", "state"] },
                                                   { "type": "alarm_list", "w": 300, "h": 200, "columns": ["message", "state"], "procedure": false } ])~"));
    f.rt.advance(300);
    lv_obj_t* body = lv_obj_get_child(lv_obj_get_child(s, 0), 0);
    REQUIRE(lv_obj_get_child_count(body) == 2);
    // the rows: "hot" (newest... both raised at once: find it) has a mark after its columns, "door" has none
    lv_obj_t* hot = nullptr; lv_obj_t* door = nullptr;
    for(uint32_t i = 0; i < 2; i++) {
        lv_obj_t* r = lv_obj_get_child(body, static_cast<int32_t>(i));
        (std::string(lv_label_get_text(lv_obj_get_child(r, 0))).find("Cooling") != std::string::npos ? hot : door) = r;
    }
    REQUIRE(hot); REQUIRE(door);
    CHECK(lv_obj_get_child_count(hot) == 3);
    CHECK(lv_obj_check_type(lv_obj_get_child(hot, 2), &lv_button_class));
    // a list of 300 px: the symbol only, the message keeps the room (review 3 SAF-6)
    CHECK(std::string(lv_label_get_text(lv_obj_get_child(lv_obj_get_child(hot, 2), 0))) == LV_SYMBOL_LIST);
    CHECK(lv_obj_get_child_count(door) == 2);
    // the message column is as wide in both rows (the mark does not break the alignment of the columns)
    CHECK(lv_obj_get_width(lv_obj_get_child(hot, 1)) == lv_obj_get_width(lv_obj_get_child(door, 1)));
    // "procedure": false: no mark
    lv_obj_t* body2 = lv_obj_get_child(lv_obj_get_child(s, 1), 0);
    for(uint32_t i = 0; i < lv_obj_get_child_count(body2); i++) CHECK(lv_obj_get_child_count(lv_obj_get_child(body2, static_cast<int32_t>(i))) == 2);

    // a tap on the mark: the procedure, and the alarm stays unacknowledged
    REQUIRE(overlay() == nullptr);
    lv_obj_send_event(lv_obj_get_child(hot, 2), LV_EVENT_CLICKED, nullptr);
    REQUIRE(overlay() != nullptr);
    CHECK_FALSE(alarms().status("hot")->acked);
    Dialog d(overlay());
    CHECK(d.title().find("Cooling water too hot") != std::string::npos);
    CHECK(d.step() == "Step 1 / 3");
    CHECK(d.content_text() == "@check_valve|[image]|");    // (no texts in the project: the id as it is)
    CHECK(lv_obj_has_state(d.button(2), LV_STATE_DISABLED));
    CHECK_FALSE(lv_obj_is_hidden(d.button(3)));
    CHECK(lv_obj_is_hidden(d.button(4)));
    // the contact is on every page
    CHECK(std::string(lv_label_get_text(lv_obj_get_child(d.box, 2))).find("Maintenance, ext. 123") != std::string::npos);
    // the picture fits in the area (a 3x2 PNG made as large as it can be, its proportions kept)
    lv_obj_t* img = lv_obj_get_child(d.content(), 1);
    lv_obj_update_layout(overlay());
    CHECK(lv_obj_get_width(img) <= lv_obj_get_content_width(d.content()));
    CHECK(lv_obj_get_width(img) > 3);
    CHECK(std::abs(lv_obj_get_width(img) * 2 - lv_obj_get_height(img) * 3) <= 3);

    lv_obj_send_event(d.button(3), LV_EVENT_CLICKED, nullptr);
    CHECK(d.step() == "Step 2 / 3");
    CHECK(d.content_text() == "Clean the filter F-2|");
    CHECK_FALSE(lv_obj_has_state(d.button(2), LV_STATE_DISABLED));
    lv_obj_send_event(d.button(3), LV_EVENT_CLICKED, nullptr);
    CHECK(d.step() == "Step 3 / 3");
    CHECK(d.content_text().find("Picture not found") != std::string::npos);   // (a missing picture says so)
    CHECK(lv_obj_is_hidden(d.button(3)));
    CHECK_FALSE(lv_obj_is_hidden(d.button(4)));
    lv_obj_send_event(d.button(2), LV_EVENT_CLICKED, nullptr);
    CHECK(d.step() == "Step 2 / 3");
    lv_obj_send_event(d.button(3), LV_EVENT_CLICKED, nullptr);
    lv_obj_send_event(d.button(4), LV_EVENT_CLICKED, nullptr);   // Done
    f.rt.advance(50);
    CHECK(overlay() == nullptr);
    CHECK(operations("hot") == std::vector<std::string>{ "procedure opened", "procedure done" });

    // opened and closed without finishing: only "opened"
    ui().call_action("alarm.procedure", "hot");
    REQUIRE(overlay() != nullptr);
    lv_obj_send_event(Dialog(overlay()).button(0), LV_EVENT_CLICKED, nullptr);
    f.rt.advance(50);
    CHECK(overlay() == nullptr);
    CHECK(operations("hot") == std::vector<std::string>{ "procedure opened", "procedure done", "procedure opened" });
    // an alarm without one: nothing
    ui().call_action("alarm.procedure", "door");
    CHECK(overlay() == nullptr);
    // "": the newest unacknowledged one that has one
    ui().call_action("alarm.procedure", "");
    REQUIRE(overlay() != nullptr);
    CHECK(Dialog(overlay()).title().find("Cooling") != std::string::npos);
}

TEST_CASE("alarm procedure: the banner has the mark while it shows an alarm with one")
{
    Fixture f;
    Tag* temp = f.rt.tag("temp", TagType::Float, 20);
    f.rt.tag("door", TagType::Bool, 1);
    REQUIRE(f.load(kCfg) == 2);
    lv_obj_t* s = show("b", json::parse(R"~([ { "type": "alarm_banner", "w": 300 } ])~"));
    lv_obj_t* banner = lv_obj_get_child(s, 0);
    f.rt.advance(600);
    CHECK(lv_obj_get_child_count(banner) == 1);          // "Door open": no procedure, no mark
    temp->set_number(70, nullptr); f.rt.pump();
    f.rt.advance(600);
    REQUIRE(lv_obj_get_child_count(banner) == 2);        // "Cooling water too hot" is the newest: its mark
    lv_obj_t* mark = lv_obj_get_child(banner, 1);
    CHECK(lv_obj_check_type(mark, &lv_button_class));
    lv_obj_send_event(mark, LV_EVENT_CLICKED, nullptr);
    REQUIRE(overlay() != nullptr);
    CHECK(Dialog(overlay()).step() == "Step 1 / 3");
    Fixture::close_dialogs();
    alarms().ack("hot", "");
    temp->set_number(20, nullptr); f.rt.pump();
    f.rt.advance(600);
    CHECK(lv_obj_get_child_count(banner) == 1);          // back to "Door open"
}

} // TEST_SUITE

TEST_SUITE("usability") {

TEST_CASE("alarm procedure: a long text on the small display - the step area scrolls, the buttons stay in view")
{
    Fixture f;
    f.rt.tag("temp", TagType::Float, 70);
    f.rt.tag("door", TagType::Bool, 0);
    std::string longtext;
    for(int i = 0; i < 40; i++) longtext += "Open the cover and check the seal of the pump. ";
    json cfg = { { "items", json::array({ { { "name", "hot" }, { "tag", "temp" }, { "condition", "gt" }, { "value", 50 },
        { "procedure", { { "steps", json::array({ { { "text", longtext }, { "image", "assets/valve.png" } } }) } } } } }) } };
    REQUIRE(alarms().load(&cfg, f.base()) == 1);
    f.rt.advance(1600);
    open_alarm_procedure("hot");
    REQUIRE(overlay() != nullptr);
    Dialog d(overlay());
    lv_obj_update_layout(overlay());
    const int32_t dh = lv_display_get_vertical_resolution(lv_obj_get_display(overlay()));
    lv_area_t a;
    lv_obj_get_coords(d.button(0), &a);
    CHECK(a.y2 <= dh);                                   // the buttons are on the display
    CHECK(lv_obj_get_height(d.button(0)) >= 48);
    CHECK(lv_obj_get_scroll_bottom(d.content()) > 0);    // the rest of the text is scrolled to
    CHECK(d.step() == "Step 1 / 1");
    CHECK_FALSE(lv_obj_is_hidden(d.button(4)));          // one step: Done at once
}

TEST_CASE("alarm procedure: a procedure of short texts gets a box as high as its longest step, not the whole display (review 3 U13)")
{
    Fixture f;
    f.rt.tag("temp", TagType::Float, 70);
    f.rt.tag("door", TagType::Bool, 0);
    json cfg = { { "items", json::array({ { { "name", "hot" }, { "tag", "temp" }, { "condition", "gt" }, { "value", 50 },
        { "procedure", { { "steps", json::array({ "Close the valve V-3.", "Call the shift leader. Then check the pump P-1 and its seal." }) } } } } }) } };
    REQUIRE(alarms().load(&cfg, f.base()) == 1);
    f.rt.advance(1600);
    open_alarm_procedure("hot");
    REQUIRE(overlay() != nullptr);
    Dialog d(overlay());
    lv_obj_update_layout(overlay());
    const int32_t dh = lv_display_get_vertical_resolution(lv_obj_get_display(overlay()));
    const int32_t h1 = lv_obj_get_height(d.box);
    CHECK(h1 < dh - 16 - 40);                            // (it was the whole display less 16 px)
    CHECK(lv_obj_get_scroll_bottom(d.content()) <= 0);  // the step is seen whole
    lv_area_t a;
    lv_obj_get_coords(d.button(0), &a);
    CHECK(a.y2 <= dh);
    lv_obj_send_event(d.button(3), LV_EVENT_CLICKED, nullptr);    // Next: the longer step, the same box
    lv_obj_update_layout(overlay());
    CHECK(d.step() == "Step 2 / 2");
    CHECK(lv_obj_get_height(d.box) == h1);
    CHECK(lv_obj_get_scroll_bottom(d.content()) <= 0);
}

} // TEST_SUITE
