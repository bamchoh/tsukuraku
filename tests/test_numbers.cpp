// Review 5 (issue #434), the numbers:
//   FR1   a number is text in ONE place (util.hpp number_text): never rounded to six digits, never "1e+06" - on the
//         screens, in what is sent, stored and exported; and OK on a field nobody typed into writes nothing
//   SAF7  what comes from outside as a text or a number is checked in ONE place (Tag::fit / Tag::from_text) by every
//         writer: a fraction for an int tag, out of range, not a number - refused, and said
//   SAF8  System > Tags and the tags a popup sets do not write while the tag's device is away
//   SAF9  a value a dropdown, a roller or a colour map does not know is not shown as one they know
//   FR14  --check takes "alarms": {} for alarms;  FR19  opening the keypad logs no "Deprecated" of LVGL
#include <doctest.h>
#include "check.hpp"
#include "data_log.hpp"
#include "driver.hpp"
#include "jsonutil.hpp"
#include "locale_fmt.hpp"
#include "logdb.hpp"
#include "lvgl_fixture.hpp"
#include "operation_log.hpp"
#include "project.hpp"
#include "recipe.hpp"
#include "scanner.hpp"
#include "script.hpp"
#include "system_i18n.hpp"
#include "system_settings.hpp"
#include "ui.hpp"
#include "util.hpp"
#include "write_watch.hpp"
#include "temp_dir.hpp"

#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

json J(const char* text) { return json::parse(text); }

struct TempDir {
    hmltest::TempDir tmp{ "hml_numbers_test" };
    fs::path dir = tmp.path();
    TempDir()
    {
        fs::create_directories(dir / "screens");
    }
    ~TempDir()
    {
        project().stop_logs();
        recipes().clear();
        operation_log().clear();
    }
    std::string base() const { return dir.generic_string(); }
    std::string file(const std::string& rel) const { return (dir / rel).generic_string(); }
    void write(const std::string& rel, const std::string& text) const { std::ofstream f(dir / rel, std::ios::binary); f << text; }
};

std::string read_all(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// the numbers of the finding: what each is as text
struct Case { double v; const char* text; };
const Case kCases[] = {
    { 1e6, "1000000" }, { 1234567, "1234567" }, { 123456.7, "123456.7" }, { 0.1 + 0.2, "0.30000000000000004" },
    { 1e15, "1000000000000000" }, { 1e21, "1e+21" }, { -0.0, "0" }, { 16777217, "16777217" },
    { 9007199254740993.0, "9007199254740992" },            // (a double has no ...993: what the tag holds, in full)
    { 20.5, "20.5" }, { 3, "3" }, { -12.5, "-12.5" }, { 0.1, "0.1" }, { 1234567.891, "1234567.891" }, { 100000.5, "100000.5" },
    { 0.000001, "0.000001" }, { 0.0000001, "1e-07" }, { 1e20, "100000000000000000000" }, { -1e21, "-1e+21" }, { 1.5e300, "1.5e+300" },
    { 0.1234567, "0.1234567" }, { 999999, "999999" }, { 12345678901.0, "12345678901" },
};

lv_obj_t* screen_of(const char* name, const char* children)
{
    json scr = { { "name", name }, { "scrollable", false }, { "children", J(children) } };
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen(name, "none"));
    return s;
}
// the widgets the JSON defined (LVGL keeps the list of a dropdown as one more child of the screen)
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
std::string note()
{
    return lv_obj_get_child_count(lv_layer_top()) ? lv_label_get_text(lv_obj_get_child(lv_layer_top(), -1)) : "";
}

std::vector<std::string>& said() { static std::vector<std::string> s; return s; }
struct LogCapture {
    LogCapture() { said().clear(); set_log_sink([](LogLevel, const std::string& m) { said().push_back(m); }); }
    ~LogCapture() { set_log_sink(nullptr); }
    static bool has(const std::string& part)
    {
        for(const std::string& m : said()) if(m.find(part) != std::string::npos) return true;
        return false;
    }
};

// a PLC that is there or away, and counts what it is given to write
class FakePlc final : public Driver {
public:
    explicit FakePlc(const char* name) { set_name(name); link_set(false); }
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    void link(bool on) { link_set(on); }
    // a PLC that takes what it is written and is read at it at once (a tag it reads shows what is read: #483)
    void holds(Tag* t)
    {
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { if(src != this && accept_write(tag, v)) tag.set_from_device(v, this); }, true);
    }
};

} // namespace

// ================================================================ FR1: a number as text

TEST_CASE("numbers: number_text is the shortest text that reads back the same, in full, without an exponent below 1e21" * doctest::test_suite("functional suitability"))
{
    for(const Case& c : kCases) {
        CAPTURE(c.text);
        CHECK(number_text(c.v) == c.text);
        if(std::string(c.text) != "0") CHECK(std::strtod(number_text(c.v).c_str(), nullptr) == c.v);
    }
    CHECK(number_text(std::numeric_limits<double>::quiet_NaN()) == "nan");
    CHECK(number_text(std::numeric_limits<double>::infinity()) == "inf");
    CHECK(number_text(-std::numeric_limits<double>::infinity()) == "-inf");
    // every double reads back as itself
    std::mt19937_64 rng(5);
    for(int i = 0; i < 20000; i++) {
        const uint64_t bits = rng();
        double d;
        std::memcpy(&d, &bits, sizeof d);
        if(!std::isfinite(d)) continue;
        const std::string t = number_text(d);
        if(std::strtod(t.c_str(), nullptr) != d) FAIL_CHECK("does not read back: " << t);
        if(std::fabs(d) >= 1e-6 && std::fabs(d) < 1e21 && t.find('e') != std::string::npos) FAIL_CHECK("an exponent: " << t);
        if(!parse_number(t)) FAIL_CHECK("parse_number does not take " << t);
    }
    // an int tag: every digit
    CHECK(whole_number_text(1e6) == "1000000");
    CHECK(whole_number_text(-1234567) == "-1234567");
    CHECK(whole_number_text(9007199254740992.0) == "9007199254740992");
    CHECK(whole_number_text(1e15) == "1000000000000000");
    // what a screen shows of a float: 15 digits - the noise of binary arithmetic is not a value
    CHECK(number_text(shown_number(0.1 + 0.2)) == "0.3");
    CHECK(number_text(shown_number(3 * 0.1)) == "0.3");
    CHECK(number_text(shown_number(1234567.891)) == "1234567.891");
    CHECK(number_text(shown_number(123456.7)) == "123456.7");
    CHECK(number_text(shown_number(1e21)) == "1e+21");
}

