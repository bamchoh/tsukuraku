// A PLC that does not answer is said on every screen (comm_watch.hpp): the badge, greyed values, sys.comm.*.
#include <doctest.h>
#include "badge.hpp"
#include "comm_watch.hpp"
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "system_i18n.hpp"
#include "ui.hpp"

using namespace hml;
using hmltest::Runtime;

namespace {
class FakeLinkDriver final : public Driver {
public:
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    void link(bool on) { link_set(on); }
};
lv_obj_t* badge()
{
    // (the lines of the sign in the corner, badge.hpp)
    lv_obj_t* lines = badge_lines();
    for(uint32_t i = 0; lines && i < lv_obj_get_child_count(lines); i++)
        if(std::string(lv_label_get_text(lv_obj_get_child(lines, static_cast<int32_t>(i)))).find("No connection") != std::string::npos) return lines;
    return nullptr;
}
} // namespace

TEST_SUITE("safety") {
TEST_CASE("comm: a PLC that does not answer - a badge on every screen after the grace time, its values greyed, sys.comm.*")
{
    Runtime rt;
    Tag* fed = rt.tag("pressure", TagType::Float, 1.5);
    rt.tag("local", TagType::Float, 2);
    fed->set_device_driver("plc1");
    auto d = std::make_unique<FakeLinkDriver>();
    d->set_name("plc1");
    FakeLinkDriver* drv = d.get();
    drv->link(false);                                            // (a driver that connects: down until it has)
    drivers().add(std::move(d));
    comm_watch_configure(nullptr);

    json scr = { { "name", "c" }, { "children", json::parse(R"json([
        { "type": "label", "bind": { "text": { "tag": "pressure", "format": "%.2f" } } },
        { "type": "label", "y": 40, "bind": { "text": { "tag": "local" } } } ])json") } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("c", "none"));
    lv_obj_t* plc_value = lv_obj_get_child(s, 0);
    lv_obj_t* local_value = lv_obj_get_child(s, 1);

    // not connected from the start: greyed at once; the badge after the grace time (it may be connecting)
    comm_watch_poll(1000);
    CHECK(lv_obj_has_state(plc_value, LV_STATE_USER_4));
    CHECK(lv_obj_get_style_recolor_opa(plc_value, LV_PART_MAIN) > LV_OPA_TRANSP);
    CHECK_FALSE(lv_obj_has_state(local_value, LV_STATE_USER_4));        // (a tag no driver reads: never)
    CHECK(comm_watch_text().empty());
    CHECK(badge() == nullptr);
    comm_watch_poll(1000 + kCommGraceMs);
    CHECK(comm_watch_text().find("plc1") != std::string::npos);
    REQUIRE(badge() != nullptr);
    CHECK(lv_obj_is_clickable(lv_obj_get_child(badge(), 0)));   // (a tap on a line puts it away: test_badge.cpp)
    CHECK(tags().find("sys.comm.down")->get_number() == 1);
    CHECK(tags().find("sys.comm.drivers")->get().format() == "plc1");

    // connected: all back
    drv->link(true);
    comm_watch_poll(9000);
    CHECK_FALSE(lv_obj_has_state(plc_value, LV_STATE_USER_4));
    CHECK(lv_obj_get_style_recolor_opa(plc_value, LV_PART_MAIN) == LV_OPA_TRANSP);
    CHECK(badge() == nullptr);
    CHECK(tags().find("sys.comm.down")->get_number() == 0);
    // dropped again: greyed at once, the badge only after the grace time (a short drop says nothing)
    drv->link(false);
    comm_watch_poll(10000);
    CHECK(lv_obj_has_state(plc_value, LV_STATE_USER_4));
    CHECK(badge() == nullptr);
    comm_watch_poll(10000 + kCommGraceMs);
    CHECK(badge() != nullptr);

    // "comm_warning": false: no badge, the values are greyed all the same
    json off = false;
    comm_watch_configure(&off);
    comm_watch_poll(20000);
    comm_watch_poll(20000 + kCommGraceMs);
    CHECK(badge() == nullptr);
    CHECK(tags().find("sys.comm.down")->get_number() == 1);
    CHECK(lv_obj_has_state(plc_value, LV_STATE_USER_4));
    comm_watch_configure(nullptr);
    ui().unload_all();
    drivers().stop_all();
}
}
