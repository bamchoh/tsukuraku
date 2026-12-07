#include <doctest.h>
#include <limits>
#include "tag.hpp"
#include "util.hpp"

#include <string>
#include <vector>

using namespace hml;

// ---------------------------------------------------------------- types

TEST_CASE("type_from_name is case-insensitive and knows the aliases")
{
    CHECK(type_from_name("bool", TagType::String) == TagType::Bool);
    CHECK(type_from_name("Boolean", TagType::String) == TagType::Bool);
    CHECK(type_from_name("INT", TagType::String) == TagType::Int);
    CHECK(type_from_name("integer", TagType::String) == TagType::Int);
    CHECK(type_from_name("float", TagType::String) == TagType::Float);
    CHECK(type_from_name("Real", TagType::String) == TagType::Float);
    CHECK(type_from_name("number", TagType::String) == TagType::Float);
    CHECK(type_from_name("string", TagType::Int) == TagType::String);
    CHECK(type_from_name("TEXT", TagType::Int) == TagType::String);

    SUBCASE("unknown names fall back to the default") {
        CHECK(type_from_name("double", TagType::Int) == TagType::Int);
        CHECK(type_from_name("", TagType::Bool) == TagType::Bool);
    }
}

TEST_CASE("type_name round-trips through type_from_name")
{
    for(TagType t : { TagType::Bool, TagType::Int, TagType::Float, TagType::String }) {
        CHECK(type_from_name(type_name(t), TagType::Float) == t);
    }
    CHECK(std::string(type_name(TagType::Bool)) == "bool");
    CHECK(std::string(type_name(TagType::String)) == "string");
}

// ---------------------------------------------------------------- Value

TEST_CASE("Value::as_number and truthy")
{
    CHECK(Value::number(2.5).as_number() == doctest::Approx(2.5));
    CHECK(Value::string("3.5").as_number() == doctest::Approx(3.5));
    CHECK(Value::string("abc").as_number() == doctest::Approx(0));
    CHECK(Value::string("").as_number() == doctest::Approx(0));

    CHECK(Value::number(1).truthy());
    CHECK(Value::number(-0.5).truthy());
    CHECK_FALSE(Value::number(0).truthy());
    CHECK(Value::string("x").truthy());
    CHECK(Value::string("0").truthy());        // any non-empty string is truthy
    CHECK_FALSE(Value::string("").truthy());
}

TEST_CASE("Value::format with an empty format uses a per-type default")
{
    CHECK(Value::number(1, TagType::Bool).format() == "true");
    CHECK(Value::number(0, TagType::Bool).format() == "false");
    CHECK(Value::number(42, TagType::Int).format() == "42");
    CHECK(Value::number(-7, TagType::Int).format() == "-7");
    CHECK(Value::number(2.5, TagType::Float).format() == "2.5");
    CHECK(Value::number(3.0, TagType::Float).format() == "3");
    CHECK(Value::string("hello").format() == "hello");
}

TEST_CASE("Value::format with printf-style formats")
{
    Value f = Value::number(2.56, TagType::Float);

    SUBCASE("integer conversions round to nearest") {
        CHECK(f.format("%d") == "3");
        CHECK(Value::number(2.4).format("%d") == "2");
        CHECK(Value::number(-2.6).format("%i") == "-3");
        CHECK(Value::number(42).format("%05d") == "00042");
        CHECK(Value::number(42).format("%+d") == "+42");
    }
    SUBCASE("length modifiers written by the user are ignored") {
        CHECK(Value::number(42).format("%ld") == "42");
        CHECK(Value::number(42).format("%lld") == "42");
        CHECK(Value::number(42).format("%hd") == "42");
    }
    SUBCASE("hex / octal / unsigned") {
        CHECK(Value::number(255).format("%x") == "ff");
        CHECK(Value::number(255).format("%X") == "FF");
        CHECK(Value::number(255).format("%04X") == "00FF");
        CHECK(Value::number(8).format("%o") == "10");
        CHECK(Value::number(8).format("%u") == "8");
    }
    SUBCASE("floating point conversions") {
        CHECK(f.format("%.1f") == "2.6");
        CHECK(f.format("%.0f") == "3");
        CHECK(f.format("%6.2f") == "  2.56");
        CHECK(Value::number(1234.5).format("%g") == "1234.5");
        CHECK(Value::number(1234.5).format("%.2e") == "1.23e+03");
    }
    SUBCASE("%s takes the string, or the default rendering of a number") {
        CHECK(Value::string("abc").format("%s") == "abc");
        CHECK(Value::string("abc").format("[%5s]") == "[  abc]");
        CHECK(Value::number(1.5, TagType::Float).format("%s") == "1.5");
        CHECK(Value::number(7, TagType::Int).format("%s") == "7");
        CHECK(Value::number(1, TagType::Bool).format("%s") == "true");
    }
    SUBCASE("%c") {
        CHECK(Value::number(65).format("%c") == "A");
    }
    SUBCASE("surrounding text and %% are kept") {
        CHECK(Value::number(42).format("%d rpm") == "42 rpm");
        CHECK(Value::number(42).format("Speed: %d") == "Speed: 42");
        CHECK(Value::number(42).format("%d%%") == "42%");
        CHECK(Value::number(42).format("%% %d") == "% 42");
    }
    SUBCASE("a format without a conversion is returned literally") {
        CHECK(Value::number(42).format("rpm") == "rpm");
    }
    SUBCASE("a string value is parsed before numeric formatting") {
        CHECK(Value::string("12.7").format("%d") == "13");
        CHECK(Value::string("12.7").format("%.2f") == "12.70");
    }
}