TEST_CASE("numbers: a 32 bit float of a device is the number it stands for (20.1, not 20.100000381469727) and goes back as the same float" * doctest::test_suite("functional suitability"))
{
    CHECK(float32_number(20.1f) == 20.1);
    CHECK(float32_number(0.1f) == 0.1);
    CHECK(float32_number(-1234.5f) == -1234.5);
    CHECK(number_text(float32_number(123456.7f)) == "123456.7");
    CHECK(float32_number(16777216.0f) == 16777216.0);          // (16777217 is not a float: the PLC holds ...216)
    CHECK(static_cast<float>(16777217.0) == 16777216.0f);
    CHECK(float32_number(1.5f) == 1.5);
    CHECK(float32_number(0.0f) == 0.0);
    CHECK(number_text(float32_number(3.4028235e38f)) == "3.4028235e+38");
    std::mt19937 rng(7);
    for(int i = 0; i < 20000; i++) {
        const uint32_t bits = rng();
        float f;
        std::memcpy(&f, &bits, sizeof f);
        if(!std::isfinite(f)) continue;
        if(static_cast<float>(float32_number(f)) != f) FAIL_CHECK("not the same float again: " << number_text(f));
    }
}

TEST_CASE("numbers: Value::format - an int tag is a whole number in full, a float the shortest text; a format of the project decides as before" * doctest::test_suite("functional suitability"))
{
    for(const Case& c : kCases) {
        CAPTURE(c.text);
        CHECK(Value::number(c.v).format() == c.text);                       // what is sent, stored, written
    }
    CHECK(Value::number(1e6, TagType::Int).format() == "1000000");
    CHECK(Value::number(1234567, TagType::Int).format() == "1234567");
    CHECK(Value::number(-1234567, TagType::Int).format() == "-1234567");
    CHECK(Value::number(9007199254740992.0, TagType::Int).format() == "9007199254740992");
    CHECK(Value::number(1e15, TagType::Int).format() == "1000000000000000");
    CHECK(Value::number(0.1 + 0.2).shown() == "0.3");                       // a screen
    CHECK(Value::number(0.1 + 0.2).format() == "0.30000000000000004");
    CHECK(Value::number(1234567.891).shown() == "1234567.891");
    // an explicit format is what it was
    CHECK(Value::number(123456.7).format("%.1f") == "123456.7");
    CHECK(Value::number(123456.7).format("%g") == "123457");
    CHECK(Value::number(0.15).shown("%.1f") == Value::number(0.15).format("%.1f"));
    CHECK(Value::number(20.5).format("%.2f C") == "20.50 C");
    // the other texts made of a number
    CHECK(jscalar_to_string(json(1e6)) == "1000000");
    CHECK(jscalar_to_string(json(1234567.891)) == "1234567.891");
    CHECK(jscalar_to_string(json(12345678901LL)) == "12345678901");
    CHECK(LogCell(1234567.891).str() == "1234567.891");                     // the cells of every CSV export
    CHECK(LogCell(0.1 + 0.2).str() == "0.30000000000000004");
    CHECK(LogCell(20.5).str() == "20.5");
}

TEST_CASE("numbers: a float goes into a string tag, a transfer, the alarm value and the logs with every digit" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Tag* s = rt.tag("s", std::string(""));
    for(const Case& c : kCases) {
        s->set(Value::number(c.v), nullptr);                                // (what a transfer float -> string does)
        CHECK(s->get().str == c.text);
    }
    s->set(Value::number(1e6, TagType::Int), nullptr);
    CHECK(s->get().str == "1000000");
    // and a text that was made of a number reads back as that number
    Tag* f = rt.tag("f", TagType::Float, 0);
    for(const Case& c : kCases) {
        const auto v = f->from_text(Value::number(c.v).format());
        REQUIRE(v);
        CHECK(v->num == c.v);
    }
}

TEST_CASE("numbers: the data log's CSV has the digits the database holds (it was cut at ten)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    TempDir t;
    Tag* big = rt.tag("big", TagType::Float, 1234567.891);
    Tag* sum = rt.tag("sum", TagType::Float, 0.1 + 0.2);
    Tag* n = rt.tag("n", TagType::Int, 12345678901.0);
    json cfg = J(R"~({ "groups": [ { "name": "g", "trigger": "manual", "tags": ["big", "sum", "n"] } ] })~");
    REQUIRE(data_log().load(&cfg, t.base()) == 1);
    REQUIRE(data_log().sample("g"));
    big->set_number(12345678.125, nullptr);
    sum->set_number(1e21, nullptr);
    n->set_number(1e15, nullptr);
    REQUIRE(data_log().sample("g"));
    const std::string csv = t.file("g.csv");
    REQUIRE(data_log().export_csv("g", csv) == 2);
    const std::string text = read_all(csv);
    CHECK(text.find(",1234567.891,0.30000000000000004,12345678901\r\n") != std::string::npos);
    CHECK(text.find(",12345678.125,1e+21,1000000000000000\r\n") != std::string::npos);
}

