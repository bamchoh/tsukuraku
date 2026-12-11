// The one way a tag is written for a person or the project (write_tag.hpp, issue #452): every entry that moved to it,
// against every reason it refuses - and that what it lets through reaches the driver once.
#include <doctest.h>
#include "data_transfer.hpp"
#include "datetime_view.hpp"
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "operation_log.hpp"
#include "project.hpp"
#include "recipe.hpp"
#include "scanner.hpp"
#include "script.hpp"
#include "system_settings.hpp"
#include "ui.hpp"
#include "util.hpp"
#include "network_writes.hpp"
#include "write_tag.hpp"
#include "write_watch.hpp"
#include "temp_dir.hpp"

#include <algorithm>
#include <atomic>
#include <thread>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

// A PLC driver as the real ones are, without a PLC: the rows it writes (write_route), its connection, and what it
// would send (`queue`).
class PipePlc final : public Driver {
public:
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    bool link_polls_cyclically() const override { return true; }
    std::optional<WriteProblem> write_route(const Tag& t, const Value& v, std::string* why) const override
    {
        auto it = route.find(&t);
        if(it == route.end()) return std::nullopt;
        if(it->second == WriteProblem::DoesNotFit && why) *why = v.format() + " does not fit u2 (0 .. 3)";      // (as an encode says it)
        return it->second;
    }
    // inc / dec / toggle (#531): the driver reads the device when its turn comes - here the tag's value stands for what is read
    bool does_rmw() const override { return true; }
    bool read_modify_write(Tag& tag, const Rmw& op) override
    {
        if(!accept_write(tag, tag.get())) return false;
        double n = op.toggle ? (tag.get_number() != 0 ? 0 : 1) : tag.get_number() + op.by, lo = 0, hi = 0;
        if(!op.toggle && tag.limits(lo, hi)) n = std::min(std::max(n, lo), hi);
        queue.push_back(tag.coerced(Value::number(n)));
        return true;
    }
    void map(Tag* t)
    {
        t->set_device_driver(name());
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this && accept_write(tag, v)) queue.push_back(v); }, true);
    }
    void up(Runtime& rt) { link_set(true); link_polled(); for(int i = 0; i < 3; i++) rt.pump(); }
    void connected_not_read() { link_set(true); }
    void link_polled_for_test() { link_polled(); }
    void down() { link_set(false); }
    void read(Tag* t, const Value& v) { t->set_from_device(v, this); }      // the device was read: it holds v
    std::map<const Tag*, std::optional<WriteProblem>> route;
    std::vector<Value> queue;
};

std::string note()
{
    std::string text;                                            // (the red note is a label on the top layer)
    for(uint32_t i = 0; i < lv_obj_get_child_count(lv_layer_top()); i++) {
        lv_obj_t* c = lv_obj_get_child(lv_layer_top(), static_cast<int32_t>(i));
        if(lv_obj_check_type(c, &lv_label_class)) text = lv_label_get_text(c);
    }
    return text;
}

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

// One entry: how its tag is made, the screen it writes from, what it does (good: a value the tag takes, else one it
// does not - when the entry can make one), and what the tag holds after a good write.
struct Entry {
    const char* name;
    WriteFrom   from;
    TagType     type;
    bool        limits;
    double      lo, hi;
    Value       init;
    const char* screen;                     // (TAG is replaced by the tag's name)
    std::function<void(lv_obj_t* scr, bool good, const std::string& tag)> act;
    bool        can_be_bad;                 // the entry can give a value the tag does not take
    bool        field;                      // ... and says that at its field (a red note), not in the "Not sent" sign
    std::string after;                      // the tag after a good write (Value::format)
    const char* note_tag = nullptr;         // the field's note is in this tag (a page's status line), not a red label
};

const DateTime kAt{ 2024, 1, 31, 13, 5, 0 };
double at_number() { return static_cast<double>(datetime_to_number(kAt, DateTimeMode::DateAndTime)); }

void click(lv_obj_t* scr, int idx = 0) { lv_obj_send_event(nth(scr, idx), LV_EVENT_CLICKED, nullptr); }

std::vector<Entry> entries()
{
    return {
        { "switch", WriteFrom::Widget, TagType::Bool, false, 0, 0, Value::number(0, TagType::Bool), R"([ { "type": "switch", "bind": "TAG" } ])",
          [](lv_obj_t* s, bool, const std::string&) { lv_obj_t* o = nth(s, 0); lv_obj_add_state(o, LV_STATE_CHECKED); lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, nullptr); },
          false, true, "true" },
        { "slider", WriteFrom::Widget, TagType::Int, true, 0, 50, Value::number(10, TagType::Int), R"([ { "type": "slider", "min": 0, "max": 100, "bind": "TAG" } ])",
          [](lv_obj_t* s, bool, const std::string&) { lv_obj_t* o = nth(s, 0); lv_slider_set_value(o, 90, LV_ANIM_OFF); lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, nullptr); },
          false, true, "50" },                                           // (a slider stops at the tag's limit)
        { "arc", WriteFrom::Widget, TagType::Int, false, 0, 0, Value::number(10, TagType::Int), R"([ { "type": "arc", "min": 0, "max": 100, "bind": "TAG" } ])",
          [](lv_obj_t* s, bool, const std::string&) { lv_obj_t* o = nth(s, 0); lv_arc_set_value(o, 40); lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, nullptr); },
          false, true, "40" },
        { "field", WriteFrom::Widget, TagType::Int, true, 0, 100, Value::number(10, TagType::Int), R"([ { "type": "numeric_display", "bind": "TAG", "input": true } ])",
          [](lv_obj_t* s, bool good, const std::string&) { lv_obj_t* o = nth(s, 0); lv_textarea_set_text(o, good ? "77" : "12.5"); lv_obj_send_event(o, LV_EVENT_READY, nullptr); },
          true, true, "77" },
        { "dropdown", WriteFrom::Widget, TagType::Int, true, 0, 1, Value::number(0, TagType::Int), R"([ { "type": "dropdown", "options": ["a", "b", "c"], "bind": "TAG" } ])",
          [](lv_obj_t* s, bool good, const std::string&) { lv_obj_t* o = nth(s, 0); lv_dropdown_set_selected(o, good ? 1 : 2); lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, nullptr); },
          true, true, "1" },
        { "roller", WriteFrom::Widget, TagType::Int, true, 0, 1, Value::number(0, TagType::Int), R"([ { "type": "roller", "options": ["a", "b", "c"], "bind": "TAG" } ])",
          [](lv_obj_t* s, bool good, const std::string&) { lv_obj_t* o = nth(s, 0); lv_roller_set_selected(o, good ? 1 : 2, LV_ANIM_OFF); lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, nullptr); },
          true, true, "1" },
        { "set", WriteFrom::Action, TagType::Int, true, 0, 100, Value::number(10, TagType::Int),
          R"([ { "type": "button", "on_click": { "action": "set", "tag": "TAG", "value": 7 } }, { "type": "button", "on_click": { "action": "set", "tag": "TAG", "value": 500 } } ])",
          [](lv_obj_t* s, bool good, const std::string&) { click(s, good ? 0 : 1); }, true, false, "7" },
        { "set \"1\"", WriteFrom::Action, TagType::Int, true, 0, 100, Value::number(10, TagType::Int),
          R"([ { "type": "button", "on_click": { "action": "set", "tag": "TAG", "value": "1" } }, { "type": "button", "on_click": { "action": "set", "tag": "TAG", "value": "1x" } } ])",
          [](lv_obj_t* s, bool good, const std::string&) { click(s, good ? 0 : 1); }, true, false, "1" },
        { "toggle", WriteFrom::Action, TagType::Bool, false, 0, 0, Value::number(0, TagType::Bool),
          R"([ { "type": "button", "on_click": { "action": "toggle", "tag": "TAG" } } ])", [](lv_obj_t* s, bool, const std::string&) { click(s); }, false, false, "true" },
        { "inc", WriteFrom::Action, TagType::Int, true, 0, 100, Value::number(99, TagType::Int),
          R"([ { "type": "button", "on_click": { "action": "inc", "tag": "TAG", "by": 5 } } ])", [](lv_obj_t* s, bool, const std::string&) { click(s); }, false, false, "100" },
        { "dec", WriteFrom::Action, TagType::Int, true, 0, 100, Value::number(10, TagType::Int),
          R"([ { "type": "button", "on_click": { "action": "dec", "tag": "TAG" } } ])", [](lv_obj_t* s, bool, const std::string&) { click(s); }, false, false, "9" },
        { "on_release", WriteFrom::Release, TagType::Int, true, 0, 100, Value::number(1, TagType::Int),
          R"([ { "type": "button", "on_release": { "action": "set", "tag": "TAG", "value": 0 } }, { "type": "button", "on_release": { "action": "set", "tag": "TAG", "value": 500 } } ])",
          [](lv_obj_t* s, bool good, const std::string&) { lv_obj_send_event(nth(s, good ? 0 : 1), LV_EVENT_RELEASED, nullptr); }, true, false, "0" },
        { "popup set", WriteFrom::PopupSet, TagType::Int, true, 0, 100, Value::number(10, TagType::Int),
          R"([ { "type": "button", "on_click": { "action": "popup", "screen": "pop", "set": { "TAG": 7 } } }, { "type": "button", "on_click": { "action": "popup", "screen": "pop", "set": { "TAG": 500 } } } ])",
          [](lv_obj_t* s, bool good, const std::string&) { click(s, good ? 0 : 1); }, true, false, "7" },
        { "datetime", WriteFrom::DateTime, TagType::Int, true, at_number() - 10, at_number() + 10, Value::number(at_number(), TagType::Int),
          R"([ { "type": "datetime_input", "bind": "TAG", "year_min": 2020, "year_max": 2030 } ])",
          [](lv_obj_t* s, bool, const std::string&) { lv_obj_t* m = datetime_roller(nth(s, 0), "minute"); lv_roller_set_selected(m, 30, LV_ANIM_OFF); lv_obj_send_event(m, LV_EVENT_VALUE_CHANGED, nullptr); },
          true, true, "" },                                              // (the limits are the bad case: a good one has none)
        { "datetime (text)", WriteFrom::DateTime, TagType::String, false, 0, 0, Value::string("2024-01-31 13:05"),
          R"([ { "type": "datetime_input", "bind": "TAG", "year_min": 2020, "year_max": 2030 } ])",
          [](lv_obj_t* s, bool, const std::string&) { lv_obj_t* m = datetime_roller(nth(s, 0), "minute"); lv_roller_set_selected(m, 30, LV_ANIM_OFF); lv_obj_send_event(m, LV_EVENT_VALUE_CHANGED, nullptr); },
          false, true, "2024-01-31 13:30" },
        { "schedule", WriteFrom::Program, TagType::Int, true, 0, 100, Value::number(10, TagType::Int), R"([ { "type": "label", "text": "-" } ])",
          [](lv_obj_t*, bool good, const std::string& tag) { ui().run_actions(json{ { "action", "set" }, { "tag", tag }, { "value", good ? 7 : 500 } }); },
          true, false, "7" },
        { "scanner tag", WriteFrom::Scanner, TagType::Int, true, 0, 100, Value::number(10, TagType::Int), R"([ { "type": "label", "text": "-" } ])",
          [](lv_obj_t*, bool good, const std::string& tag) { const json cfg{ { "tag", tag } }; scanner().configure(&cfg); scanner().scanned(good ? "7" : "500"); },
          true, false, "7" },
        { "System > Tags", WriteFrom::Monitor, TagType::Int, true, 0, 100, Value::number(10, TagType::Int), R"([ { "type": "label", "text": "-" } ])",
          [](lv_obj_t*, bool good, const std::string& tag) {
              SystemSettings& sys = system_settings();
              if(!sys.page("monitor")) { sys.add_page(make_monitor_page()); sys.create_tags(); }
              auto type = [](const char* key, const std::string& v) { TagGuardPass person; tags().find(std::string("sys.monitor.") + key)->set_string(v, nullptr); };
              type("filter", tag);
              sys.command("monitor", "find");
              sys.command("monitor", "select", "1");
              REQUIRE(tags().find("sys.monitor.sel_name")->get().str.rfind(tag + " ", 0) == 0);
              type("value", good ? "7" : "500");
              sys.command("monitor", "write");
          },
          true, true, "7", "sys.monitor.status" },                       // (the page's status line says a value it does not take)
    };
}