TEST_CASE("Value::parse")
{
    SUBCASE("bool accepts true/false, on/off, 1/0 in any case") {
        for(const char* s : { "true", "TRUE", "On", "1" }) {
            auto v = Value::parse(TagType::Bool, s);
            REQUIRE(v.has_value());
            CHECK(v->type == TagType::Bool);
            CHECK(v->num == doctest::Approx(1));
        }
        for(const char* s : { "false", "OFF", "0" }) {
            auto v = Value::parse(TagType::Bool, s);
            REQUIRE(v.has_value());
            CHECK(v->type == TagType::Bool);
            CHECK(v->num == doctest::Approx(0));
        }
        CHECK_FALSE(Value::parse(TagType::Bool, "yes").has_value());
        CHECK_FALSE(Value::parse(TagType::Bool, "2").has_value());
        CHECK_FALSE(Value::parse(TagType::Bool, "").has_value());
    }
    SUBCASE("int / float use strtod") {
        auto i = Value::parse(TagType::Int, "42");
        REQUIRE(i.has_value());
        CHECK(i->type == TagType::Int);
        CHECK(i->num == doctest::Approx(42));

        auto f = Value::parse(TagType::Float, "-1.5e2");
        REQUIRE(f.has_value());
        CHECK(f->type == TagType::Float);
        CHECK(f->num == doctest::Approx(-150));

        // the whole text is a number, or it is none (review 4 SAF9: "12abc" was 12, "1.2.3" was 1.2, "-" was not caught
        // by the callers that used atof and wrote 0)
        for(const char* bad : { "12abc", "1.2.3", "-", ".", "+", "", " ", "abc", "nan", "inf", "-inf", "0x10", "1e", "1e999", "--1", "1 2" }) {
            CAPTURE(bad);
            CHECK_FALSE(Value::parse(TagType::Float, bad).has_value());
            CHECK_FALSE(Value::parse(TagType::Int, bad).has_value());
            CHECK_FALSE(parse_number(bad).has_value());
        }
        for(const auto& [good, n] : std::vector<std::pair<const char*, double>>{ { "0", 0 }, { "-0.5", -0.5 }, { "+3", 3 }, { ".5", 0.5 }, { "5.", 5 },
                                                                                  { " 7 ", 7 }, { "1e3", 1000 }, { "-1.5E-2", -0.015 }, { "12\n", 12 } }) {
            CAPTURE(good);
            REQUIRE(parse_number(good).has_value());
            CHECK(*parse_number(good) == doctest::Approx(n));
            CHECK(Value::parse(TagType::Float, good).has_value());
        }
    }
    SUBCASE("string accepts anything") {
        auto s = Value::parse(TagType::String, "");
        REQUIRE(s.has_value());
        CHECK(s->is_string());
        CHECK(s->str.empty());
        CHECK(Value::parse(TagType::String, "a b")->str == "a b");
    }
}

// ---------------------------------------------------------------- Tag / TagStore

namespace {

struct Delivery {
    std::string tag;
    Value       value;
    const void* source;
};

struct Recorder {
    std::vector<Delivery> got;
    Tag::Callback cb()
    {
        return [this](Tag& t, const Value& v, const void* src) { got.push_back({ t.name(), v, src }); };
    }
};

} // namespace