TEST_CASE("numbers on a screen: a label, a numeric display and a text field show an int tag in full and a float unrounded; a format stays" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Tag* i = rt.tag("i", TagType::Int, 1000000);
    Tag* f = rt.tag("f", TagType::Float, 123456.7);
    rt.tag("tenths", TagType::Int, 3);
    lv_obj_t* s = screen_of("n", R"json([
        { "type": "label", "bind": "i" },
        { "type": "numeric_display", "bind": "i" },
        { "type": "numeric_display", "bind": "i", "input": true },
        { "type": "textarea", "one_line": true, "bind": "i" },
        { "type": "label", "bind": "f" },
        { "type": "numeric_display", "bind": "f" },
        { "type": "numeric_display", "bind": "f", "decimals": 1 },
        { "type": "label", "bind": { "text": { "tag": "f", "format": "%.0f rpm" } } },
        { "type": "numeric_display", "bind": { "value": { "tag": "tenths", "scale": 0.1 } } },
        { "type": "label", "bind": { "text": { "tag": "tenths", "scale": 0.1 } } }
    ])json");
    auto text = [&](int32_t k) -> std::string {
        lv_obj_t* o = lv_obj_get_child(s, k);
        return lv_obj_check_type(o, &lv_textarea_class) ? lv_textarea_get_text(o) : lv_label_get_text(o);
    };
    CHECK(text(0) == "1000000");
    CHECK(text(1) == "1000000");                            // (was 1e+06)
    CHECK(text(2) == "1000000");
    CHECK(text(3) == "1000000");
    CHECK(text(4) == "123456.7");                           // (was 123457)
    CHECK(text(5) == "123456.7");
    CHECK(text(6) == "123456.7");
    CHECK(text(7) == "123457 rpm");                         // a format of the project: as before
    CHECK(text(8) == "0.3");                                // 3 * 0.1 is 0.30000000000000004: not on a screen
    CHECK(text(9) == "0.3");
    struct Shown { double v; const char* as_int; const char* as_float; };
    for(const Shown& c : { Shown{ 1234567, "1234567", "1234567" }, Shown{ 1e15, "1000000000000000", "1000000000000000" },
                           Shown{ 16777217, "16777217", "16777217" }, Shown{ 9007199254740992.0, "9007199254740992", "9.00719925474099e+15" },
                           Shown{ 20.5, "21", "20.5" }, Shown{ 3, "3", "3" }, Shown{ 1e21, nullptr, "1e+21" },
                           Shown{ 0.1 + 0.2, nullptr, "0.3" }, Shown{ 1234567.891, nullptr, "1234567.891" }, Shown{ -0.0, "0", "0" } }) {
        CAPTURE(c.as_float);
        if(c.as_int) i->set_number(c.v, nullptr);
        f->set_number(c.v, nullptr);
        rt.pump();
        if(c.as_int) { CHECK(text(0) == c.as_int); CHECK(text(1) == c.as_int); CHECK(text(2) == c.as_int); CHECK(text(3) == c.as_int); }
        // (a float above 2^53 is shown at 15 digits, and then in full: what is shown is a number a person reads)
        if(std::string(c.as_float) == "9.00719925474099e+15") { CHECK(text(4) == "9007199254740990"); CHECK(text(5) == "9007199254740990"); }
        else { CHECK(text(4) == c.as_float); CHECK(text(5) == c.as_float); }
    }
    // the decimal sign of the locale, on the screen only
    json loc = J(R"({ "decimal": "," })");
    set_display_locale(&loc);
    f->set_number(1234567.25, nullptr);
    rt.pump();
    CHECK(text(4) == "1234567,25");
    CHECK(text(5) == "1234567,25");
    CHECK(f->get().format() == "1234567.25");
    set_display_locale(nullptr);
    ui().unload_all();
}