enum class Reason { Allowed, Tag, Value, ReadOnly, WriteRanges, DoesNotFit, Offline, NotReadYet };
const char* reason_name(Reason r)
{
    switch(r) {
        case Reason::Allowed: return "allowed";
        case Reason::Tag: return "a tag the runtime reports";
        case Reason::Value: return "a value the tag does not take";
        case Reason::ReadOnly: return "a read only row";
        case Reason::WriteRanges: return "outside write_ranges";
        case Reason::DoesNotFit: return "a value the address does not hold";
        case Reason::Offline: return "no connection";
        default: return "connected, the device not read yet";
    }
}

std::string replace_all(std::string s, const std::string& from, const std::string& to)
{
    for(size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size())) s.replace(at, from.size(), to);
    return s;
}

} // namespace

TEST_CASE("write pipeline: every entry (the screen's, the scanner's tag, System > Tags) x every reason to refuse - refused: the tag as it was, one notice, one line in the operation log; allowed: the driver gets it once" * doctest::test_suite("safety"))
{
    const hmltest::TempDir tmp("hml_write_pipeline");
    const fs::path dir = tmp.path();
    // One Runtime and one operation log for all the pairs: a Runtime closes the logs, and opening and closing the
    // operation log's SQLite file for each of the ~130 pairs was nearly all of the time - 1 s here, 9 to 13 s on a
    // Windows runner. What a new Runtime would make clean, each pair puts back at its end (Done).
    Runtime rt;
    json oplog_cfg = json::object();
    REQUIRE(operation_log().load(&oplog_cfg, dir.string()));
    for(const Entry& e : entries()) {
        for(Reason reason : { Reason::Allowed, Reason::Tag, Reason::Value, Reason::ReadOnly, Reason::WriteRanges, Reason::DoesNotFit, Reason::Offline, Reason::NotReadYet }) {
            if(reason == Reason::Value && !e.can_be_bad) continue;
            if(e.after.empty() && reason != Reason::Value) continue;     // (an entry that is here for its bad value only)
            CAPTURE(e.name);
            CAPTURE(reason_name(reason));
            struct Done {                                             // (also when a REQUIRE stops the case)
                ~Done()
                {
                    write_notices_clear(); ui().unload_all(); drivers().stop_all(); scanner().clear(); write_watch_reset();
                    tags().clear(); hmltest::reset_globals(); system_settings().clear(); system_settings().register_actions();
                }
            } done;
            const std::string name = reason == Reason::Tag ? "sys.alarm.pipe" : "pipe";       // (sys_tags.hpp: the runtime reports it)
            Tag* t = tags().create(name, e.type, &e.init, e.limits, e.lo, e.hi);
            REQUIRE(t);
            auto p = std::make_unique<PipePlc>();
            PipePlc* plc = p.get();
            plc->set_name("plc");
            plc->down();
            drivers().add(std::move(p));
            plc->map(t);
            if(reason == Reason::ReadOnly) plc->route[t] = WriteProblem::NotWritable;
            if(reason == Reason::WriteRanges) plc->route[t] = WriteProblem::NotAllowed;
            if(reason == Reason::DoesNotFit) plc->route[t] = WriteProblem::DoesNotFit;
            if(reason == Reason::NotReadYet) plc->connected_not_read();
            else if(reason != Reason::Offline) plc->up(rt);
            auto writes = [] { std::vector<Operation> w; for(const Operation& op : operation_log().query()) if(op.kind == "write" || op.kind == "monitor") w.push_back(op); return w; };
            const size_t lines_before = writes().size();
            REQUIRE(ui().build_screen(json::parse(R"({ "name": "pop", "popup": true, "w": 100, "h": 60, "children": [ { "type": "label", "text": "p" } ] })"), ""));
            lv_obj_t* s = ui().build_screen(json{ { "name", "main" }, { "children", json::parse(replace_all(e.screen, "TAG", name)) } }, "");
            REQUIRE(s);
            REQUIRE(ui().show_screen("main", "none"));
            rt.advance(50);
            rt.pump();
            plc->queue.clear();
            write_notices_clear();
            const std::string before = t->get().format();

            CHECK(note().find("Not written") == std::string::npos);
            e.act(s, reason != Reason::Value, name);
            rt.pump();

            const std::vector<Operation> ops = writes();
            const std::vector<WriteNotice> notices = write_notices(millis(), 60000);
            CHECK(ops.size() == lines_before + 1);                    // one line, refused or written
            if(reason == Reason::Allowed) {
                // a PLC tag shows only what is read (#483): the value goes to the PLC, the tag changes at the next read
                CHECK(t->get().format() == before);
                REQUIRE(plc->queue.size() == 1);
                CHECK(plc->queue[0].format() == e.after);
                plc->read(t, plc->queue[0]);
                rt.pump();
                CHECK(t->get().format() == e.after);
                CHECK(notices.empty());
                // (a code: in no log; inc / dec / toggle of a PLC tag: what is done - the value is computed from the PLC's, #531)
                const std::string n = e.name;
                const std::string logged = e.from == WriteFrom::Scanner ? "***" : n == "inc" ? "+5" : n == "dec" ? "-1" : n == "toggle" ? "toggle" : e.after;
                if(ops.size() == lines_before + 1) { CHECK(ops.back().target == name); CHECK(ops.back().new_value == logged); }
                continue;
            }
            CHECK(t->get().format() == before);                       // refused: the tag as it was
            CHECK(plc->queue.empty());
            if(ops.size() == lines_before + 1) CHECK(ops.back().new_value.rfind("(not written: ", 0) == 0);
            if(ops.size() == lines_before + 1 && reason == Reason::DoesNotFit) CHECK(ops.back().new_value == "(not written: does not fit the address)");
            // (the reason of the sign: connected, the device not read yet is not "no connection" - #483, Q4-8)
            if(ops.size() == lines_before + 1 && reason == Reason::NotReadYet) CHECK(ops.back().new_value == "(not written: not read yet)");
            if(ops.size() == lines_before + 1 && reason == Reason::Offline) CHECK(ops.back().new_value == "(not written: no connection)");
            if(e.from == WriteFrom::Monitor && reason == Reason::NotReadYet) CHECK(tags().find("sys.monitor.status")->get().str == "Not written: the device has not been read yet.");
            if(e.from == WriteFrom::Monitor && reason == Reason::Offline) CHECK(tags().find("sys.monitor.status")->get().str == "Not written: no connection to the device.");
            const bool at_field = reason == Reason::Value && e.field;
            if(at_field) {
                CHECK(notices.empty());
                CHECK((e.note_tag ? tags().find(e.note_tag)->get().str : note()).find("Not written") != std::string::npos);
            }
            else {
                REQUIRE(notices.size() == 1);
                CHECK(notices[0].tag == name);
                const WriteProblem want = reason == Reason::Tag || reason == Reason::ReadOnly ? WriteProblem::NotWritable
                                        : reason == Reason::WriteRanges ? WriteProblem::NotAllowed
                                        : reason == Reason::DoesNotFit ? WriteProblem::DoesNotFit
                                        : reason == Reason::Value ? WriteProblem::BadValue
                                        : reason == Reason::NotReadYet ? WriteProblem::NotReadYet : WriteProblem::NotConnected;   // (Q3-6: the lamp is on)
                CHECK(notices[0].why == want);
            }
        }
    }
    operation_log().clear();
}