TEST_CASE("TagStore::create / find / all / count / clear")
{
    TagStore store;
    CHECK(store.count() == 0);
    CHECK(store.find("a") == nullptr);

    Tag* a = store.create("a", TagType::Int, nullptr, false, 0, 0);
    Tag* b = store.create("b", TagType::String, nullptr, false, 0, 0);
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    CHECK(a->name() == "a");
    CHECK(a->type() == TagType::Int);
    CHECK(b->type() == TagType::String);
    CHECK(store.count() == 2);
    CHECK(store.find("a") == a);
    CHECK(store.find("b") == b);
    CHECK(store.find("c") == nullptr);

    SUBCASE("all() preserves creation order") {
        auto all = store.all();
        REQUIRE(all.size() == 2);
        CHECK(all[0] == a);
        CHECK(all[1] == b);
    }
    SUBCASE("an empty name is rejected") {
        CHECK(store.create("", TagType::Int, nullptr, false, 0, 0) == nullptr);
        CHECK(store.count() == 2);
    }
    SUBCASE("a duplicate name returns the first tag unchanged") {
        Tag* again = store.create("a", TagType::String, nullptr, false, 0, 0);
        CHECK(again == a);
        CHECK(again->type() == TagType::Int);
        CHECK(store.count() == 2);
    }
    SUBCASE("clear() drops everything") {
        store.clear();
        CHECK(store.count() == 0);
        CHECK(store.find("a") == nullptr);
    }
}

TEST_CASE("a tag without an initial value starts at the zero of its type")
{
    TagStore store;
    CHECK(store.create("i", TagType::Int, nullptr, false, 0, 0)->get().num == 0);
    CHECK(store.create("f", TagType::Float, nullptr, false, 0, 0)->get().num == 0);
    CHECK(store.create("b", TagType::Bool, nullptr, false, 0, 0)->get().num == 0);
    Value s = store.create("s", TagType::String, nullptr, false, 0, 0)->get();
    CHECK(s.is_string());
    CHECK(s.str.empty());
}

TEST_CASE("the initial value is coerced and clamped like a write")
{
    TagStore store;
    Value init = Value::number(250.4);
    Tag* t = store.create("t", TagType::Int, &init, true, 0, 100);
    REQUIRE(t != nullptr);
    CHECK(t->get().type == TagType::Int);
    CHECK(t->get_number() == doctest::Approx(100));

    double lo, hi;
    CHECK(t->limits(lo, hi));
    CHECK(lo == doctest::Approx(0));
    CHECK(hi == doctest::Approx(100));

    Tag* free_tag = store.create("free", TagType::Float, nullptr, false, 0, 0);
    CHECK_FALSE(free_tag->limits(lo, hi));
}

TEST_CASE("Tag::set coerces to the tag type")
{
    TagStore store;

    SUBCASE("int rounds to nearest") {
        Tag* t = store.create("i", TagType::Int, nullptr, false, 0, 0);
        t->set_number(2.4, nullptr);
        CHECK(t->get_number() == doctest::Approx(2));
        t->set_number(2.5, nullptr);
        CHECK(t->get_number() == doctest::Approx(3));
        t->set_number(-2.5, nullptr);
        CHECK(t->get_number() == doctest::Approx(-3));
        t->set_string("7.6", nullptr);
        CHECK(t->get_number() == doctest::Approx(8));
        CHECK(t->get().type == TagType::Int);
    }
    SUBCASE("float keeps fractions and parses strings") {
        Tag* t = store.create("f", TagType::Float, nullptr, false, 0, 0);
        t->set_number(2.25, nullptr);
        CHECK(t->get_number() == doctest::Approx(2.25));
        t->set_string("1.5", nullptr);
        CHECK(t->get_number() == doctest::Approx(1.5));
        t->set_string("abc", nullptr);     // unparsable text becomes 0
        CHECK(t->get_number() == doctest::Approx(0));
    }
    SUBCASE("bool normalizes to 0 / 1") {
        Tag* t = store.create("b", TagType::Bool, nullptr, false, 0, 0);
        t->set_number(5, nullptr);
        CHECK(t->get_number() == doctest::Approx(1));
        t->set_number(0, nullptr);
        CHECK(t->get_number() == doctest::Approx(0));
        t->set_string("true", nullptr);
        CHECK(t->get_number() == doctest::Approx(1));
        t->set_string("0", nullptr);
        CHECK(t->get_number() == doctest::Approx(0));
        t->set_string("2", nullptr);       // any non-zero numeric text is true
        CHECK(t->get_number() == doctest::Approx(1));
        t->set_string("false", nullptr);
        CHECK(t->get_number() == doctest::Approx(0));
        t->set_string("yes", nullptr);     // not "true" and not numeric -> false
        CHECK(t->get_number() == doctest::Approx(0));
    }
    SUBCASE("string stores text and renders numbers") {
        Tag* t = store.create("s", TagType::String, nullptr, false, 0, 0);
        t->set_string("hello", nullptr);
        CHECK(t->get().str == "hello");
        t->set_number(2.5, nullptr);
        CHECK(t->get().str == "2.5");
        t->set(Value::number(3, TagType::Int), nullptr);
        CHECK(t->get().str == "3");
        t->set(Value::number(1, TagType::Bool), nullptr);
        CHECK(t->get().str == "true");
        CHECK(t->get_number() == doctest::Approx(0));   // "true" is not a number
    }
}