TEST_CASE("an input field that is confirmed without anything typed writes nothing - not the rounded text it shows - and the operation log has no entry" * doctest::test_suite("safety"))
{
    Runtime rt;
    TempDir t;
    Tag* fd = rt.tag("fd", TagType::Float, 0.15);
    Tag* big = rt.tag("big", TagType::Float, 1234567.891);
    Tag* name = rt.tag("name", std::string("abc"));
    json cfg = J(R"~({})~");
    REQUIRE(operation_log().load(&cfg, t.base()));
    int writes = 0;
    for(Tag* tag : { fd, big, name }) tag->subscribe(SubGroup::Driver, [&](Tag&, const Value&, const void*) { writes++; }, true);
    lv_obj_t* s = screen_of("in", R"json([
        { "type": "numeric_display", "bind": "fd", "input": true, "decimals": 1 },
        { "type": "numeric_display", "bind": "big", "input": true, "format": "%g" },
        { "type": "text_display", "bind": "name", "input": true, "max_length": 2 },
        { "type": "numeric_display", "bind": { "value": { "tag": "big", "scale": 0.001 } }, "input": true, "decimals": 0 },
        { "type": "keyboard" }
    ])json");
    rt.advance(50);
    rt.pump();
    writes = 0;
    lv_obj_t* f0 = lv_obj_get_child(s, 0);
    CHECK(std::string(lv_textarea_get_text(f0)) == "0.1");                 // (what "decimals": 1 shows of 0.15; MSVC and glibc agree on 0.1)
    // a tap and OK - the number pad's OK, Enter of a keyboard: the same event
    for(int32_t k = 0; k < 4; k++) {
        lv_obj_t* ta = lv_obj_get_child(s, k);
        lv_obj_send_event(ta, LV_EVENT_FOCUSED, nullptr);                   // (not a pointer: the whole text is selected)
        lv_obj_send_event(ta, LV_EVENT_READY, nullptr);
        rt.advance(20);
    }
    CHECK(fd->get_number() == 0.15);                                        // (was 0.1)
    CHECK(big->get_number() == 1234567.891);                                // (was 1234570, and 1235000 through the scaled field)
    CHECK(name->get().str == "abc");
    CHECK(writes == 0);
    CHECK(operation_log().query().empty());
    CHECK(note() == "");
    // typed: written - also the very text the field showed
    lv_obj_send_event(f0, LV_EVENT_FOCUSED, nullptr);
    lv_textarea_add_text(f0, "0.1");                                        // (the first key replaces what was selected)
    CHECK(std::string(lv_textarea_get_text(f0)) == "0.1");
    lv_obj_send_event(f0, LV_EVENT_READY, nullptr);
    rt.advance(20);
    CHECK(fd->get_number() == 0.1);
    CHECK(writes == 1);
    REQUIRE(operation_log().query().size() == 1);
    CHECK(operation_log().query().back().old_value == "0.15");
    CHECK(operation_log().query().back().new_value == "0.1");
    // ... and after that write the field is not "typed" any more
    lv_obj_send_event(f0, LV_EVENT_FOCUSED, nullptr);
    fd->set_number(0.25, nullptr);
    rt.pump();
    writes = 0;
    lv_obj_send_event(f0, LV_EVENT_READY, nullptr);
    rt.advance(20);
    CHECK(fd->get_number() == 0.25);
    CHECK(writes == 0);
    // "Clear" and OK: nothing typed, nothing written (as before); backspace is typing
    lv_obj_t* f1 = lv_obj_get_child(s, 1);
    lv_obj_send_event(f1, LV_EVENT_FOCUSED, nullptr);
    lv_textarea_set_text(f1, "");
    lv_obj_send_event(f1, LV_EVENT_READY, nullptr);
    rt.advance(20);
    CHECK(big->get_number() == 1234567.891);
    // a number typed with every digit arrives with every digit, and the log has it so
    lv_obj_send_event(f1, LV_EVENT_FOCUSED, nullptr);
    lv_textarea_add_text(f1, "7654321.125");
    lv_obj_send_event(f1, LV_EVENT_READY, nullptr);
    rt.advance(20);
    CHECK(big->get_number() == 7654321.125);
    CHECK(operation_log().query().back().new_value == "7654321.125");
    CHECK(operation_log().query().back().old_value == "1234567.891");
    ui().unload_all();
}

// ================================================================ SAF7: one check for every writer

TEST_CASE("Tag::fit / from_text: a fraction for an int tag, out of range, not a number - each refused with its reason" * doctest::test_suite("safety"))
{
    Runtime rt;
    Tag* i = rt.tag("i", TagType::Int, 5, 0, 100);
    Tag* f = rt.tag("f", TagType::Float, 1, -10, 10);
    Tag* b = rt.tag("b", TagType::Bool, 0);
    Tag* s = rt.tag("s", std::string(""));
    Tag* wide = rt.tag("wide", TagType::Int, 0);
    std::string why;
    ValueFit fit = ValueFit::Ok;
    CHECK_FALSE(i->from_text("12.7", &fit, &why));
    CHECK(fit == ValueFit::NotWhole);
    CHECK(why == "12.7 is not a whole number");
    CHECK_FALSE(i->from_text("120", &fit, &why));
    CHECK(fit == ValueFit::OutOfRange);
    CHECK(why == "120 is outside 0 .. 100");
    CHECK_FALSE(i->from_text("-1", &fit, &why));
    CHECK(fit == ValueFit::OutOfRange);
    for(const char* bad : { "abc", "", "-", "1.2.3", "12abc", "nan", "inf", "0x10", "1,5" }) {
        CAPTURE(bad);
        CHECK_FALSE(i->from_text(bad, &fit, &why));
        CHECK(fit == ValueFit::NotAValue);
        CHECK(why.find("is not a number") != std::string::npos);
        CHECK_FALSE(f->from_text(bad, &fit, &why));
        CHECK(fit == ValueFit::NotAValue);
    }
    for(const char* good : { "12", " 12 ", "12.0", "1.2e1", "+12" }) {
        CAPTURE(good);
        const auto v = i->from_text(good, &fit, &why);
        REQUIRE(v);
        CHECK(v->num == 12);
        CHECK(fit == ValueFit::Ok);
        CHECK(why.empty());
    }
    CHECK(f->from_text("2.5"));
    CHECK_FALSE(f->from_text("10.5", &fit, &why));
    CHECK(fit == ValueFit::OutOfRange);
    CHECK_FALSE(wide->from_text("1e19", &fit, &why));                       // more than an int tag holds
    CHECK(fit == ValueFit::OutOfRange);
    CHECK(wide->from_text("1000000000000000"));
    CHECK(b->from_text("true"));
    CHECK(b->from_text("off"));
    CHECK_FALSE(b->from_text("2", &fit, &why));
    CHECK(fit == ValueFit::NotAValue);
    CHECK(s->from_text("anything 12.7"));
    // a value that is a number already (a client of the OPC UA server, a recipe)
    CHECK(i->fit(Value::number(12.7), &why) == ValueFit::NotWhole);
    CHECK(i->fit(Value::number(12)) == ValueFit::Ok);
    CHECK(i->fit(Value::number(std::nan(""))) == ValueFit::NotAValue);
    CHECK(i->fit(Value::string("12")) == ValueFit::NotAValue);
    CHECK(f->fit(Value::number(std::numeric_limits<double>::infinity())) == ValueFit::NotAValue);
    CHECK(s->fit(Value::number(1)) == ValueFit::Ok);
}