TEST_CASE("write pipeline: a scanned code is in no log - refused or written, the system log and the operation log name the tag and what was wrong, not the code" * doctest::test_suite("security"))
{
    Runtime rt;
    Tag* num = rt.tag("lot_no", TagType::Int, 5, 0, 100);
    Tag* text = rt.tag("lot", std::string("old"));
    const hmltest::TempDir tmp("hml_scan_secret");
    const fs::path dir = tmp.path();
    json oplog_cfg = json::object();
    REQUIRE(operation_log().load(&oplog_cfg, dir.string()));
    static std::vector<std::string> lines;
    lines.clear();
    set_log_sink([](LogLevel, const std::string& m) { lines.push_back(m); });
    struct Done {
        ~Done() { set_log_sink(nullptr); scanner().clear(); write_notices_clear(); operation_log().clear(); }
    } done;
    auto scan_into = [](const char* tag, const char* code) { const json cfg{ { "tag", tag } }; scanner().configure(&cfg); scanner().scanned(code); };
    const std::vector<std::string> codes = { "BADGE-48213977", "48213977", "48213.977", "4821" };   // (no number, outside, a fraction, outside)
    for(const std::string& c : codes) scan_into("lot_no", c.c_str());
    CHECK(num->get_number() == 5);                                     // (all refused)
    scan_into("lot", "BADGE-48213977");                               // written
    CHECK(text->get().str == "BADGE-48213977");
    bool said_not_written = false;
    for(const std::string& m : lines) {
        CAPTURE(m);
        said_not_written = said_not_written || m.find("'lot_no' is not written") != std::string::npos;
        CHECK(m.find("4821") == std::string::npos);
    }
    CHECK(said_not_written);
    const std::vector<Operation> ops = operation_log().query();
    CHECK(ops.size() == 5);                                            // (lot_no 4 times - refusals of different reasons are not merged - and lot)
    for(const Operation& op : ops) {
        CAPTURE(op.new_value);
        CHECK(op.old_value.find("4821") == std::string::npos);
        CHECK(op.new_value.find("4821") == std::string::npos);
    }
}

TEST_CASE("write pipeline: the words of the \"Not sent\" sign for a tag that is not written and for a value that is refused" * doctest::test_suite("usability"))
{
    CHECK(std::string(write_problem_text(WriteProblem::NotWritable)) == "not writable");
    CHECK(std::string(write_problem_text(WriteProblem::BadValue)) == "invalid value");
    CHECK(std::string(write_problem_text(WriteProblem::NotAllowed)) == "not in write_ranges");
}

// A recipe and a transfer write for the project, not at a person's touch: a recipe checks every item first
// (write_check) and writes all or nothing, with one operation-log line per recipe and its status instead of the sign;
// a transfer has no operation-log line, waits through the start window without a sign, and says a destination it does
// not write once.
TEST_CASE("write pipeline: a recipe and a transfer x every reason to refuse - a recipe writes all items or none, a transfer nothing of a destination that is not written" * doctest::test_suite("safety"))
{
    const hmltest::TempDir tmp("hml_write_pipeline_rt");
    const fs::path dir = tmp.path();
    static std::vector<std::string> warned;
    for(Reason reason : { Reason::Allowed, Reason::Tag, Reason::Value, Reason::ReadOnly, Reason::WriteRanges, Reason::DoesNotFit, Reason::Offline, Reason::NotReadYet }) {
        for(const bool recipe : { true, false }) {
            if(!recipe && (reason == Reason::Tag || reason == Reason::Value)) continue;    // (a transfer's own: "sys." is not taken, a value outside is "out of range")
            const std::string what = std::string(recipe ? "recipe" : "transfer") + ", " + reason_name(reason);
            CAPTURE(what);
            Runtime rt;
            warned.clear();
            set_log_sink([](LogLevel, const std::string& m) { if(m.find("is not written") != std::string::npos) warned.push_back(m); });
            struct Done {
                ~Done() { set_log_sink(nullptr); write_notices_clear(); operation_log().clear(); recipes().clear(); transfers().clear(); drivers().stop_all(); }
            } done;
            const std::string name = reason == Reason::Tag ? "sys.alarm.pipe" : "pipe";
            const Value zero = Value::number(0, TagType::Int);
            Tag* t = tags().create(name, TagType::Int, &zero, true, 0, 100);
            Tag* other = tags().create("other", TagType::Int, &zero, false, 0, 0);       // (a tag of the HMI)
            REQUIRE(t);
            REQUIRE(other);
            auto p = std::make_unique<PipePlc>();
            PipePlc* plc = p.get();
            plc->set_name("plc");
            plc->down();
            drivers().add(std::move(p));
            plc->map(t);
            if(reason == Reason::ReadOnly) plc->route[t] = WriteProblem::NotWritable;
            if(reason == Reason::WriteRanges) plc->route[t] = WriteProblem::NotAllowed;
            if(reason == Reason::DoesNotFit) plc->route[t] = WriteProblem::DoesNotFit;
            if(reason == Reason::NotReadYet) plc->connected_not_read();
            else if(reason != Reason::Offline) plc->up(rt);
            json oplog_cfg = json::object();
            REQUIRE(operation_log().load(&oplog_cfg, dir.string()));
            const size_t lines_before = operation_log().query().size();         // (the same file for every case)
            plc->queue.clear();
            write_notices_clear();

            if(recipe) {
                const json cfg{ { "verify_ms", 0 },
                                { "books", json::array({ { { "name", "b" }, { "items", json::array({ "other", name }) },
                                                           { "recipes", json::array({ { { "name", "A" }, { "values", { { "other", 5 }, { name, reason == Reason::Value ? 500 : 7 } } } } }) } } }) } };
                REQUIRE(recipes().load(&cfg, dir.string()) == 1);
                const std::string err = recipes().write("b", "A");
                rt.pump();
                std::vector<Operation> ops = operation_log().query();
                ops.erase(ops.begin(), ops.begin() + static_cast<std::ptrdiff_t>(std::min(lines_before, ops.size())));
                CHECK(write_notices(millis(), 60000).empty());                 // (the recipe's status says it)
                if(reason == Reason::Allowed) {
                    CHECK(err.empty());
                    CHECK(t->get_number() == 0);                              // (the PLC's: at the next read - #483)
                    CHECK(other->get_number() == 5);
                    REQUIRE(plc->queue.size() == 1);
                    CHECK(plc->queue[0].num == 7);
                    REQUIRE(ops.size() == 1);                                  // one line for the recipe, none per item
                    CHECK(ops[0].kind == "recipe");
                    CHECK(ops[0].new_value == "write A");
                    continue;
                }
                CHECK(err.find("not written") != std::string::npos);
                CHECK(err.find(name) != std::string::npos);                   // (the item, and why)
                if(reason == Reason::Offline) CHECK(err.find("the PLC is not connected (pipe)") != std::string::npos);
                if(reason == Reason::NotReadYet) CHECK(err.find("the PLC is connected but not read yet (pipe)") != std::string::npos);   // (#483)
                if(reason == Reason::WriteRanges) CHECK(err.find("not in write_ranges") != std::string::npos);
                if(reason == Reason::DoesNotFit) CHECK(err.find("'pipe': 'plc' cannot write it: 7 does not fit u2 (0 .. 3)") != std::string::npos);
                if(reason == Reason::ReadOnly) CHECK(err.find("not writable") != std::string::npos);
                if(reason == Reason::Tag) CHECK(err.find("reported by the runtime") != std::string::npos);
                CHECK(t->get_number() == 0);                                  // all or nothing
                CHECK(other->get_number() == 0);
                CHECK(plc->queue.empty());
                CHECK(ops.empty());                                            // (a recipe that is not written: its status)
                continue;
            }

            // a transfer from a tag of the HMI to the PLC's tag, every 100 ms
            const json drivers_cfg = json::parse(R"([ { "name": "plc", "type": "modbus_tcp", "map": [ { "tag": "pipe" } ] } ])");
            const json defs = json::parse(R"([ { "name": "t", "from": "other", "to": "pipe", "trigger": "cyclic", "every_ms": 100 } ])");
            REQUIRE(transfers().load(&defs, &drivers_cfg, drivers()) == 1);
            uint32_t now = 1000;
            auto run = [&](int times) { for(int i = 0; i < times; i++) { rt.pump(); transfers().poll(now += 100); rt.pump(); } };
            run(1);
            if(reason != Reason::Offline && reason != Reason::NotReadYet) plc->link_polled_for_test();    // (a round read since it connected)
            other->set_number(7, nullptr);
            run(5);
            const TransferState st = transfers().items()[0].state;
            CHECK(operation_log().query().size() == lines_before);            // (nobody's write: no line)
            if(reason == Reason::Allowed) {
                CHECK(t->get_number() == 0);                                  // (the PLC's: at the next read - #483)
                REQUIRE(plc->queue.size() == 1);                              // (once, not at every period until it is read)
                CHECK(plc->queue[0].num == 7);
                CHECK(st == TransferState::Ok);
                CHECK(write_notices(millis(), 60000).empty());
                continue;
            }
            CHECK(t->get_number() == 0);
            CHECK(plc->queue.empty());
            if(reason == Reason::Offline || reason == Reason::NotReadYet) {
                CHECK(st == (reason == Reason::Offline ? TransferState::DestOffline : TransferState::DestWait));
                CHECK(write_notices(millis(), 60000).empty());
                CHECK(warned.empty());
                continue;
            }
            CHECK(st == (reason == Reason::DoesNotFit ? TransferState::OutOfRange : TransferState::NotWritable));    // (the address does not hold it: "out of range")
            const std::vector<WriteNotice> notices = write_notices(millis(), 60000);
            REQUIRE(notices.size() == 1);
            CHECK(notices[0].why == (reason == Reason::ReadOnly ? WriteProblem::NotWritable : reason == Reason::DoesNotFit ? WriteProblem::DoesNotFit : WriteProblem::NotAllowed));
            CHECK(warned.size() == 1);                                         // once in five periods ...
            other->set_number(8, nullptr);
            run(3);
            CHECK(warned.size() == 2);                                         // ... and again for a new value
            CHECK(t->get_number() == 0);
        }
    }
}

