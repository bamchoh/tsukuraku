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
        if(const std::string l = lv_label_get_text(lv_obj_get_child(lines, static_cast<int32_t>(i)));
           l.find("No connection") != std::string::npos || l.find("Connected, reading") != std::string::npos) return lines;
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

// A driver that says when it has read (Driver::link_reports_reads: every PLC driver): connected but not read on this
// connection yet, its values are the old ones - greyed, "No connection" after the grace time, sys.comm.lost.<driver> = 1
// - until the round of reading is done; then all is back. At the start and after every reconnect alike.
TEST_CASE("comm: connected but not read on this connection yet - the values stay greyed and the connection counts as lost until the read (review 5 re-check, P3)")
{
    struct Reader final : Driver {
        const char* type() const override { return "fake"; }
        bool start() override { return true; }
        void stop() override {}
        bool link_polls_cyclically() const override { return true; }
        void link(bool on) { link_set(on); }
        void read() { link_polled(); }
    };
    Runtime rt;
    Tag* fed = rt.tag("pressure", TagType::Float, 1.5);
    fed->set_device_driver("plc1");
    auto d = std::make_unique<Reader>();
    d->set_name("plc1");
    Reader* drv = d.get();
    drv->link(false);
    drivers().add(std::move(d));
    comm_watch_configure(nullptr);
    json scr = { { "name", "c" }, { "children", json::parse(R"json([ { "type": "label", "bind": { "text": { "tag": "pressure", "format": "%.2f" } } } ])json") } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("c", "none"));
    lv_obj_t* value = lv_obj_get_child(s, 0);
    auto lost = [] { const Tag* t = tags().find("sys.comm.lost.plc1"); return t && t->get_number() == 1; };

    for(int round = 0; round < 2; round++) {                    // the start, then a reconnect
        CAPTURE(round);
        const uint32_t t0 = 1000 + static_cast<uint32_t>(round) * 20000;
        drv->link(true);                                         // connected - the first round of reading on its way
        CHECK_FALSE(drv->link_read());
        comm_watch_poll(t0);
        CHECK(tag_device_offline(*fed));
        CHECK(lv_obj_has_state(value, LV_STATE_USER_4));
        CHECK(lost());
        comm_watch_poll(t0 + kCommGraceMs);                      // (a read that takes long: said, as a connection that is not there)
        CHECK(badge() != nullptr);
        CHECK(tags().find("sys.comm.down")->get_number() == 1);
        drv->read();                                             // read: what the tag holds is the device's
        CHECK(drv->link_read());
        comm_watch_poll(t0 + kCommGraceMs + 500);
        CHECK_FALSE(tag_device_offline(*fed));
        CHECK_FALSE(lv_obj_has_state(value, LV_STATE_USER_4));
        CHECK_FALSE(lost());
        CHECK(badge() == nullptr);
        CHECK(tags().find("sys.comm.down")->get_number() == 0);
        drv->link(false);                                        // the connection goes
        CHECK_FALSE(drv->link_read());
        comm_watch_poll(t0 + 10000);
        CHECK(lv_obj_has_state(value, LV_STATE_USER_4));
    }
    ui().unload_all();
    drivers().stop_all();
}

// Connected, the device not read on that connection yet (a large project's first read): the badge says so - its lamp
// is on - not "No connection" (#483, Q2-8). A connection that went again without a read in the same episode (a device
// that takes the connection and never answers) is "No connection" to the end of the episode: the line does not change
// at every try. sys.comm.* are as before.
TEST_CASE("comm: the badge says \"Connected, reading\" while a driver reads its device for the first time on a connection, \"No connection\" once a connection went without a read (#483)")
{
    struct Reader final : Driver {
        const char* type() const override { return "fake"; }
        bool start() override { return true; }
        void stop() override {}
        bool link_polls_cyclically() const override { return true; }
        void link(bool on) { link_set(on); }
        void read() { link_polled(); }
    };
    Runtime rt;
    auto d = std::make_unique<Reader>();
    d->set_name("plc1");
    Reader* drv = d.get();
    drv->link(false);
    drivers().add(std::move(d));
    comm_watch_configure(nullptr);
    auto line = [] {
        lv_obj_t* lines = badge_lines();
        return lines && lv_obj_get_child_count(lines) ? std::string(lv_label_get_text(lv_obj_get_child(lines, 0))) : std::string();
    };

    drv->link(true);                                             // connected at the start - a long first read
    comm_watch_poll(1000);
    comm_watch_poll(1000 + kCommGraceMs);
    CHECK(line() == LV_SYMBOL_WARNING " Connected, reading: plc1");
    CHECK(comm_watch_text() == LV_SYMBOL_WARNING " Connected, reading: plc1");
    CHECK(tags().find("sys.comm.down")->get_number() == 1);      // (as before: the values are the old ones)
    CHECK(tags().find("sys.comm.drivers")->get().format() == "plc1");
    CHECK(tags().find("sys.comm.lost.plc1")->get_number() == 1);
    drv->read();                                                 // read: nothing to say
    comm_watch_poll(5000);
    CHECK(line().empty());

    drv->link(false);                                            // lost; connected again, not read yet
    comm_watch_poll(6000);
    drv->link(true);
    comm_watch_poll(6000 + kCommGraceMs);
    CHECK(line() == LV_SYMBOL_WARNING " Connected, reading: plc1");
    drv->link(false);                                            // ... that connection went without a read
    comm_watch_poll(10000);
    CHECK(line() == LV_SYMBOL_WARNING " No connection: plc1");
    drv->link(true);                                             // the next try: still "No connection" in this episode
    comm_watch_poll(10500);
    CHECK(line() == LV_SYMBOL_WARNING " No connection: plc1");
    drv->read();                                                 // read: the episode ends
    comm_watch_poll(11000);
    CHECK(line().empty());
    drv->link(false);                                            // a new episode starts clean
    comm_watch_poll(12000);
    drv->link(true);
    comm_watch_poll(12000 + kCommGraceMs);
    CHECK(line() == LV_SYMBOL_WARNING " Connected, reading: plc1");

    // the words of the system screens' language
    REQUIRE(sys_text_in("ja", "Connected, reading") != "Connected, reading");
    REQUIRE(sys_text_in("de", "Connected, reading") != "Connected, reading");
    REQUIRE(sys_text_in("zh", "Connected, reading") != "Connected, reading");
    REQUIRE(sys_text_in("ja", "Not written: the device has not been read yet.") != "Not written: the device has not been read yet.");
    comm_watch_configure(nullptr);
    drivers().stop_all();
}
}