// The limits of a tag are kept by the one write pipeline (write_tag.hpp, test_write_pipeline.cpp): it refuses a value
// outside them, or takes the nearest limit for a slider / inc / dec, before the tag changes. Tag::set is the runtime's
// own write (its sys.* tags, a status tag, the heartbeat, the simulation): it writes what it is given (#452).
TEST_CASE("Tag::set writes what it is given - the limits are the write pipeline's")
{
    TagStore store;
    Tag* t = store.create("t", TagType::Float, nullptr, true, -10, 10);
    t->set_number(50, nullptr);
    CHECK(t->get_number() == doctest::Approx(50));
    t->set_number(-50, nullptr);
    CHECK(t->get_number() == doctest::Approx(-50));
    t->set_number(3.5, nullptr);
    CHECK(t->get_number() == doctest::Approx(3.5));

    SUBCASE("an int tag is still rounded") {
        Tag* i = store.create("i", TagType::Int, nullptr, true, 0, 10);
        i->set_number(10.4, nullptr);
        CHECK(i->get_number() == doctest::Approx(10));
    }
    SUBCASE("string and bool tags ignore limits") {
        Tag* b = store.create("b", TagType::Bool, nullptr, true, 5, 6);
        b->set_number(1, nullptr);
        CHECK(b->get_number() == doctest::Approx(1));
    }
}

TEST_CASE("Tag::set_from_device keeps values outside the limits (the limits restrict HMI writes only)")
{
    TagStore store;
    Tag* t = store.create("t", TagType::Int, nullptr, true, 0, 100);
    CHECK(t->set_number_from_device(1234, nullptr));
    CHECK(t->get_number() == doctest::Approx(1234));
    CHECK_FALSE(t->set_number_from_device(1234.2, nullptr));   // still coerced to the tag's type
    t->set_number_from_device(-5, nullptr);
    CHECK(t->get_number() == doctest::Approx(-5));
    t->set_number(1234, nullptr);                              // (the runtime's own write: the limits are write_tag's)
    CHECK(t->get_number() == doctest::Approx(1234));
    t->set_number_from_device(42, nullptr);
    CHECK(t->get_number() == doctest::Approx(42));
}

TEST_CASE("Tag::set reports whether the stored value changed")
{
    TagStore store;
    Tag* i = store.create("i", TagType::Int, nullptr, false, 0, 0);
    CHECK(i->set_number(5, nullptr));
    CHECK_FALSE(i->set_number(5, nullptr));
    CHECK_FALSE(i->set_number(5.2, nullptr));       // rounds to the same int
    CHECK(i->set_number(6, nullptr));

    Tag* c = store.create("c", TagType::Int, nullptr, true, 0, 10);
    CHECK(c->set_number(50, nullptr));
    CHECK(c->set_number(99, nullptr));              // (not clamped: write_tag keeps the limits)

    Tag* s = store.create("s", TagType::String, nullptr, false, 0, 0);
    CHECK(s->set_string("a", nullptr));
    CHECK_FALSE(s->set_string("a", nullptr));
    CHECK(s->set_string("", nullptr));
}