TEST_CASE("every writer of a typed or a sent text refuses a fraction for an int tag, a number out of range and what is no number - and says so" * doctest::test_suite("safety"))
{
    Runtime rt;
    TempDir t;
    Tag* i = rt.tag("i", TagType::Int, 5, 0, 100);
    rt.tag("txt", std::string(""));
    int writes = 0;
    i->subscribe(SubGroup::Driver, [&](Tag&, const Value&, const void*) { writes++; }, true);
    struct Bad { const char* text; const char* said; };
    const Bad bad[] = { { "12.7", "whole number" }, { "120", "outside" }, { "1.2.3", "not a" } };

    SUBCASE("a number field and a text field of a screen") {
        lv_obj_t* s = screen_of("w", R"json([ { "type": "numeric_display", "bind": "i", "input": true },
                                              { "type": "text_display", "bind": "i", "input": true },
                                              { "type": "textarea", "one_line": true, "bind": "i" } ])json");
        rt.advance(50);
        for(int32_t field = 0; field < 3; field++)
            for(const Bad& b : bad) {
                CAPTURE(field); CAPTURE(b.text);
                lv_obj_t* ta = lv_obj_get_child(s, field);
                lv_textarea_set_text(ta, "");
                lv_textarea_add_text(ta, b.text);
                if(field < 2) lv_obj_send_event(ta, LV_EVENT_READY, nullptr);
                rt.advance(20);
                CHECK(i->get_number() == 5);
                CHECK(note().find("Not written") != std::string::npos);     // (a red note beside the field)
                rt.advance(4500);                                           // (the note goes by itself)
                CHECK(note() == "");
            }
        CHECK(writes == 0);
        lv_obj_t* ta = lv_obj_get_child(s, 0);
        lv_textarea_set_text(ta, "");
        lv_textarea_add_text(ta, "12");
        lv_obj_send_event(ta, LV_EVENT_READY, nullptr);
        rt.advance(20);
        CHECK(i->get_number() == 12);
        ui().unload_all();
    }
    SUBCASE("System > Tags") {
        SystemSettings& sys = system_settings();
        sys.add_page(make_monitor_page());
        sys.create_tags();
        auto text = [](const char* key) { return tags().find(std::string("sys.monitor.") + key)->get().format(); };
        auto type = [](const char* key, const char* value) { TagGuardPass person; tags().find(std::string("sys.monitor.") + key)->set_string(value, nullptr); };
        type("filter", "i");
        sys.command("monitor", "find");
        sys.command("monitor", "select", "1");
        REQUIRE(text("sel_name").rfind("i ", 0) == 0);
        for(const Bad& b : bad) {
            CAPTURE(b.text);
            type("value", b.text);
            sys.command("monitor", "write");
            CHECK(i->get_number() == 5);                                    // (12.7 was written as 13)
            CHECK(text("status").find(b.said) != std::string::npos);
            CHECK(tags().find("sys.monitor.status_kind")->get_number() == 2);   // amber: not "written" in green
        }
        CHECK(writes == 0);
        type("value", "12");
        sys.command("monitor", "write");
        CHECK(i->get_number() == 12);
        CHECK(text("status") == "i = 12");
    }
    SUBCASE("a scanned code") {
        const json cfg = J(R"({ "tag": "i" })");
        scanner().configure(&cfg);
        auto scan = [&](const char* code) { scanner().scanned(code); };
        for(const Bad& b : bad) {
            CAPTURE(b.text);
            LogCapture log;
            scan(b.text);
            CHECK(tags().find("sys.scan.code")->get().str == b.text);
            CHECK(i->get_number() == 5);
            CHECK(LogCapture::has("not written"));
        }
        CHECK(writes == 0);
        scan("12");
        CHECK(i->get_number() == 12);
        scanner().clear();
    }
    SUBCASE("a recipe: a value typed into the table, a row of an imported file") {
        json cfg = J(R"~({ "level": 0, "books": [ { "name": "p", "items": ["i"], "recipes": [ { "name": "A", "values": { "i": 7 } } ] } ] })~");
        REQUIRE(recipes().load(&cfg, t.base()) == 1);
        for(const Bad& b : bad) {
            CAPTURE(b.text);
            CHECK(recipes().set_value("p", "A", "i", b.text) != "");
            CHECK(recipes().recipe("p", "A")->values.at("i").num == 7);
            t.write("in.csv", std::string("name,i\nB,") + b.text + "\n");
            std::string err;
            CHECK(recipes().import_csv("p", t.file("in.csv"), &err) == -1);
            CHECK(err.find(b.said) != std::string::npos);
        }
        CHECK(recipes().set_value("p", "A", "i", "12") == "");
        CHECK(recipes().write("p", "A") == "");
        CHECK(i->get_number() == 12);
    }
    SUBCASE("a script that writes a text") {
        for(const Bad& b : bad) {
            CAPTURE(b.text);
            CHECK_FALSE(scripts().exec(std::string("tag.i = '") + b.text + "'", "t"));
            CHECK(scripts().last_error().find(b.said) != std::string::npos);
            CHECK(i->get_number() == 5);
        }
        CHECK(writes == 0);
        CHECK(scripts().exec("tag.i = '12'", "t"));
        CHECK(i->get_number() == 12);
        CHECK_FALSE(scripts().exec("tag.i = 12.7", "t"));                   // a number is checked as a text is (it was rounded - #452 BUG-6)
        CHECK(scripts().last_error().find("12.7 is not a whole number") != std::string::npos);
        CHECK(i->get_number() == 12);
        CHECK(scripts().exec("tag.i = 26 / 2", "t"));                        // (13.0: a whole number)
        CHECK(i->get_number() == 13);
    }
}

// ================================================================ SAF8: System > Tags, popup "set" while the PLC is away