TEST_CASE("write pipeline: a transfer in the start window of its destination's driver (connected, read, the main loop not passed yet) waits, without a sign, and writes then" * doctest::test_suite("safety"))
{
    Runtime rt;
    struct Done {
        ~Done() { write_notices_clear(); transfers().clear(); drivers().stop_all(); }
    } done;
    const Value zero = Value::number(0, TagType::Int);
    Tag* t = tags().create("pipe", TagType::Int, &zero, false, 0, 0);
    Tag* src = tags().create("other", TagType::Int, &zero, false, 0, 0);
    auto p = std::make_unique<PipePlc>();
    PipePlc* plc = p.get();
    plc->set_name("plc");
    plc->down();
    drivers().add(std::move(p));
    plc->map(t);
    const json drivers_cfg = json::parse(R"([ { "name": "plc", "type": "modbus_tcp", "map": [ { "tag": "pipe" } ] } ])");
    const json defs = json::parse(R"([ { "name": "t", "from": "other", "to": "pipe" } ])");
    REQUIRE(transfers().load(&defs, &drivers_cfg, drivers()) == 1);
    src->set_number(7, nullptr);
    rt.pump();
    uint32_t now = 1000;
    plc->connected_not_read();
    transfers().poll(now += 100);                                      // (connected: the transfer waits for a read)
    plc->link_polled_for_test();
    transfers().poll(now += 100);                                      // read - but the driver takes writes from the next pass
    CHECK(transfers().items()[0].state == TransferState::DestWait);
    CHECK(t->get_number() == 0);
    CHECK(write_notices(millis(), 60000).empty());
    for(int i = 0; i < 3; i++) rt.pump();
    REQUIRE(plc->takes_writes());
    transfers().poll(now += 100);
    rt.pump();
    CHECK(t->get_number() == 0);                                       // (the PLC's: at the next read - #483)
    REQUIRE(plc->queue.size() == 1);
    CHECK(plc->queue[0].num == 7);
    CHECK(transfers().items()[0].state == TransferState::Ok);
}

// A script (tag.x = v) and --set write for the project, nobody touched: no level, and a script has no operation-log
// line per tag (the action that ran it has its "script" line). What the script got wrong - a tag it may not write, a
// value the tag does not take - is an error of the script; what the device decides (the row, the connection) is not:
// the tag keeps its value and the run goes on. Said once per tag and reason (an interval script writes again and
// again). Before the device was read since the start nothing goes to it: said in the log, without the sign.
TEST_CASE("write pipeline: a script and --set x every reason to refuse - refused: the tag as it was, the sign (not at the start), said once; a script errs only for the tag or the value" * doctest::test_suite("safety"))
{
    enum class Why { Allowed, Tag, Value, ReadOnly, WriteRanges, DoesNotFit, Offline, AtStart, ConnectedAtStart };
    const char* names[] = { "allowed", "a tag the runtime reports", "a value the tag does not take", "a read only row", "outside write_ranges",
                            "a value the address does not hold", "no connection (after the start)", "no connection, the start", "connected, not read yet since the start" };
    const hmltest::TempDir tmp("hml_write_pipeline_script");
    const fs::path dir = tmp.path();
    static std::vector<std::string> warned;
    for(const bool script : { true, false }) {
        for(Why why : { Why::Allowed, Why::Tag, Why::Value, Why::ReadOnly, Why::WriteRanges, Why::DoesNotFit, Why::Offline, Why::AtStart, Why::ConnectedAtStart }) {
            const std::string what = std::string(script ? "script, " : "--set, ") + names[static_cast<int>(why)];
            CAPTURE(what);
            Runtime rt;
            warned.clear();
            set_log_sink([](LogLevel, const std::string& m) { if(m.find("is not written") != std::string::npos) warned.push_back(m); });
            struct Done {
                ~Done() { set_log_sink(nullptr); write_notices_clear(); operation_log().clear(); scripts().clear(); drivers().stop_all(); }
            } done;
            const std::string name = why == Why::Tag ? "sys.alarm.pipe" : "pipe";
            const Value zero = Value::number(0, TagType::Int);
            Tag* t = tags().create(name, TagType::Int, &zero, true, 0, 100);
            REQUIRE(t);
            auto p = std::make_unique<PipePlc>();
            PipePlc* plc = p.get();
            plc->set_name("plc");
            plc->down();
            drivers().add(std::move(p));
            plc->map(t);
            if(why == Why::ReadOnly) plc->route[t] = WriteProblem::NotWritable;
            if(why == Why::WriteRanges) plc->route[t] = WriteProblem::NotAllowed;
            if(why == Why::DoesNotFit) plc->route[t] = WriteProblem::DoesNotFit;
            if(why == Why::ConnectedAtStart) plc->connected_not_read();
            else if(why != Why::AtStart) plc->up(rt);
            if(why == Why::Offline) plc->down();
            json oplog_cfg = json::object();
            REQUIRE(operation_log().load(&oplog_cfg, dir.string()));
            auto lines = [] { size_t n = 0; for(const Operation& op : operation_log().query()) n += op.kind == "write"; return n; };
            const size_t lines_before = lines();
            plc->queue.clear();
            write_notices_clear();
            const std::string value = why == Why::Value ? "500" : "7";

            bool ran = true;
            for(int i = 0; i < 3; i++) {                                    // (an interval script: again and again)
                if(script) ran = scripts().exec("tag['" + name + "'] = " + value, "s") && ran;
                else write_tag(*t, WriteInput::exact(Value::string(value)), { WriteFrom::CommandLine });
                rt.pump();
                if(!script) break;
            }
            const std::vector<WriteNotice> notices = write_notices(millis(), 60000);
            // the operation log: no line for a script's write; --set has one, written or refused
            CHECK(lines() == lines_before + (script ? 0 : 1));
            if(why == Why::Allowed) {
                CHECK(ran);
                CHECK(t->get_number() == 0);                                   // (the PLC's: at the next read - #483)
                CHECK(plc->queue.size() == (script ? 3u : 1u));                // (a write to a device is sent also when the tag holds it)
                for(const Value& v : plc->queue) CHECK(v.num == 7);
                CHECK(notices.empty());
                CHECK(warned.empty());
                continue;
            }
            CHECK(t->get_number() == 0);                                       // refused: the tag as it was
            CHECK(plc->queue.empty());
            CHECK(warned.size() == 1);                                         // said once, for every run
            if(script) {
                const bool errs = why == Why::Tag || why == Why::Value;        // what the script got wrong
                CHECK(ran == !errs);
                if(why == Why::Value) CHECK(scripts().last_error().find("tag 'pipe': 500 is outside 0 .. 100 - not written") != std::string::npos);
                if(why == Why::Tag) CHECK(scripts().last_error().find("reported by the runtime") != std::string::npos);
            }
            if(why == Why::DoesNotFit && !warned.empty()) CHECK(warned[0].find("'pipe' is not written: 'plc' cannot write it: 7 does not fit u2 (0 .. 3)") != std::string::npos);
            if(why == Why::AtStart || why == Why::ConnectedAtStart) {
                CHECK(notices.empty());                                        // the rule of the start: the log says it
                if(!warned.empty()) CHECK(warned[0].find("'plc' has not read its device since the start") != std::string::npos);
                continue;
            }
            REQUIRE(notices.size() == 1);
            CHECK(notices[0].tag == name);
            const WriteProblem want = why == Why::Tag || why == Why::ReadOnly ? WriteProblem::NotWritable
                                    : why == Why::WriteRanges ? WriteProblem::NotAllowed
                                    : why == Why::DoesNotFit ? WriteProblem::DoesNotFit
                                    : why == Why::Value ? WriteProblem::BadValue : WriteProblem::NotConnected;
            CHECK(notices[0].why == want);
            if(script && why == Why::Offline) {                                // said again after a write went through
                plc->up(rt);
                plc->queue.clear();
                CHECK(scripts().exec("tag.pipe = 8", "s"));
                rt.pump();
                plc->down();
                CHECK(scripts().exec("tag.pipe = 9", "s"));
                CHECK(t->get_number() == 0);                                   // (8 went to the PLC: the tag at the next read - #483)
                REQUIRE(plc->queue.size() == 1);
                CHECK(plc->queue[0].num == 8);
                CHECK(warned.size() == 2);
            }
        }
    }
}