TEST_CASE("dispatch delivers dirty tags once, with the writer's source")
{
    TagStore store;
    Tag* t = store.create("t", TagType::Int, nullptr, false, 0, 0);
    Recorder ui, drv;
    t->subscribe(SubGroup::UI, ui.cb());
    t->subscribe(SubGroup::Driver, drv.cb());

    SUBCASE("nothing is pending right after creation") {
        store.dispatch(false);
        CHECK(ui.got.empty());
        CHECK(drv.got.empty());
    }
    SUBCASE("a write is delivered to every group exactly once") {
        int writer = 0;
        t->set_number(7, &writer);
        store.dispatch(false);
        REQUIRE(ui.got.size() == 1);
        REQUIRE(drv.got.size() == 1);
        CHECK(ui.got[0].tag == "t");
        CHECK(ui.got[0].value.num == doctest::Approx(7));
        CHECK(ui.got[0].source == &writer);
        CHECK(drv.got[0].source == &writer);

        store.dispatch(false);
        CHECK(ui.got.size() == 1);
        CHECK(drv.got.size() == 1);
    }
    SUBCASE("an unchanged write does not mark the tag dirty") {
        t->set_number(7, nullptr);
        store.dispatch(false);
        ui.got.clear();
        drv.got.clear();
        t->set_number(7, nullptr);
        store.dispatch(false);
        CHECK(ui.got.empty());
        CHECK(drv.got.empty());
    }
    SUBCASE("several writes before a dispatch collapse to the latest value and source") {
        int a = 0, b = 0;
        t->set_number(1, &a);
        t->set_number(2, &b);
        store.dispatch(false);
        REQUIRE(ui.got.size() == 1);
        CHECK(ui.got[0].value.num == doctest::Approx(2));
        CHECK(ui.got[0].source == &b);
    }
}

TEST_CASE("a forced dispatch refreshes the UI only and keeps driver notifications pending")
{
    TagStore store;
    Value init = Value::number(3);
    Tag* a = store.create("a", TagType::Int, &init, false, 0, 0);
    Tag* b = store.create("b", TagType::Int, nullptr, false, 0, 0);
    Recorder ui, drv;
    a->subscribe(SubGroup::UI, ui.cb());
    a->subscribe(SubGroup::Driver, drv.cb());
    b->subscribe(SubGroup::UI, ui.cb());
    b->subscribe(SubGroup::Driver, drv.cb());

    SUBCASE("every tag goes to the UI, dirty or not, with a null source") {
        store.dispatch(true);
        REQUIRE(ui.got.size() == 2);
        CHECK(ui.got[0].tag == "a");
        CHECK(ui.got[0].value.num == doctest::Approx(3));
        CHECK(ui.got[0].source == nullptr);
        CHECK(ui.got[1].tag == "b");
        CHECK(drv.got.empty());
    }
    SUBCASE("a pending write survives the forced dispatch") {
        int writer = 0;
        b->set_number(9, &writer);
        store.dispatch(true);
        CHECK(drv.got.empty());
        REQUIRE(ui.got.size() == 2);
        CHECK(ui.got[1].source == nullptr);     // forced refresh hides the writer

        ui.got.clear();
        store.dispatch(false);
        REQUIRE(drv.got.size() == 1);
        CHECK(drv.got[0].tag == "b");
        CHECK(drv.got[0].value.num == doctest::Approx(9));
        CHECK(drv.got[0].source == &writer);
        REQUIRE(ui.got.size() == 1);            // only the dirty tag this time
        CHECK(ui.got[0].tag == "b");
    }
}

TEST_CASE("unsubscribe_group removes one group and leaves the other")
{
    TagStore store;
    Tag* t = store.create("t", TagType::Int, nullptr, false, 0, 0);
    Recorder ui, drv;
    t->subscribe(SubGroup::UI, ui.cb());
    t->subscribe(SubGroup::UI, ui.cb());
    t->subscribe(SubGroup::Driver, drv.cb());

    store.unsubscribe_group(SubGroup::UI);
    t->set_number(1, nullptr);
    store.dispatch(false);
    CHECK(ui.got.empty());
    CHECK(drv.got.size() == 1);

    SUBCASE("a new UI subscription after hot reload works again") {
        t->subscribe(SubGroup::UI, ui.cb());
        t->set_number(2, nullptr);
        store.dispatch(false);
        CHECK(ui.got.size() == 1);
        CHECK(drv.got.size() == 2);
    }
}

TEST_CASE("a subscriber may write other tags from inside dispatch")
{
    TagStore store;
    Tag* src = store.create("src", TagType::Int, nullptr, false, 0, 0);
    Tag* dst = store.create("dst", TagType::Int, nullptr, false, 0, 0);
    Recorder dst_rec;
    dst->subscribe(SubGroup::UI, dst_rec.cb());

    // mirror src into dst * 2 (what a UI binding or a scripted driver would do)
    src->subscribe(SubGroup::UI, [dst](Tag&, const Value& v, const void*) { dst->set_number(v.num * 2, nullptr); });

    src->set_number(21, nullptr);
    store.dispatch(false);           // src delivered; dst written and delivered in the same pass
    CHECK(dst->get_number() == doctest::Approx(42));
    REQUIRE(dst_rec.got.size() == 1);
    CHECK(dst_rec.got[0].value.num == doctest::Approx(42));

    store.dispatch(false);
    CHECK(dst_rec.got.size() == 1);  // nothing left pending
}