TEST_CASE("System > Tags while the PLC is away: nothing is written, the page says so (not \"written\"), the values are grey, the log has no write" * doctest::test_suite("safety"))
{
    Runtime rt;
    TempDir t;
    Tag* c = rt.tag("c_tog", TagType::Bool, 1);
    Tag* sp = rt.tag("sp", TagType::Int, 40);
    Tag* local = rt.tag("zlocal", TagType::Int, 1);
    auto p = std::make_unique<FakePlc>("plc");
    FakePlc* plc = p.get();
    drivers().add(std::move(p));
    for(Tag* tag : { c, sp }) tag->set_device_driver("plc");
    int writes = 0;
    for(Tag* tag : { c, sp }) tag->subscribe(SubGroup::Driver, [&](Tag&, const Value&, const void*) { writes++; }, true);
    json cfg = J(R"~({})~");
    REQUIRE(operation_log().load(&cfg, t.base()));
    write_notices_clear();
    SystemSettings& sys = system_settings();
    sys.add_page(make_monitor_page());
    sys.create_tags();
    auto text = [](const char* key) { return tags().find(std::string("sys.monitor.") + key)->get().format(); };
    auto on = [](const char* key) { return tags().find(std::string("sys.monitor.") + key)->get_number() != 0; };
    auto type = [](const char* key, const char* value) { TagGuardPass person; tags().find(std::string("sys.monitor.") + key)->set_string(value, nullptr); };
    REQUIRE(text("r1") == "c_tog");
    REQUIRE(text("r3") == "zlocal");
    CHECK(on("s1"));                                                        // away: the values of the PLC are grey
    CHECK(on("s2"));
    CHECK_FALSE(on("s3"));                                                  // (a tag of the HMI is not)
    sys.command("monitor", "select", "1");
    CHECK(on("sel_stale"));
    sys.command("monitor", "set", "false");
    CHECK(c->get_number() == 1);                                            // (was false, and "c_tog = false" in green)
    CHECK(text("status") == sys_text("Not written: no connection to the device."));
    CHECK(tags().find("sys.monitor.status_kind")->get_number() == 2);
    sys.command("monitor", "select", "2");
    type("value", "55");
    sys.command("monitor", "write");
    CHECK(sp->get_number() == 40);
    CHECK(writes == 0);
    bool noticed = false;
    for(const WriteNotice& n : write_notices(millis(), 60000)) noticed = noticed || (n.tag == "sp" && n.why == WriteProblem::NotConnected);
    CHECK(noticed);                                                         // the badge "Not sent: sp (no connection)"
    for(const Operation& op : operation_log().query()) {
        CHECK(op.kind == "monitor");                                        // (a refusal, not "monitor c_tog true -> false")
        CHECK(op.new_value == "(not written: no connection)");
    }
    CHECK(operation_log().query().size() == 2);
    // a tag of the HMI is written as ever; and the PLC's when it is back
    sys.command("monitor", "select", "3");
    type("value", "9");
    sys.command("monitor", "write");
    CHECK(local->get_number() == 9);
    plc->link(true);
    REQUIRE(rt.wait_writable());                                            // (connected and read once: write_tag.hpp, step 5)
    sys.command("monitor", "select", "1");
    CHECK_FALSE(on("s1"));
    CHECK_FALSE(on("sel_stale"));
    sys.command("monitor", "set", "false");
    CHECK(c->get_number() == 1);                                            // (sent: the PLC's value until it is read - #483)
    CHECK(text("status") == "c_tog = false");                               // (what was written)
    for(const char* lang : { "ja", "de", "zh" }) CHECK(sys_text_known("Not written: no connection to the device.", lang));
    // the buttons that write are red, all three
    for(const PageAction& a : sys.page("monitor")->actions()) { CAPTURE(a.text); CHECK(a.kind == PageAction::Kind::Danger); }
    write_notices_clear();
    drivers().stop_all();
}

TEST_CASE("popup: the tags it sets are not written while their device is away" * doctest::test_suite("safety"))
{
    Runtime rt;
    Tag* unit = rt.tag("unit", TagType::Int, 1);
    Tag* local = rt.tag("local", TagType::Int, 1);
    auto p = std::make_unique<FakePlc>("plc");
    FakePlc* plc = p.get();
    drivers().add(std::move(p));
    unit->set_device_driver("plc");
    plc->holds(unit);
    write_notices_clear();
    REQUIRE(ui().build_screen(J(R"~({ "name": "detail", "popup": true, "w": 200, "h": 100, "children": [ { "type": "label", "text": "d" } ] })~"), ""));
    lv_obj_t* s = screen_of("main", R"json([ { "type": "button", "on_click": { "action": "popup", "screen": "detail", "set": { "unit": 2, "local": 2 } } } ])json");
    lv_obj_send_event(lv_obj_get_child(s, 0), LV_EVENT_CLICKED, nullptr);
    rt.advance(20);
    CHECK(unit->get_number() == 1);                                         // (was 2 on the HMI, 1 in the PLC)
    CHECK(local->get_number() == 2);
    bool noticed = false;
    for(const WriteNotice& n : write_notices(millis(), 60000)) noticed = noticed || (n.tag == "unit" && n.why == WriteProblem::NotConnected);
    CHECK(noticed);
    plc->link(true);
    REQUIRE(rt.wait_writable());                                // (and read once: before that it is not written either - #452 BUG-9)
    ui().run_actions(J(R"({ "action": "close" })"));
    lv_obj_send_event(lv_obj_get_child(s, 0), LV_EVENT_CLICKED, nullptr);
    rt.advance(20);
    rt.pump();                                                              // (written, and read at it: #483)
    CHECK(unit->get_number() == 2);
    write_notices_clear();
    ui().unload_all();
    drivers().stop_all();
}

// ================================================================ SAF9: a value the widget does not know