TEST_CASE("write pipeline: a script's value is checked as every writer's - a number outside or a fraction for an int as a text is, the words of a bool in any case" * doctest::test_suite("usability"))
{
    Runtime rt;
    struct Done {
        ~Done() { write_notices_clear(); scripts().clear(); }
    } done;
    Tag* n = rt.tag("n", TagType::Int, 5, 0, 100);
    Tag* b = rt.tag("b", TagType::Bool, 0);
    for(const char* bad : { "tag.n = 120", "tag.n = '120'", "tag.n = 12.5", "tag.n = '12.5'", "tag.n = -1", "tag.n = 'x'" }) {
        CAPTURE(bad);
        CHECK_FALSE(scripts().exec(bad, "s"));
        CHECK(n->get_number() == 5);
    }
    CHECK(scripts().exec("tag.n = 100  tag.n = 50 / 2", "s"));              // (25.0: a whole number)
    CHECK(n->get_number() == 25);
    CHECK(scripts().exec("tag.b = 'TRUE'", "s"));                            // (was an error: only the lower case words)
    CHECK(b->get_number() == 1);
    CHECK(scripts().exec("tag.b = 'Off'", "s"));
    CHECK(b->get_number() == 0);
    CHECK_FALSE(scripts().exec("tag.b = 'yes'", "s"));
    CHECK(scripts().exec("local ok = pcall(function() tag.n = 1000 end)  tag.b = not ok", "s"));   // (pcall catches a refused value)
    CHECK(b->get_number() == 1);
    CHECK(n->get_number() == 25);
}

// From the network - an MQTT message on a subscribed topic, a write of an OPC UA client (their own threads): steps 2 - 6
// as for everybody, but nothing on the screen and nothing in the operation log - the person at the panel did nothing;
// the driver answers the peer (an OPC UA status: test_driver_opcua.cpp) or says it in the log once per topic
// (test_driver_mqtt.cpp). Here: the pipeline itself, x every reason.
TEST_CASE("write pipeline: MQTT in and the OPC UA server x every reason to refuse - refused: the tag as it was, where it stopped, no sign, no operation-log line" * doctest::test_suite("safety"))
{
    const hmltest::TempDir tmp("hml_write_pipeline_net");
    const fs::path dir = tmp.path();
    for(const WriteFrom from : { WriteFrom::Mqtt, WriteFrom::OpcUa }) {
        for(Reason reason : { Reason::Allowed, Reason::Tag, Reason::Value, Reason::ReadOnly, Reason::WriteRanges, Reason::DoesNotFit, Reason::Offline, Reason::NotReadYet }) {
            const std::string what = std::string(write_from_name(from)) + ", " + reason_name(reason);
            CAPTURE(what);
            Runtime rt;
            struct Done {
                ~Done() { write_notices_clear(); operation_log().clear(); drivers().stop_all(); }
            } done;
            const std::string name = reason == Reason::Tag ? "sys.alarm.pipe" : "pipe";
            const Value zero = Value::number(0, TagType::Int);
            Tag* t = tags().create(name, TagType::Int, &zero, true, 0, 100);
            REQUIRE(t);
            auto p = std::make_unique<PipePlc>();
            PipePlc* plc = p.get();
            plc->set_name("plc");
            plc->down();
            drivers().add(std::move(p));
            plc->map(t);
            if(reason == Reason::ReadOnly) plc->route[t] = WriteProblem::NotWritable;
            if(reason == Reason::WriteRanges) plc->route[t] = WriteProblem::NotAllowed;
            if(reason == Reason::DoesNotFit) plc->route[t] = WriteProblem::DoesNotFit;
            if(reason == Reason::NotReadYet) plc->connected_not_read();
            else if(reason != Reason::Offline) plc->up(rt);
            json oplog_cfg = json::object();
            REQUIRE(operation_log().load(&oplog_cfg, dir.string()));
            const size_t lines_before = operation_log().query().size();
            plc->queue.clear();
            write_notices_clear();

            const int peer = 0;                                               // (the driver: the write's source)
            const WriteResult r = write_tag(*t, WriteInput::exact(Value::number(reason == Reason::Value ? 500 : 7)), { from, &peer });
            rt.pump();
            CHECK(operation_log().query().size() == lines_before);           // outside access: not a person's operation
            CHECK(write_notices(millis(), 60000).empty());                    // the person at the panel did nothing
            if(reason == Reason::Allowed) {
                CHECK(r.ok());
                CHECK(t->get_number() == 0);                                  // (the PLC's: at the next read - #483)
                REQUIRE(plc->queue.size() == 1);
                CHECK(plc->queue[0].num == 7);
                continue;
            }
            CHECK(t->get_number() == 0);
            CHECK(plc->queue.empty());
            const WriteStep step = reason == Reason::Tag ? WriteStep::Tag : reason == Reason::Value ? WriteStep::Value
                                 : reason == Reason::ReadOnly || reason == Reason::WriteRanges || reason == Reason::DoesNotFit ? WriteStep::Route : WriteStep::Link;
            CHECK(r.step == step);
            if(step == WriteStep::Route) CHECK(r.problem == (reason == Reason::ReadOnly ? WriteProblem::NotWritable : reason == Reason::DoesNotFit ? WriteProblem::DoesNotFit : WriteProblem::NotAllowed));
            if(step == WriteStep::Link) CHECK(r.not_read == (reason == Reason::NotReadYet));   // (OPC UA: BadWaitingForInitialData / BadNoCommunication)
            CHECK_FALSE(r.why.empty());                                        // (the driver says it in the log)
        }
    }
}