// ---------------------------------------------------------------- the order of the writes (#452 P8)

namespace {
// what the drivers are told, in order: "name=value"
struct Sent {
    std::vector<std::string> got;
    Tag::Callback cb()
    {
        return [this](Tag& t, const Value& v, const void*) { got.push_back(t.name() + "=" + v.format()); };
    }
};
} // namespace

TEST_CASE("dispatch: the changes reach a driver in the order they were made, not in the order of the tags" * doctest::test_suite("safety"))
{
    TagStore store;
    // listed go first: "set sp, set go" went out go first, and the PLC started on the old setpoint
    Tag* go = store.create("go", TagType::Int, nullptr, false, 0, 0);
    Tag* sp = store.create("sp", TagType::Int, nullptr, false, 0, 0);
    Tag* a = store.create("a", TagType::Int, nullptr, false, 0, 0);
    Sent drv, other;
    Recorder ui;
    for(Tag* t : { go, sp, a }) {
        t->subscribe(SubGroup::Driver, drv.cb(), true);
        t->subscribe(SubGroup::Driver, other.cb(), true);
        t->subscribe(SubGroup::UI, ui.cb());
    }

    SUBCASE("across tags, for every driver") {
        sp->set_number(42, nullptr);
        go->set_number(1, nullptr);
        store.dispatch(false);
        CHECK(drv.got == std::vector<std::string>{ "sp=42", "go=1" });
        CHECK(other.got == drv.got);
    }
    SUBCASE("a tag written again: once, with its newest value, at the place of its newest write - set 1, set 0 is no pulse") {
        go->set_number(1, nullptr);
        sp->set_number(42, nullptr);
        go->set_number(0, nullptr);
        a->set_number(1, nullptr);
        sp->set_number(43, nullptr);
        store.dispatch(false);
        CHECK(drv.got == std::vector<std::string>{ "go=0", "a=1", "sp=43" });
        REQUIRE(ui.got.size() == 3);                                         // the others once for each tag
        CHECK(ui.got[0].tag == "go");
        CHECK(ui.got[0].value.num == 0);
        store.dispatch(false);
        CHECK(drv.got.size() == 3);
    }
    SUBCASE("a command (the value the tag holds already) has its place too") {
        go->set_number(1, nullptr);
        store.dispatch(false);
        drv.got.clear();
        ui.got.clear();
        sp->set_number(5, nullptr);
        go->set_number(1, nullptr);                                          // unchanged: still sent, after sp
        store.dispatch(false);
        CHECK(drv.got == std::vector<std::string>{ "sp=5", "go=1" });
        REQUIRE(ui.got.size() == 1);                                         // the UI only for the change
        CHECK(ui.got[0].tag == "sp");
    }
    SUBCASE("set 1, set 0 of a tag that held 0: one command of 0 - the driver is told once") {
        go->set_number(1, nullptr);
        go->set_number(0, nullptr);
        store.dispatch(false);
        CHECK(drv.got == std::vector<std::string>{ "go=0" });
    }
    SUBCASE("what a subscriber writes comes after it in the same dispatch; a tag delivered already in the next one") {
        bool once = false;
        sp->subscribe(SubGroup::Script, [&](Tag&, const Value&, const void*) {
            if(once) return;
            once = true;
            a->set_number(7, nullptr);
            go->set_number(9, nullptr);
        });
        go->set_number(1, nullptr);
        sp->set_number(2, nullptr);
        store.dispatch(false);
        CHECK(drv.got == std::vector<std::string>{ "go=1", "sp=2", "a=7" });
        store.dispatch(false);
        CHECK(drv.got == std::vector<std::string>{ "go=1", "sp=2", "a=7", "go=9" });
        store.dispatch(false);
        CHECK(drv.got.size() == 4);
    }
    SUBCASE("a value read from a device does not take the place of a write that waits") {
        int device = 0;
        sp->set_number(42, nullptr);
        go->set_number(1, nullptr);
        CHECK_FALSE(sp->set_from_device(Value::number(3), &device));         // (dropped: older than the write)
        store.dispatch(false);
        CHECK(drv.got == std::vector<std::string>{ "sp=42", "go=1" });
    }
}