TEST_CASE("a dropdown and a roller show \"? (7)\" for a value that is none of their options - not the last or the first option" * doctest::test_suite("safety"))
{
    Runtime rt;
    Tag* v = rt.tag("v", TagType::Int, 1);
    Tag* opts = rt.tag("opts", std::string("Stop\nSlow\nFast"));
    int writes = 0;
    v->subscribe(SubGroup::Driver, [&](Tag&, const Value&, const void*) { writes++; }, true);
    lv_obj_t* s = screen_of("st", R"json([
        { "type": "dropdown", "options": ["Stop", "Slow", "Fast"], "bind": { "value": "v" } },
        { "type": "roller", "options": ["Stop", "Slow", "Fast"], "bind": { "value": "v" } },
        { "type": "roller", "options": ["x"], "bind": { "value": "v", "options": "opts" } },
        { "type": "roller", "options": ["Stop", "Slow", "Fast"], "infinite": true, "bind": { "value": "v" } }
    ])json");
    lv_obj_t* ro3 = nth(s, 3);                                              // (it holds its list several times over)
    lv_obj_t* dd = nth(s, 0);
    lv_obj_t* ro = nth(s, 1);
    lv_obj_t* ro2 = nth(s, 2);
    auto dd_text = [&] { char b[64] = ""; const char* t = lv_dropdown_get_text(dd); if(t) return std::string(t); lv_dropdown_get_selected_str(dd, b, sizeof b); return std::string(b); };
    auto ro_text = [&](lv_obj_t* r) { char b[64] = ""; lv_roller_get_selected_str(r, b, sizeof b); return std::string(b); };
    CHECK(dd_text() == "Slow");
    CHECK(ro_text(ro) == "Slow");
    CHECK(ro_text(ro2) == "Slow");
    for(const double unknown : { 7.0, -1.0, 3.0, 65535.0 }) {
        CAPTURE(unknown);
        v->set_number(unknown, nullptr);
        rt.pump();
        const std::string want = "? (" + number_text(unknown) + ")";
        CHECK(dd_text() == want);                                           // (7 was "Fast", -1 was "Stop")
        CHECK(ro_text(ro) == want);
        CHECK(ro_text(ro2) == want);
        CHECK(lv_roller_get_option_count(ro) == 4);                         // one entry more, however often
        CHECK(ro_text(ro3) == want);
        CHECK(lv_roller_get_option_count(ro3) == 4);
    }
    // rolling to the "?" entry writes nothing
    writes = 0;
    lv_obj_send_event(ro, LV_EVENT_VALUE_CHANGED, nullptr);
    rt.pump();
    CHECK(writes == 0);
    CHECK(v->get_number() == 65535);
    // new options while the value is unknown: still unknown; with options that have it: known
    opts->set_string("A\nB", nullptr);
    rt.pump();
    CHECK(ro_text(ro2) == "? (65535)");
    CHECK(lv_roller_get_option_count(ro2) == 3);
    v->set_number(2, nullptr);
    rt.pump();
    CHECK(dd_text() == "Fast");
    CHECK(ro_text(ro) == "Fast");
    CHECK(lv_roller_get_option_count(ro) == 3);                             // the "?" entry is gone
    CHECK(ro_text(ro3) == "Fast");
    CHECK(lv_roller_get_option_count(ro3) == 3);
    CHECK(ro_text(ro2) == "? (2)");
    opts->set_string("A\nB\nC", nullptr);
    rt.pump();
    CHECK(ro_text(ro2) == "C");
    CHECK(lv_roller_get_option_count(ro2) == 3);
    // a choice made while "?" is shown is written, and the list shows the choice
    v->set_number(9, nullptr);
    rt.pump();
    CHECK(dd_text() == "? (9)");
    lv_dropdown_set_selected(dd, 0);
    lv_obj_send_event(dd, LV_EVENT_VALUE_CHANGED, nullptr);
    rt.pump();
    CHECK(v->get_number() == 0);
    CHECK(dd_text() == "Stop");
    CHECK(ro_text(ro) == "Stop");
    v->set_number(9, nullptr);
    rt.pump();
    lv_roller_set_selected(ro, 1, LV_ANIM_OFF);
    lv_obj_send_event(ro, LV_EVENT_VALUE_CHANGED, nullptr);
    rt.pump();
    CHECK(v->get_number() == 1);
    CHECK(ro_text(ro) == "Slow");
    CHECK(lv_roller_get_option_count(ro) == 3);
    ui().unload_all();
}