// Step 4, the address (#452 BUG-3, BUG-10): every PLC driver the unit tests drive against a fake device answers "does
// it fit" from the function it encodes the value with - the row's type, its scale, a text's length, BCD. Asked before the
// tag changes, for every origin: the tag as it was, nothing queued, "Not sent: x (does not fit the address)" where a sign
// is shown (not for the network; a recipe / a transfer say it on their own). A value that fits goes on to the next step.
// (The drivers are made from their settings and not started: the route is asked before the link. The OPC UA client
// knows a node's type from its server only: test_driver_opcua_client.cpp; the send's own answer for a type learned
// then: test_driver_enip.cpp.)
TEST_CASE("write pipeline: a value the address does not hold - every PLC driver x every origin is refused before the tag changes, by the driver's own encode" * doctest::test_suite("safety"))
{
    struct Case { const char* tag; Value value; const char* why; };     // why: "" = it fits
    struct Plc { const char* type; json map; std::vector<Case> cases; };
    auto n = [](double v) { return Value::number(v); };
    const std::vector<Plc> plcs = {
        { "modbus_tcp", json::parse(R"([ { "tag": "w16", "area": "holding", "addr": 0 }, { "tag": "s16", "area": "holding", "addr": 1, "dtype": "s16" },
                                         { "tag": "sc", "area": "holding", "addr": 2, "scale": 0.1 }, { "tag": "c", "area": "coil", "addr": 0 } ])"),
          { { "w16", n(70000), "70000 does not fit u16 (0 .. 65535)" }, { "w16", n(-1), "-1 does not fit u16 (0 .. 65535)" }, { "w16", n(65535), "" },
            { "s16", n(40000), "40000 does not fit s16 (-32768 .. 32767)" }, { "s16", n(-32768), "" },
            { "sc", n(7000), "70000 does not fit u16 (0 .. 65535)" }, { "sc", n(6553), "" }, { "c", n(1), "" } } },
        { "modbus_rtu", json::parse(R"([ { "tag": "w16", "area": "holding", "addr": 0 }, { "tag": "s32", "area": "holding", "addr": 1, "dtype": "s32" } ])"),
          { { "w16", n(-5), "-5 does not fit u16 (0 .. 65535)" }, { "s32", n(3e9), "3000000000 does not fit s32" }, { "s32", n(-2147483648.0), "" } } },
        { "slmp", json::parse(R"([ { "tag": "w16", "addr": "D0", "dtype": "u16" }, { "tag": "sc", "addr": "D1", "dtype": "s16", "scale": 0.1 },
                                   { "tag": "txt", "addr": "D10", "dtype": "string", "length": 4 } ])"),
          { { "w16", n(70000), "70000 does not fit u16" }, { "w16", n(-1), "-1 does not fit u16" }, { "sc", n(4000), "40000 does not fit s16" }, { "sc", n(-3276), "" },
            { "txt", Value::string("ABCDE"), "the text has 5 characters, the address holds 4" }, { "txt", Value::string("ABCD"), "" } } },
        { "fins", json::parse(R"([ { "tag": "w16", "addr": "D0", "dtype": "u16" }, { "tag": "bcd", "addr": "D1", "dtype": "bcd16" },
                                   { "tag": "txt", "addr": "D10", "dtype": "string", "length": 4 } ])"),
          { { "w16", n(70000), "70000 does not fit u16" }, { "bcd", n(10000), "10000 does not fit into BCD (0..9999)" }, { "bcd", n(-1), "-1 does not fit into BCD" },
            { "bcd", n(9999), "" }, { "txt", Value::string("ABCDE"), "the text has 5 characters, the address holds 4" } } },
        { "s7", json::parse(R"([ { "tag": "w16", "addr": "DB1.DBW0", "dtype": "uint16" }, { "tag": "s16", "addr": "DB1.DBW2" }, { "tag": "b", "addr": "DB1.DBB4" },
                                 { "tag": "sc", "addr": "DB1.DBW6", "scale": 0.1 }, { "tag": "txt", "addr": "DB1.DBB10", "dtype": "string", "length": 4 } ])"),
          { { "w16", n(-1), "-1 does not fit u16" }, { "s16", n(40000), "40000 does not fit s16" }, { "b", n(300), "300 does not fit u8 (0 .. 255)" },
            { "sc", n(4000), "40000 does not fit s16" }, { "sc", n(3276), "" }, { "txt", Value::string("ABCDE"), "the text has 5 characters, the address holds 4" } } },
        { "enip", json::parse(R"([ { "tag": "w16", "addr": "W16", "dtype": "uint" }, { "tag": "s16", "addr": "S16", "dtype": "int" },
                                   { "tag": "sc", "addr": "Sc", "dtype": "int", "scale": 0.1 } ])"),
          { { "w16", n(70000), "70000 does not fit UINT (0 .. 65535)" }, { "w16", n(-1), "-1 does not fit UINT" }, { "s16", n(40000), "40000 does not fit INT" },
            { "sc", n(4000), "40000 does not fit INT" }, { "sc", n(-3276), "" } } },
    };
    const WriteFrom origins[] = { WriteFrom::Widget, WriteFrom::Action, WriteFrom::Release, WriteFrom::PopupSet, WriteFrom::DateTime, WriteFrom::Program,
                                  WriteFrom::Scanner, WriteFrom::Monitor, WriteFrom::Recipe, WriteFrom::Transfer, WriteFrom::Script, WriteFrom::CommandLine,
                                  WriteFrom::Mqtt, WriteFrom::OpcUa };
    for(const Plc& plc : plcs) {
        CAPTURE(plc.type);
        Runtime rt;
        struct Done {
            ~Done() { write_notices_clear(); drivers().stop_all(); }
        } done;
        for(const char* t : { "w16", "s16", "s32", "sc", "bcd", "b", "c" }) rt.tag(t, TagType::Int);
        rt.tag("txt", std::string(""));
        json cfg{ { "type", plc.type }, { "name", "plc" }, { "host", "127.0.0.1" }, { "port", 1 }, { "map", plc.map } };
        std::unique_ptr<Driver> d = plc.type == std::string("modbus_tcp") ? make_modbus_tcp_driver(cfg) : plc.type == std::string("modbus_rtu") ? make_modbus_rtu_driver(cfg)
                                  : plc.type == std::string("slmp") ? make_slmp_driver(cfg) : plc.type == std::string("fins") ? make_fins_driver(cfg)
                                  : plc.type == std::string("s7") ? make_s7_driver(cfg) : make_enip_driver(cfg);
        REQUIRE(d);
        d->set_name("plc");
        for(const auto& row : plc.map) tags().find(row["tag"].get<std::string>())->set_device_driver("plc");
        drivers().add(std::move(d));
        for(const Case& c : plc.cases) {
            Tag* t = tags().find(c.tag);
            CAPTURE(c.tag);
            CAPTURE(c.value.format());
            for(const WriteFrom from : origins) {
                CAPTURE(write_from_name(from));
                const WriteResult r = write_check(*t, WriteInput::exact(c.value), { from });
                if(!*c.why) {                                            // it fits: on to the link (the driver is not connected)
                    CHECK(r.step == WriteStep::Link);
                    continue;
                }
                CHECK(r.step == WriteStep::Route);
                CHECK(r.problem == WriteProblem::DoesNotFit);
                CHECK(r.why.find("'plc' cannot write it: ") == 0);
                CHECK(r.why.find(c.why) != std::string::npos);
                if(from == WriteFrom::Recipe || from == WriteFrom::Transfer) continue;     // (write_check first, then write_tag: above)
                const Value before = t->get();
                write_notices_clear();
                const WriteResult w = write_tag(*t, WriteInput::exact(c.value), { from });
                CHECK(w.step == WriteStep::Route);
                CHECK(t->get().format() == before.format());              // the tag as it was
                const std::vector<WriteNotice> notices = write_notices(millis(), 60000);
                if(write_from_network(from)) { CHECK(notices.empty()); continue; }      // (the peer is answered)
                REQUIRE(notices.size() == 1);
                CHECK(notices[0].why == WriteProblem::DoesNotFit);
                CHECK_FALSE(notices[0].lasting);                          // (also a held button's OFF: nothing was sent - BUG-3)
            }
        }
    }
}

// The driver a write goes to is read by other threads (the drivers' own; until #483 also the MQTT and OPC UA server
// threads through write_tag - they queue now, network_writes.hpp) while the UI thread sets it again (a load, Driver
// Apply: mark_device_drivers). A tag's drivers are one value replaced as a whole - never a string read
// while it is written, and never "no driver" between the old and the new (a PLC tag would take the write unchecked).
TEST_CASE("write pipeline: the network threads write while the drivers of the tags are set again - no half state, never no driver" * doctest::test_suite("safety"))
{
    Runtime rt;
    struct Done {
        ~Done() { write_notices_clear(); drivers().stop_all(); }
    } done;
    const Value zero = Value::number(0, TagType::Int);
    Tag* t = tags().create("pipe", TagType::Int, &zero, true, 0, 100);
    REQUIRE(t);
    auto p = std::make_unique<PipePlc>();
    PipePlc* plc = p.get();
    plc->set_name("plc");
    plc->down();                                                  // (a write that reaches "plc" is refused: no connection)
    drivers().add(std::move(p));
    // two projects that both give the tag to "plc" (Driver Apply moved the row) - and an MQTT subscribe that feeds it
    const json a = json::parse(R"([ { "type": "modbus_tcp", "name": "plc", "map": [ { "tag": "pipe", "addr": 1 } ] },
                                    { "type": "mqtt", "name": "mq", "subscribe": [ "pipe" ] } ])");
    const json b = json::parse(R"([ { "type": "modbus_tcp", "name": "plc", "map": [ { "tag": "pipe", "addr": 7 } ] } ])");
    mark_device_drivers(&a);
    REQUIRE(t->write_driver() == "plc");
    std::atomic<bool> stop{ false };
    std::atomic<int> writes{ 0 }, taken{ 0 };
    auto peer = [&](WriteFrom from) {
        for(int i = 0; !stop; i++) {
            const WriteResult r = write_tag(*t, WriteInput::exact(Value::number(i % 100, TagType::Int)), { from, &stop });
            if(r.ok()) taken++;                                   // (only with no driver: "plc" is down)
            (void)t->device_driver();
            writes++;
        }
    };
    std::thread mqtt(peer, WriteFrom::Mqtt), opcua(peer, WriteFrom::OpcUa);
    for(int i = 0; i < 3000 || writes < 2000; i++) mark_device_drivers(i % 2 ? &a : &b);
    stop = true;
    mqtt.join();
    opcua.join();
    CHECK(writes > 0);
    CHECK(taken == 0);
    CHECK(t->write_driver() == "plc");
    mark_device_drivers(nullptr);
    CHECK(t->write_driver().empty());
}