TEST_CASE("dispatch: writes that alternate between tags do not pile up; 10 000 tags and a dragged slider stay quick")
{
    TagStore store;
    std::vector<Tag*> all;
    for(int i = 0; i < 10000; i++) all.push_back(store.create("t" + std::to_string(i), TagType::Int, nullptr, false, 0, 0));
    size_t delivered = 0;
    for(Tag* t : all) t->subscribe(SubGroup::Driver, [&](Tag&, const Value&, const void*) { delivered++; }, true);

    // two tags written in turn a million times before one dispatch (a script's loop): two deliveries, the newest values
    Tag* x = all[5];
    Tag* y = all[3];
    std::vector<std::string> order;
    x->subscribe(SubGroup::UI, [&](Tag& t, const Value& v, const void*) { order.push_back(t.name() + "=" + v.format()); });
    y->subscribe(SubGroup::UI, [&](Tag& t, const Value& v, const void*) { order.push_back(t.name() + "=" + v.format()); });
    uint32_t t0 = millis();
    for(int i = 1; i <= 1000000; i++) { x->set_number(i, nullptr); y->set_number(-i, nullptr); }
    store.dispatch(false);
    CHECK(delivered == 2);
    CHECK(order == std::vector<std::string>{ "t5=1000000", "t3=-1000000" });

    // every tag changed (a device read them all), then a slider dragged over one of them: 200 values between two frames
    delivered = 0;
    for(size_t i = 0; i < all.size(); i++) all[i]->set_number(static_cast<double>(i + 1), nullptr);
    for(int i = 0; i < 200; i++) all[7]->set_number(500 + i, nullptr);
    store.dispatch(false);
    CHECK(delivered == all.size());
    CHECK(all[7]->get_number() == 699);
    // nothing pending: a dispatch costs nothing whatever the number of tags
    for(int i = 0; i < 1000; i++) store.dispatch(false);
    CHECK(delivered == all.size());
    CHECK(millis() - t0 < 5000);
}

TEST_CASE("the global tags() store is a singleton")
{
    CHECK(&tags() == &tags());
}

// ================================================================ security: a format is text from a project file

TEST_CASE("Value::format: one value, one conversion; whatever else a format says is shown, never executed")
{
    const Value n = Value::number(12.345, TagType::Float), i = Value::number(42, TagType::Int), s = Value::string("abc");
    // what projects write
    CHECK(n.format("%.1f C") == "12.3 C");
    CHECK(i.format("%d pcs") == "42 pcs");
    CHECK(i.format("%5d|") == "   42|");
    CHECK(i.format("%-5d|") == "42   |");
    CHECK(i.format("%05d") == "00042");
    CHECK(i.format("%x") == "2a");
    CHECK(i.format("%ld") == "42");                           // (a length modifier is ours to choose)
    CHECK(n.format("%8.3f") == "  12.345");
    CHECK(n.format("%.f") == "12");
    CHECK(s.format("[%s]") == "[abc]");
    CHECK(i.format("%s") == "42");
    CHECK(i.format("%d %%") == "42 %");
    CHECK(i.format("100%%") == "100%");
    CHECK(i.format("no value") == "no value");
    // a second conversion has no value: it is text
    CHECK(i.format("%d %d") == "42 %d");
    CHECK(s.format("%s%s%s%s") == "abc%s%s%s");
    CHECK(i.format("%d%n") == "42%n");
    // conversions that are not for a value of a tag
    CHECK(i.format("%n") == "%n");
    CHECK(i.format("%p") == "%p");
    CHECK(i.format("%*d") == "%*d");
    CHECK(i.format("%.*f") == "%.*f");
    CHECK(i.format("%") == "%");
    CHECK(i.format("%5") == "%5");
    CHECK(i.format("%-") == "%-");
    CHECK(i.format("%ll") == "%ll");
    CHECK(i.format("%lln") == "%lln");
    CHECK(s.format("%n%s") == "%nabc");
    // a width or a precision without end
    CHECK(i.format("%999999999d").size() == 64);
    CHECK(i.format("%99999999999999999999999999d").size() == 64);
    CHECK(n.format("%.999999f").size() < 40);
    CHECK(s.format("%999999s").size() == 64);
    CHECK(i.format(std::string(10000, '%')).size() == 5000);
    CHECK(n.format(std::string(3000, 'x') + "%.1f").size() == 3004);
    // values that are no numbers
    const Value nan = Value::number(std::numeric_limits<double>::quiet_NaN(), TagType::Float), inf = Value::number(std::numeric_limits<double>::infinity(), TagType::Float);
    for(const char* f : { "%d", "%u", "%x", "%c", "%.1f", "%e", "%g", "%s" }) { CHECK(nan.format(f).size() < 40); CHECK(inf.format(f).size() < 40); }
    CHECK(Value::number(1e300, TagType::Float).format("%d").size() < 40);
    CHECK(Value::number(1e300, TagType::Float).format("%.2f").size() < 400);
    CHECK(Value::number(0, TagType::Int).format("%c").size() <= 1);
}