TEST_CASE("a colour map without \"default\": a value it does not know gives the widget its own colour back, not the colour of the value before" * doctest::test_suite("safety"))
{
    Runtime rt;
    Tag* v = rt.tag("v", TagType::Int, 0);
    lv_obj_t* s = screen_of("cm", R"json([
        { "type": "panel", "style": { "bg_color": "#2e7d32" }, "bind": { "bg_color": { "tag": "v", "map": { "0": "#00ff00", "1": "#f9a825", "2": "#c62828" } } } },
        { "type": "label", "text": "x", "style": { "text_color": "#123456" }, "bind": { "text_color": { "tag": "v", "map": { "1": "#ff0000" } } } },
        { "type": "panel", "style": { "border_width": 2 }, "bind": { "border_color": { "tag": "v", "map": { "1": "#ff0000" } } } },
        { "type": "panel", "bind": { "bg_color": { "tag": "v", "map": { "1": "#ff0000" } } } },
        { "type": "panel", "style": { "bg_color": "#000000" }, "bind": { "bg_color": { "tag": "v", "map": { "1": "#ff0000", "default": "#555555" } } } }
    ])json");
    auto bg = [&](int32_t k) { return lv_color_to_u32(lv_obj_get_style_bg_color(lv_obj_get_child(s, k), LV_PART_MAIN)) & 0xffffff; };
    auto fg = [&](int32_t k) { return lv_color_to_u32(lv_obj_get_style_text_color(lv_obj_get_child(s, k), LV_PART_MAIN)) & 0xffffff; };
    auto border = [&](int32_t k) { return lv_color_to_u32(lv_obj_get_style_border_color(lv_obj_get_child(s, k), LV_PART_MAIN)) & 0xffffff; };
    const uint32_t theme_bg = bg(3), theme_border = border(2);              // (v = 0 is not in their maps: the theme's)
    const lv_opa_t theme_opa = lv_obj_get_style_bg_opa(lv_obj_get_child(s, 3), LV_PART_MAIN);
    CHECK(bg(0) == 0x00ff00);
    CHECK(fg(1) == 0x123456);
    CHECK(bg(4) == 0x555555);
    v->set_number(1, nullptr);
    rt.pump();
    CHECK(bg(0) == 0xf9a825);
    CHECK(fg(1) == 0xff0000);
    CHECK(border(2) == 0xff0000);
    CHECK(bg(3) == 0xff0000);
    CHECK(bg(4) == 0xff0000);
    v->set_number(7, nullptr);                                              // nobody knows 7
    rt.pump();
    CHECK(bg(0) == 0x2e7d32);                                               // (stayed yellow: "running")
    CHECK(fg(1) == 0x123456);
    CHECK(border(2) == theme_border);
    CHECK(bg(3) == theme_bg);
    CHECK(lv_obj_get_style_bg_opa(lv_obj_get_child(s, 3), LV_PART_MAIN) == theme_opa);
    CHECK(bg(4) == 0x555555);                                               // a "default" is what it was
    v->set_number(2, nullptr);
    rt.pump();
    CHECK(bg(0) == 0xc62828);
    ui().unload_all();
}

TEST_CASE("check: a colour map on a number or a text tag without \"default\" is said; a bool's is not; \"alarms\": {} is alarms" * doctest::test_suite("safety"))
{
    TempDir t;
    t.write("project.json", R"json({ "start_screen": "a", "alarms": {},
        "tags": [ { "name": "st", "type": "int" }, { "name": "on", "type": "bool" }, { "name": "mode", "type": "string" } ],
        "screens": [ { "name": "a", "children": [
            { "type": "panel", "bind": { "bg_color": { "tag": "st", "map": { "0": "#2e7d32", "1": "#f9a825" } } } },
            { "type": "label", "text": "x", "bind": { "text_color": { "tag": "mode", "map": { "auto": "#2e7d32" } } } },
            { "type": "panel", "bind": { "bg_color": { "tag": "st", "map": { "0": "#2e7d32", "default": "#555555" } } } },
            { "type": "panel", "bind": { "bg_color": { "tag": "on", "map": { "true": "#2e7d32" } } } },
            { "type": "label", "bind": { "text": { "tag": "st", "map": { "0": "Stop" } } } },
            { "type": "alarm_banner" } ] } ] })json");
    std::vector<std::string> lines;
    for(const CheckProblem& p : check_project(t.file("project.json"))) lines.push_back(p.line());
    for(const std::string& l : lines) MESSAGE(l);
    auto count = [&](const std::string& part) { int n = 0; for(const std::string& l : lines) if(l.find(part) != std::string::npos) n++; return n; };
    CHECK(count("the map has no \"default\"") == 2);
    CHECK(count("children[0] (panel): bind.bg_color: the map has no \"default\"") == 1);
    CHECK(count("children[1] (label): bind.text_color: the map has no \"default\"") == 1);
    CHECK(count("no \"alarms\"") == 0);                                     // (FR14: "alarms": {} has the runtime's own alarms)
    CHECK(lines.size() == 2);
    // without the section the banner is still said
    t.write("project.json", R"json({ "start_screen": "a", "screens": [ { "name": "a", "children": [ { "type": "alarm_banner" } ] } ] })json");
    lines.clear();
    for(const CheckProblem& p : check_project(t.file("project.json"))) lines.push_back(p.line());
    CHECK(count("the project has no \"alarms\"") == 1);
}

// ================================================================ FR19

namespace {
std::vector<std::string>& lvgl_said() { static std::vector<std::string> s; return s; }
}

TEST_CASE("the keypad opens (with the range in its band) without a \"Deprecated\" warning of LVGL in the log" * doctest::test_suite("maintainability"))
{
    Runtime rt;
    rt.tag("sp", TagType::Int, 5, 0, 100);
    lv_obj_t* s = screen_of("kp", R"json([ { "type": "numeric_display", "bind": "sp", "input": true }, { "type": "button", "text": "b" }, { "type": "keyboard" } ])json");
    rt.advance(50);
    lvgl_said().clear();
    lv_log_register_print_cb([](lv_log_level_t, const char* buf) { lvgl_said().push_back(buf); });
    lv_obj_t* ta = lv_obj_get_child(s, 0);
    lv_obj_send_event(ta, LV_EVENT_FOCUSED, nullptr);                       // the keypad opens, the range is shown
    rt.advance(50);
    lv_obj_t* kb = nullptr;
    for(uint32_t i = 0; i < lv_obj_get_child_count(s); i++)
        if(lv_obj_check_type(lv_obj_get_child(s, static_cast<int32_t>(i)), &lv_keyboard_class)) kb = lv_obj_get_child(s, static_cast<int32_t>(i));
    REQUIRE(kb);
    CHECK(keyboard_band_text(kb, 2).find("0 - 100") != std::string::npos);
    lv_obj_send_event(ta, LV_EVENT_CANCEL, nullptr);
    rt.advance(50);
    lv_log_register_print_cb(nullptr);
    for(const std::string& m : lvgl_said()) { CAPTURE(m); CHECK(m.find("eprecated") == std::string::npos); }
    ui().unload_all();
}