namespace {
// A driver of a PLC type whose link still says -1, "no connection to lose": what one is only while it is being made
// (Driver's own value, before the constructor says 0) - or what memory that is no driver any more read as (#475). The
// medium test "a write from the network while the drivers start ..." took a write through it on CI.
class HalfMadePlc final : public Driver {
public:
    const char* type() const override { return "modbus_tcp"; }
    bool start() override { return true; }
    void stop() override {}
};
} // namespace

TEST_CASE("write pipeline: a tag of a PLC driver whose link says -1 is refused - -1 means no link for a simulation or a server only" * doctest::test_suite("safety"))
{
    Runtime rt;
    struct Done {
        ~Done() { write_notices_clear(); drivers().stop_all(); }
    } done;
    const Value zero = Value::number(0, TagType::Int);
    Tag* t = tags().create("pipe", TagType::Int, &zero, true, 0, 100);
    REQUIRE(t);
    auto p = std::make_unique<HalfMadePlc>();
    p->set_name("plc");
    REQUIRE(p->link_state() == -1);
    drivers().add(std::move(p));
    t->set_device_driver("plc");
    for(const WriteFrom from : { WriteFrom::Mqtt, WriteFrom::OpcUa, WriteFrom::Widget, WriteFrom::Script }) {
        CAPTURE(write_from_name(from));
        const WriteResult r = write_tag(*t, WriteInput::exact(Value::number(5, TagType::Int)), { from, &rt });
        CHECK_FALSE(r.ok());
        CHECK(r.step == WriteStep::Link);
        CHECK(r.problem == WriteProblem::NotConnected);
        CHECK(t->get_number() == 0);
        CHECK_FALSE(write_check(*t, WriteInput::exact(Value::number(5, TagType::Int)), { from, &rt }).ok());
    }
    // (a driver of a type without a link - here PipePlc, "fake" - with -1 still takes the write: nothing to lose)
    auto q = std::make_unique<PipePlc>();
    q->set_name("nolink");
    REQUIRE(q->link_state() == -1);
    PipePlc* nolink = q.get();
    drivers().add(std::move(q));
    nolink->map(t);
    CHECK(write_tag(*t, WriteInput::exact(Value::number(6, TagType::Int)), { WriteFrom::Mqtt, &rt }).ok());
    rt.pump();
    CHECK(t->get_number() == 0);                                  // (the tag shows what is read - #483: it showed 6, never sent)
    CHECK(nolink->queue.empty());                                 // (Driver::accept_write: no connection)
}

// ---- writes from the network: queued on the network thread, written by the UI thread (network_writes.hpp, #483)

namespace {
// A PLC that is connected and read; what it is handed goes to `sent` (with the thread that handed it), which outlives
// it (stop_all destroys it)
class SinkPlc final : public Driver {
public:
    explicit SinkPlc(std::vector<Value>* sent, std::vector<std::thread::id>* on = nullptr) : sent_(sent), on_(on) {}
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    bool link_polls_cyclically() const override { return true; }
    std::optional<WriteProblem> write_route(const Tag&, const Value&, std::string*) const override
    {
        if(on_) on_->push_back(std::this_thread::get_id());       // (asked by write_tag: on the thread that writes)
        return std::nullopt;
    }
    void map(Tag* t)
    {
        t->set_device_driver(name());
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this && accept_write(tag, v)) sent_->push_back(v); }, true);
    }
    void up(Runtime& rt) { link_set(true); link_polled(); for(int i = 0; i < 3; i++) rt.pump(); }
private:
    std::vector<Value>* sent_;
    std::vector<std::thread::id>* on_;
};

// A network driver that posts a write while the drivers are stopped (stop_all stops the last one first)
class PostsWhileStopping final : public Driver {
public:
    const char* type() const override { return "sim"; }
    bool start() override { return true; }
    void stop() override
    {
        if(tag) *queued = network_writes().post(this, *tag, Value::number(7, TagType::Int), { WriteFrom::Mqtt, this }, {}, lost) != nullptr;
    }
    Tag* tag = nullptr;
    NetworkWrites::Lost* lost = nullptr;
    bool* queued = nullptr;                                     // (outlives it: stop_all destroys it)
};
} // namespace

TEST_CASE("network writes: written by the UI thread, in the order they came - not on the network thread" * doctest::test_suite("safety"))
{
    Runtime rt;
    struct Done {
        ~Done() { write_notices_clear(); drivers().stop_all(); }
    } done;
    const Value zero = Value::number(0, TagType::Int);
    Tag* t = tags().create("pipe", TagType::Int, &zero, true, 0, 1000);
    REQUIRE(t);
    std::vector<Value> sent;
    std::vector<std::thread::id> on;
    auto p = std::make_unique<SinkPlc>(&sent, &on);
    SinkPlc* plc = p.get();
    plc->set_name("plc");
    drivers().add(std::move(p));
    plc->map(t);
    plc->up(rt);
    on.clear();
    // two peers (an MQTT driver, the OPC UA server) post 1 .. 300 each, while the UI thread runs the queue
    std::atomic<int> posted{ 0 };
    std::vector<int> results_a, results_b;
    auto peer = [&](int base, std::vector<int>* results) {
        for(int i = 1; i <= 300; i++) {
            while(network_writes().waiting() > NetworkWrites::kLimit / 2) std::this_thread::yield();   // (not a flood: nothing dropped)
            while(!network_writes().post(nullptr, *t, Value::number(base + i, TagType::Int), { WriteFrom::Mqtt, results },
                                         [results, i](const WriteResult& r) { if(r.ok()) results->push_back(i); })) std::this_thread::yield();
            posted++;
        }
    };
    std::thread a(peer, 0, &results_a), b(peer, 500, &results_b);
    while(posted < 600 || network_writes().waiting() > 0) rt.pump();
    a.join();
    b.join();
    rt.pump();
    // every write ran on this thread (the UI thread), each peer's in its order
    REQUIRE(on.size() >= 600);
    for(const std::thread::id id : on) CHECK(id == std::this_thread::get_id());
    REQUIRE(results_a.size() == 300);
    REQUIRE(results_b.size() == 300);
    for(int i = 0; i < 300; i++) { CHECK(results_a[i] == i + 1); CHECK(results_b[i] == i + 1); }
    // ... and the PLC got each peer's values in that order (a value written twice in one pass: the newest - dispatch)
    int last_a = 0, last_b = 0;
    for(const Value& v : sent) {
        const int n = static_cast<int>(v.num);
        if(n > 500) { CHECK(n - 500 > last_b); last_b = n - 500; }
        else { CHECK(n > last_a); last_a = n; }
    }
    CHECK(network_writes().waiting() == 0);
}

TEST_CASE("network writes: what waits when the drivers stop is dropped - never written, never to the drivers started next" * doctest::test_suite("safety"))
{
    Runtime rt;
    struct Done {
        ~Done() { write_notices_clear(); drivers().stop_all(); }
    } done;
    const Value zero = Value::number(0, TagType::Int);
    Tag* t = tags().create("pipe", TagType::Int, &zero, true, 0, 100);
    REQUIRE(t);
    std::vector<Value> sent;
    auto start = [&] {
        auto p = std::make_unique<SinkPlc>(&sent);
        SinkPlc* plc = p.get();
        plc->set_name("plc");
        drivers().add(std::move(p));
        plc->map(t);
        plc->up(rt);
        return plc;
    };
    start();
    // waiting (the UI thread has not taken them yet) when a reload / Driver Apply / the exit stops the drivers
    int done_calls = 0;
    for(int i = 1; i <= 5; i++)
        REQUIRE(network_writes().post(nullptr, *t, Value::number(i, TagType::Int), { WriteFrom::Mqtt, &rt }, [&](const WriteResult&) { done_calls++; }));
    REQUIRE(network_writes().waiting() == 5);
    // one that comes while they are stopped (a network driver stopped last posts in its stop) is not queued
    NetworkWrites::Lost lost = NetworkWrites::Lost::None;
    auto w = std::make_unique<PostsWhileStopping>();
    PostsWhileStopping* writer = w.get();
    writer->set_name("net");
    writer->tag = t;
    writer->lost = &lost;
    bool queued = true;
    writer->queued = &queued;
    drivers().add(std::move(w));
    drivers().stop_all();
    CHECK_FALSE(queued);
    CHECK(lost == NetworkWrites::Lost::Stopping);
    CHECK(network_writes().waiting() == 0);
    start();                                                      // (the drivers started next)
    for(int i = 0; i < 3; i++) rt.pump();
    CHECK(done_calls == 0);                                       // never written
    CHECK(t->get_number() == 0);
    CHECK(sent.empty());
    // open again: a write that comes now is written
    REQUIRE(network_writes().post(nullptr, *t, Value::number(9, TagType::Int), { WriteFrom::Mqtt, &rt }));
    rt.pump();
    CHECK(t->get_number() == 0);                                  // (the PLC's: at the next read - #483)
    REQUIRE(sent.size() == 1);
    CHECK(sent[0].num == 9);
}