// reliability: a write of the HMI side is not undone by what a device reports just then
TEST_CASE("Tag: a value read from the device does not undo a write that waits to be handed to the driver")
{
    hml::tags().clear();
    hml::Value init = hml::Value::number(10, hml::TagType::Int);
    hml::Tag* t = hml::tags().create("race", hml::TagType::Int, &init, false, 0, 0);
    REQUIRE(t);
    int driver = 0, other_driver = 0, button = 0;                // (only their addresses are used: who wrote)
    std::vector<double> to_device;
    t->subscribe(hml::SubGroup::Driver, [&](hml::Tag&, const hml::Value& v, const void* src) { if(src != &driver) to_device.push_back(v.num); });

    // the operator sets 20; before the main loop hands it to the driver, the poll that was on its
    // way comes in with the 10 the device still holds
    CHECK(t->set_number(20, &button));
    CHECK_FALSE(t->set_number_from_device(10, &driver));
    CHECK(t->get_number() == 20);
    hml::tags().dispatch(false);
    CHECK(to_device == std::vector<double>{ 20 });               // the write reaches the driver
    // from here on the device is believed again
    CHECK(t->set_number_from_device(21, &driver));
    CHECK(t->get_number() == 21);
    hml::tags().dispatch(false);
    CHECK(to_device.size() == 1);                                // (its own value is not written back to it)
    // two reports of devices in a row are both taken (nothing of the HMI side is waiting)
    CHECK(t->set_number_from_device(22, &driver));
    CHECK(t->set_number_from_device(23, &other_driver));
    CHECK(t->get_number() == 23);
    hml::tags().dispatch(false);
    // a write, a report, another write, a report - all before the dispatch: the last write counts
    t->set_number(30, &button);
    t->set_number_from_device(23, &driver);
    t->set_number(31, &button);
    t->set_number_from_device(23, &other_driver);
    CHECK(t->get_number() == 31);
    hml::tags().dispatch(false);
    CHECK(to_device.back() == 31);
    // a refresh of the screens does not hand anything to the drivers: the write still waits, the device still has to wait
    t->set_number(40, &button);
    hml::tags().dispatch(true);
    CHECK_FALSE(t->set_number_from_device(31, &driver));
    CHECK(t->get_number() == 40);
    hml::tags().dispatch(false);
    CHECK(to_device.back() == 40);
    hml::tags().clear();
}

TEST_CASE("Tag: a string tag holds 4096 bytes at most, whoever writes it - cut at a whole character, said once (review 5 FR9)"
          * doctest::test_suite("safety"))
{
    TagStore store;
    static std::vector<std::string> said;
    said.clear();
    set_log_sink([](LogLevel, const std::string& m) { if(m.find("is cut to") != std::string::npos) said.push_back(m); });
    Tag* s = store.create("s", TagType::String, nullptr, false, 0, 0);
    REQUIRE(s);
    // a script (tag.s = string.rep('A', 300000) froze the HMI for a minute when a label showed it)
    CHECK(s->set_string(std::string(300000, 'A'), nullptr));
    CHECK(s->get().str.size() == kTagStringMax);
    // a driver (the OPC UA client had no limit)
    CHECK(s->set_from_device(Value::string(std::string(5000, 'B')), nullptr));
    CHECK(s->get().str == std::string(kTagStringMax, 'B'));
    // three bytes a character: not cut inside one
    std::string kana;
    for(int i = 0; i < 2000; i++) kana += "\xE3\x81\x82";
    CHECK(s->set_string(kana, nullptr));
    CHECK(s->get().str.size() == 4095);
    CHECK(s->get().str == kana.substr(0, 4095));
    // a text that fits is as it was written
    CHECK(s->set_string(std::string(kTagStringMax, 'C'), nullptr));
    CHECK(s->get().str.size() == kTagStringMax);
    // an initial value too
    const Value init = Value::string(std::string(10000, 'D'));
    Tag* t = store.create("t", TagType::String, &init, false, 0, 0);
    REQUIRE(t);
    CHECK(t->get().str.size() == kTagStringMax);
    set_log_sink(nullptr);
    CHECK(said.size() == 2);                                     // once for each tag
    if(!said.empty()) CHECK(said[0].find("tag 's': a text of 300000 bytes is cut to 4096") == 0);
}