TEST_CASE("network writes: a waiter not taken in time is cancelled - never written after its answer" * doctest::test_suite("safety"))
{
    Runtime rt;
    struct Done {
        ~Done() { write_notices_clear(); drivers().stop_all(); }
    } done;
    const Value zero = Value::number(0, TagType::Int);
    Tag* t = tags().create("pipe", TagType::Int, &zero, true, 0, 100);
    REQUIRE(t);
    std::vector<Value> sent;
    auto p = std::make_unique<SinkPlc>(&sent);
    SinkPlc* plc = p.get();
    plc->set_name("plc");
    drivers().add(std::move(p));
    plc->map(t);
    plc->up(rt);
    // the UI thread does not run the queue (held up): the waiter gives up, and what it gave up is not written later
    std::optional<WriteResult> answer = WriteResult{};
    NetworkWrites::Lost lost = NetworkWrites::Lost::None;
    std::thread peer([&] {
        auto e = network_writes().post(nullptr, *t, Value::number(5, TagType::Int), { WriteFrom::OpcUa, &rt });
        answer = network_writes().wait(e, 200, &lost);
    });
    peer.join();
    CHECK_FALSE(answer);
    CHECK(lost == NetworkWrites::Lost::TimedOut);
    CHECK(network_writes().waiting() == 0);
    rt.pump();
    CHECK(t->get_number() == 0);
    CHECK(sent.empty());
    // the poster stops while it waits (its "running" false): given up at once, not written
    std::atomic<bool> running{ true };
    std::thread stopping([&] {
        auto e = network_writes().post(nullptr, *t, Value::number(6, TagType::Int), { WriteFrom::OpcUa, &rt });
        answer = network_writes().wait(e, 60000, &lost, &running);
    });
    while(network_writes().waiting() == 0) std::this_thread::yield();
    const uint32_t t0 = millis();
    running = false;
    stopping.join();
    CHECK(millis() - t0 < 1000);
    CHECK_FALSE(answer);
    CHECK(lost == NetworkWrites::Lost::Stopping);
    rt.pump();
    CHECK(t->get_number() == 0);
    // taken in time: the pipeline's result
    std::thread taken([&] {
        auto e = network_writes().post(nullptr, *t, Value::number(500, TagType::Int), { WriteFrom::OpcUa, &rt });
        answer = network_writes().wait(e, 60000, &lost);
    });
    while(network_writes().waiting() == 0) std::this_thread::yield();
    rt.pump();
    taken.join();
    REQUIRE(answer);
    CHECK(answer->step == WriteStep::Value);                     // (outside the limits: refused by the pipeline)
}

TEST_CASE("network writes: a flood - at most 1024 wait, past that the newest value of each tag: the last command wins, counted and said in the system log" * doctest::test_suite("safety"))
{
    static std::mutex mu;
    static std::vector<std::string> lines;
    lines.clear();
    set_log_sink([](LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(mu); lines.push_back(m); });
    auto said = [](const std::string& part) {
        std::lock_guard<std::mutex> l(mu);
        return std::any_of(lines.begin(), lines.end(), [&](const std::string& m) { return m.find(part) != std::string::npos; });
    };
    Runtime rt;
    struct Done {
        ~Done() { set_log_sink(nullptr); write_notices_clear(); drivers().stop_all(); }
    } done;
    const Value zero = Value::number(0, TagType::Int);
    Tag* t = tags().create("pipe", TagType::Int, &zero, true, 0, 100000);
    Tag* other = tags().create("other", TagType::Int, &zero, true, 0, 100);
    REQUIRE(t);
    REQUIRE(other);
    network_writes().reset_said_for_tests();                      // (an earlier test's flood within the last second: #593)
    const uint64_t dropped_before = network_writes().dropped();
    std::vector<std::pair<Tag*, int>> written;                    // (in the order the UI thread wrote them)
    auto post = [&](Tag* tag, int v) {
        NetworkWrites::Lost lost = NetworkWrites::Lost::None;
        const bool queued = network_writes().post(nullptr, *tag, Value::number(v, TagType::Int), { WriteFrom::Mqtt, &rt },
                                                  [&written, tag, v](const WriteResult& r) { if(r.ok()) written.push_back({ tag, v }); }, &lost) != nullptr;
        CHECK(lost == NetworkWrites::Lost::None);
        return queued;
    };
    // a burst of 5000 MQTT messages to one tag, after one to another tag (the broker sent them in one go)
    int queued = post(other, 7) ? 1 : 0;
    for(int i = 0; i < 5000; i++) queued += post(t, i) ? 1 : 0;
    CHECK(queued == 5001);                                        // (each one taken: an older one gave its place)
    CHECK(network_writes().waiting() == NetworkWrites::kLimit);
    CHECK(network_writes().dropped() - dropped_before == 5001 - NetworkWrites::kLimit);
    rt.pump();
    CHECK(t->get_number() == 4999);                               // the last command wins (it ended 4956: the newest were dropped)
    CHECK(other->get_number() == 7);                              // (another tag's write was kept)
    REQUIRE(written.size() == NetworkWrites::kLimit);
    CHECK(written.front().first == other);                        // ... in the order they came
    for(size_t i = 2; i < written.size(); i++) CHECK(written[i].second > written[i - 1].second);
    CHECK(said("network writes: 3977 merged or refused"));
    CHECK(network_writes().waiting() == 0);
}


TEST_CASE("network writes: a flood never pushes out a write of another tag - an older write of a tag written twice gives its place, else the new one is refused (#526 Q6-1)" * doctest::test_suite("safety"))
{
    Runtime rt;
    struct Done {
        ~Done() { write_notices_clear(); drivers().stop_all(); }
    } done;
    const Value zero = Value::number(0, TagType::Int);
    std::vector<Tag*> many;
    for(size_t i = 0; i <= NetworkWrites::kLimit; i++) {
        many.push_back(tags().create("flood" + std::to_string(i), TagType::Int, &zero, true, 0, 100000));
        REQUIRE(many.back());
    }
    std::vector<std::pair<Tag*, int>> written;
    auto post = [&](Tag* tag, int v, NetworkWrites::Lost* lost) {
        return network_writes().post(nullptr, *tag, Value::number(v, TagType::Int), { WriteFrom::Mqtt, &rt },
                                     [&written, tag, v](const WriteResult& r) { if(r.ok()) written.push_back({ tag, v }); }, lost) != nullptr;
    };
    NetworkWrites::Lost lost = NetworkWrites::Lost::None;
    SUBCASE("1024 tags wait, one write each: a write of a new tag is refused, the 1024 are all written") {
        for(size_t i = 0; i < NetworkWrites::kLimit; i++) REQUIRE(post(many[i], 1, &lost));
        CHECK_FALSE(post(many[NetworkWrites::kLimit], 1, &lost));
        CHECK(lost == NetworkWrites::Lost::Full);
        rt.pump();
        CHECK(written.size() == NetworkWrites::kLimit);                    // (0.14.0: the first tag's write was pushed out)
        CHECK(many[0]->get_number() == 1);
        CHECK(many[NetworkWrites::kLimit]->get_number() == 0);
    }
    SUBCASE("a tag written once, then another tag 1023 times: a new tag takes the place of the oldest write of the twice written one") {
        Tag* once = many[0];
        Tag* burst = many[1];
        Tag* fresh = many[2];
        REQUIRE(post(once, 7, &lost));
        for(int i = 0; i < int(NetworkWrites::kLimit) - 1; i++) REQUIRE(post(burst, i, &lost));
        REQUIRE(post(fresh, 9, &lost));
        CHECK(lost == NetworkWrites::Lost::None);
        rt.pump();
        CHECK(once->get_number() == 7);                                     // (0.14.0: pushed out, never written)
        CHECK(fresh->get_number() == 9);
        CHECK(burst->get_number() == int(NetworkWrites::kLimit) - 2);       // (its last write kept)
        REQUIRE(!written.empty());
        CHECK(written.front().first == once);                               // (in the order they came)
        CHECK(written.back().first == fresh);
    }
    CHECK(network_writes().waiting() == 0);
}
