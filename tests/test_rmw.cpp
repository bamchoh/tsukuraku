// inc / dec / toggle of a PLC tag are read-modify-write (#531): one request of the driver's write queue - the PLC is read
// when its turn comes, the value is computed from what was read and written. Against a fake PLC of the common flow
// (driver_flow.hpp): its memory is what the requests read and write; the rounds are slow (poll_ms 5 s), so nothing but
// the requests themselves reads the PLC between the presses.
#include <doctest.h>
#include "driver_flow.hpp"
#include "lvgl_fixture.hpp"
#include "ui.hpp"
#include "write_tag.hpp"

#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace hml;
using hmltest::Runtime;

namespace {

// The PLC: one value per row (its memory), read by the rounds and by read_row, written by write.
class Plc final : public FlowDriver {
public:
    explicit Plc(std::vector<Tag*> rows) : rows_(std::move(rows))
    {
        FlowConfig c;
        c.poll_ms = 5000;                 // (slow: between the presses only the requests read the PLC)
        c.timeout_ms = 50;
        c.reconnect_ms = 5;
        c.reconnect_max_ms = 20;
        flow_config(c);
        set_name("plc");
        for(Tag* t : rows_) t->set_device_driver("plc");
    }
    ~Plc() override { stop(); }
    const char* type() const override { return "fake"; }
    std::string describe() const override { return "here"; }

    double mem(size_t row) { std::lock_guard<std::mutex> l(m_); return mem_[row]; }
    void set_mem(size_t row, double v) { std::lock_guard<std::mutex> l(m_); mem_[row] = v; }
    std::vector<std::string> events() { std::lock_guard<std::mutex> l(m_); return ev_; }
    size_t count(const std::string& prefix)
    {
        std::lock_guard<std::mutex> l(m_);
        size_t n = 0;
        for(const auto& e : ev_) if(e.rfind(prefix, 0) == 0) n++;
        return n;
    }
    // the script: what a request answers (empty: the PLC's memory)
    std::function<Answer(size_t)> on_read_row;
    std::function<Answer(size_t, const Value&)> on_write;
    // a gate the first read_row waits at until the test opens it
    void hold_reads() { std::lock_guard<std::mutex> l(m_); held_ = true; }
    void release_reads() { { std::lock_guard<std::mutex> l(m_); held_ = false; } cv_.notify_all(); }
    bool waiting() { std::lock_guard<std::mutex> l(m_); return waiting_; }

protected:
    Answer open() override { add("open"); return Answer::ok(); }
    void close() override { add("close"); }
    size_t read_requests() const override { return 1; }
    Answer read(size_t) override
    {
        add("round");
        for(size_t r = 0; r < rows_.size(); r++)
            if(!write_pending(*rows_[r])) rows_[r]->set_number_from_device(mem(r), this);
        return Answer::ok();
    }
    size_t write_rows() const override { return rows_.size(); }
    Tag& write_row_tag(size_t row) const override { return *rows_[row]; }
    std::string misfit(size_t, const Value& v) const override { return v.as_number() > 60000 ? "does not fit u16" : ""; }
    Answer write(size_t row, const Value& v) override
    {
        add("write " + rows_[row]->name() + "=" + v.format());
        if(on_write) if(Answer a = on_write(row, v); a.kind != Outcome::Ok) return a;
        set_mem(row, v.as_number());
        return Answer::ok();
    }
    Answer read_row(size_t row, double& value) override
    {
        {
            std::unique_lock<std::mutex> l(m_);
            waiting_ = held_;
            while(held_ && running()) cv_.wait_for(l, std::chrono::milliseconds(2));
            waiting_ = false;
        }
        add("read " + rows_[row]->name());
        if(on_read_row) if(Answer a = on_read_row(row); a.kind != Outcome::Ok) return a;
        value = mem(row);
        return Answer::ok();
    }
    Answer device(const DeviceRequest&, DeviceResult& rs) override { rs.ok = true; return Answer::ok(); }

private:
    void add(const std::string& e) { std::lock_guard<std::mutex> l(m_); ev_.push_back(e); }
    std::vector<Tag*> rows_;
    std::map<size_t, double> mem_;
    std::vector<std::string> ev_;
    std::mutex m_;
    std::condition_variable cv_;
    bool held_ = false, waiting_ = false;
};

// Pumps the tag store (the main loop) until pred, at most ms.
bool until(Runtime& rt, const std::function<bool()>& pred, uint32_t ms = 3000)
{
    const auto t0 = std::chrono::steady_clock::now();
    while(!pred()) {
        if(std::chrono::steady_clock::now() - t0 > std::chrono::milliseconds(ms)) return false;
        rt.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

Plc* start_plc(Runtime& rt, std::vector<Tag*> rows)
{
    auto p = std::make_unique<Plc>(std::move(rows));
    Plc* plc = p.get();
    REQUIRE(plc->start());
    drivers().add(std::move(p));
    REQUIRE(until(rt, [&] { return plc->takes_writes(); }));
    return plc;
}

void press(Runtime& rt, const char* actions)
{
    ui().run_actions(json::parse(actions));
    rt.pump();
}

// every request of the queue went out (none waits, none on the wire)
bool idle(Plc* plc) { return !plc->writes_waiting(); }

const WriteNotice* notice(const std::string& tag)
{
    static std::vector<WriteNotice> ns;
    ns = write_notices(millis(), 60000);
    for(const auto& n : ns) if(n.tag == tag) return &n;
    return nullptr;
}

struct Done {
    ~Done() { write_notices_clear(); ui().unload_all(); drivers().stop_all(); }
};

} // namespace

TEST_CASE("rmw: inc three times before any round reads the PLC counts three; dec three; inc / dec / inc counts one (#531)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 1000);
    Plc* plc = start_plc(rt, { n });
    plc->set_mem(0, 10);
    // three presses, quicker than any round: each one reads the PLC when its turn comes
    for(int i = 0; i < 3; i++) press(rt, R"({ "action": "inc", "tag": "n" })");
    REQUIRE(until(rt, [&] { return plc->mem(0) == 13 && idle(plc); }));
    CHECK(plc->count("read n") == 3);
    CHECK(plc->count("write n=") == 3);
    CHECK(n->get_number() == 12);                    // (the value read by the last request: the tag shows what was read)
    for(int i = 0; i < 3; i++) press(rt, R"({ "action": "dec", "tag": "n", "by": 2 })");
    REQUIRE(until(rt, [&] { return plc->mem(0) == 7 && idle(plc); }));
    press(rt, R"({ "action": "inc", "tag": "n" })");
    press(rt, R"({ "action": "dec", "tag": "n" })");
    press(rt, R"({ "action": "inc", "tag": "n" })");
    REQUIRE(until(rt, [&] { return plc->count("write n=") == 9 && idle(plc); }));
    CHECK(plc->mem(0) == 8);
    CHECK(plc->count("round") == 1);                 // (only the first round, at the connect: nothing else read it)
}

TEST_CASE("rmw: a toggle reads the bit first - two quick toggles switch it twice (#531)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* b = rt.tag("b", TagType::Bool, 0);
    Plc* plc = start_plc(rt, { b });
    press(rt, R"({ "action": "toggle", "tag": "b" })");
    press(rt, R"({ "action": "toggle", "tag": "b" })");
    REQUIRE(until(rt, [&] { return plc->count("write b=") == 2 && idle(plc); }));
    std::vector<std::string> w;
    for(const auto& e : plc->events()) if(e.rfind("write", 0) == 0) w.push_back(e);
    CHECK(w == std::vector<std::string>{ "write b=true", "write b=false" });
    CHECK(plc->mem(0) == 0);
    press(rt, R"({ "action": "toggle", "tag": "b" })");
    REQUIRE(until(rt, [&] { return plc->mem(0) == 1 && idle(plc); }));
}

TEST_CASE("rmw: set and inc keep the order pressed - set(100) then inc is 101, inc then set(100) is 100, also in one action list (#531)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 1000);
    Plc* plc = start_plc(rt, { n });
    plc->set_mem(0, 5);
    SUBCASE("set(100) -> inc: 101") {
        press(rt, R"({ "action": "set", "tag": "n", "value": 100 })");
        press(rt, R"({ "action": "inc", "tag": "n" })");
        REQUIRE(until(rt, [&] { return plc->count("write n=") == 2 && idle(plc); }));
        CHECK(plc->mem(0) == 101);
    }
    SUBCASE("inc -> set(100): 100") {
        press(rt, R"({ "action": "inc", "tag": "n" })");
        press(rt, R"({ "action": "set", "tag": "n", "value": 100 })");
        REQUIRE(until(rt, [&] { return plc->count("write n=") == 2 && idle(plc); }));
        CHECK(plc->mem(0) == 100);
        CHECK(plc->events().back() == "write n=100");
    }
    SUBCASE("one list [set 100, inc]: 101 (the set goes out before the inc reads - #510 without a count of its own)") {
        press(rt, R"([ { "action": "set", "tag": "n", "value": 100 }, { "action": "inc", "tag": "n" } ])");
        REQUIRE(until(rt, [&] { return plc->count("write n=") == 2 && idle(plc); }));
        CHECK(plc->mem(0) == 101);
    }
    SUBCASE("one list [inc, set 100]: 100") {
        press(rt, R"([ { "action": "inc", "tag": "n" }, { "action": "set", "tag": "n", "value": 100 } ])");
        REQUIRE(until(rt, [&] { return plc->count("write n=") == 2 && idle(plc); }));
        CHECK(plc->mem(0) == 100);
    }
    // an inc is a barrier: a set of the same tag after it does not supersede one before it
    auto writes_and_reads = [&] {
        std::vector<std::string> w;
        for(const auto& e : plc->events()) if(e.rfind("write", 0) == 0 || e.rfind("read n", 0) == 0) w.push_back(e);
        return w;
    };
    SUBCASE("one list [set 5, inc, set 7]: 5 is written, the inc reads 5 and writes 6, then 7") {
        press(rt, R"([ { "action": "set", "tag": "n", "value": 5 }, { "action": "inc", "tag": "n" }, { "action": "set", "tag": "n", "value": 7 } ])");
        REQUIRE(until(rt, [&] { return plc->count("write n=") == 3 && idle(plc); }));
        CHECK(writes_and_reads() == std::vector<std::string>{ "write n=5", "read n", "write n=6", "write n=7" });
        CHECK(plc->mem(0) == 7);
        CHECK(n->get_number() == 5);                 // (what the inc read)
    }
    SUBCASE("two presses: [set 5], then [inc] - 5, then 6") {
        press(rt, R"({ "action": "set", "tag": "n", "value": 5 })");
        press(rt, R"({ "action": "inc", "tag": "n" })");
        REQUIRE(until(rt, [&] { return plc->count("write n=") == 2 && idle(plc); }));
        CHECK(writes_and_reads() == std::vector<std::string>{ "write n=5", "read n", "write n=6" });
        CHECK(plc->mem(0) == 6);
    }
    SUBCASE("[set 5, inc, set 7, inc, set 9] in one list: every set at its place") {
        press(rt, R"([ { "action": "set", "tag": "n", "value": 5 }, { "action": "inc", "tag": "n" }, { "action": "set", "tag": "n", "value": 7 },
                       { "action": "inc", "tag": "n" }, { "action": "set", "tag": "n", "value": 9 } ])");
        REQUIRE(until(rt, [&] { return plc->count("write n=") == 5 && idle(plc); }));
        CHECK(writes_and_reads() == std::vector<std::string>{ "write n=5", "read n", "write n=6", "write n=7", "read n", "write n=8", "write n=9" });
    }
    SUBCASE("inc -> set(100) -> inc: 100 read, 101 written") {
        press(rt, R"({ "action": "inc", "tag": "n" })");
        press(rt, R"({ "action": "set", "tag": "n", "value": 100 })");
        press(rt, R"({ "action": "inc", "tag": "n" })");
        REQUIRE(until(rt, [&] { return plc->count("write n=") == 3 && idle(plc); }));
        CHECK(plc->mem(0) == 101);
        CHECK(n->get_number() == 100);               // (the value the last inc read)
    }
}

TEST_CASE("rmw: inc stops at the tag's max, dec at its min - as before (#531)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 10);
    Plc* plc = start_plc(rt, { n });
    plc->set_mem(0, 9);
    press(rt, R"({ "action": "inc", "tag": "n", "by": 5 })");
    press(rt, R"({ "action": "inc", "tag": "n" })");
    REQUIRE(until(rt, [&] { return plc->count("write n=") == 2 && idle(plc); }));
    CHECK(plc->mem(0) == 10);
    plc->set_mem(0, 1);
    press(rt, R"({ "action": "dec", "tag": "n", "by": 3 })");
    REQUIRE(until(rt, [&] { return plc->count("write n=") == 3 && idle(plc); }));
    CHECK(plc->mem(0) == 0);
}

TEST_CASE("rmw: a refused read writes nothing and is said; a refused write too - the next inc reads the PLC anew (#531)" * doctest::test_suite("safety"))
{
    Runtime rt;
    Done done;
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 1000);
    Plc* plc = start_plc(rt, { n });
    plc->set_mem(0, 20);
    SUBCASE("the read refused: nothing written, the sign, the connection stays") {
        plc->on_read_row = [](size_t) { return Answer::refused("end code C051"); };
        press(rt, R"({ "action": "inc", "tag": "n" })");
        REQUIRE(until(rt, [&] { return plc->count("read n") == 1 && idle(plc); }));
        REQUIRE(until(rt, [&] { return notice("n") != nullptr; }));
        CHECK(notice("n")->why == WriteProblem::Refused);
        CHECK(plc->count("write") == 0);
        CHECK(plc->mem(0) == 20);
        CHECK(plc->count("close") == 0);
        CHECK(n->device_refused());                 // (as a refused read of a round: the tag does not hold the PLC's value)
        // the next one goes on
        plc->on_read_row = nullptr;
        press(rt, R"({ "action": "inc", "tag": "n" })");
        REQUIRE(until(rt, [&] { return plc->mem(0) == 21 && idle(plc); }));
    }
    SUBCASE("the write refused: said; the next inc reads the PLC, which holds what it held") {
        int writes = 0;
        plc->on_write = [&](size_t, const Value&) { return ++writes == 1 ? Answer::refused("busy") : Answer::ok(); };
        press(rt, R"({ "action": "inc", "tag": "n" })");
        REQUIRE(until(rt, [&] { return writes == 1 && idle(plc); }));
        REQUIRE(until(rt, [&] { return notice("n") != nullptr; }));
        CHECK(notice("n")->why == WriteProblem::Refused);
        CHECK(plc->mem(0) == 20);
        plc->set_mem(0, 30);                         // (meanwhile the PLC's program changed it)
        press(rt, R"({ "action": "inc", "tag": "n" })");
        REQUIRE(until(rt, [&] { return plc->mem(0) == 31 && idle(plc); }));
        CHECK(plc->count("read n") == 2);
    }
}

TEST_CASE("rmw: a read without an answer re-inits the connection; the incs that waited are dropped, said, and never sent (#531)" * doctest::test_suite("safety"))
{
    Runtime rt;
    Done done;
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 1000);
    Plc* plc = start_plc(rt, { n });
    plc->set_mem(0, 50);
    plc->hold_reads();
    plc->on_read_row = [](size_t) { return Answer::no_answer("timeout"); };
    press(rt, R"({ "action": "inc", "tag": "n" })");
    REQUIRE(until(rt, [&] { return plc->waiting(); }));
    press(rt, R"({ "action": "inc", "tag": "n" })");
    press(rt, R"({ "action": "inc", "tag": "n" })");
    REQUIRE(plc->writes_waiting());
    plc->release_reads();
    REQUIRE(until(rt, [&] { return plc->count("close") >= 1; }));
    plc->on_read_row = nullptr;
    REQUIRE(until(rt, [&] { return plc->takes_writes(); }));
    REQUIRE(until(rt, [&] { return idle(plc); }));
    // a while for anything that would be sent again
    for(int i = 0; i < 50; i++) { rt.pump(); std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
    CHECK(plc->count("write") == 0);
    CHECK(plc->count("read n") == 1);
    CHECK(plc->mem(0) == 50);
    REQUIRE(notice("n") != nullptr);
    CHECK(notice("n")->why == WriteProblem::NoAnswer);
}

TEST_CASE("rmw: a unit of a serial line that does not answer the read - that inc stops, said; the line is not opened again (#531)" * doctest::test_suite("safety"))
{
    Runtime rt;
    Done done;
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 1000);
    Tag* m = rt.tag("m", TagType::Int, 0, 0, 1000);
    Plc* plc = start_plc(rt, { n, m });
    plc->set_mem(1, 3);
    plc->on_read_row = [](size_t row) { return row == 0 ? Answer::no_answer("unit 2: timeout", 2) : Answer::ok(); };
    press(rt, R"([ { "action": "inc", "tag": "n" }, { "action": "inc", "tag": "m" } ])");
    REQUIRE(until(rt, [&] { return plc->count("write") == 1 && idle(plc); }));
    CHECK(plc->mem(1) == 4);                         // (the next one went on)
    CHECK(plc->count("close") == 0);
    REQUIRE(until(rt, [&] { return notice("n") != nullptr; }));
    CHECK(notice("n")->why == WriteProblem::NoAnswer);
}

TEST_CASE("rmw: what is read is the tag's value, as a read (#531)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 1000);
    Plc* plc = start_plc(rt, { n });
    plc->set_mem(0, 41);
    plc->on_write = [](size_t, const Value&) { return Answer::refused("busy"); };
    press(rt, R"({ "action": "inc", "tag": "n" })");
    REQUIRE(until(rt, [&] { return n->get_number() == 41 && idle(plc); }));
}

TEST_CASE("rmw: refused before anything is sent - a \"wo\" row and an MQTT subscribe tag; a tag of the HMI counts from what it holds (#531)" * doctest::test_suite("safety"))
{
    Runtime rt;
    Done done;
    Tag* wo = rt.tag("wo", TagType::Int, 5, 0, 100);
    Tag* sub = rt.tag("sub", TagType::Int, 5, 0, 100);
    Tag* hmi = rt.tag("hmi", TagType::Int, 5, 0, 6);
    Tag* flag = rt.tag("flag", TagType::Bool, 0);
    wo->set_device({ "plc", true, false });          // (a "wo" row of a PLC: nothing reads it back)
    sub->set_device({ "broker", false, true });      // (an MQTT subscribe: the broker gives it, nothing writes it)
    for(Tag* t : { wo, sub }) {
        const WriteResult r = write_tag(*t, WriteInput::add(1), { WriteFrom::Action });
        CHECK_FALSE(r.ok());
        CHECK(r.problem == WriteProblem::NotWritable);
        CHECK(t->get_number() == 5);
        REQUIRE(notice(t->name()) != nullptr);
        CHECK(notice(t->name())->why == WriteProblem::NotWritable);
    }
    CHECK_FALSE(write_tag(*wo, WriteInput::toggle(), { WriteFrom::Action }).ok());
    // a tag of the HMI: from what it holds, at once, at its limits
    press(rt, R"([ { "action": "inc", "tag": "hmi" }, { "action": "inc", "tag": "hmi" }, { "action": "toggle", "tag": "flag" } ])");
    CHECK(hmi->get_number() == 6);
    CHECK(flag->get_number() == 1);
    press(rt, R"([ { "action": "set", "tag": "hmi", "value": 2 }, { "action": "dec", "tag": "hmi" } ])");
    CHECK(hmi->get_number() == 1);
}

TEST_CASE("rmw: many requests waiting - an inc is never merged with another, nor a set with a set across it (#531)" * doctest::test_suite("safety"))
{
    Runtime rt;
    Done done;
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 100000);
    Plc* plc = start_plc(rt, { n });
    plc->set_mem(0, 0);
    plc->hold_reads();
    press(rt, R"({ "action": "inc", "tag": "n" })");
    REQUIRE(until(rt, [&] { return plc->waiting(); }));
    // more than 64 behind it: past the place where a row keeps one value
    for(int i = 0; i < 70; i++) press(rt, R"({ "action": "inc", "tag": "n" })");
    press(rt, R"({ "action": "set", "tag": "n", "value": 1000 })");
    press(rt, R"({ "action": "inc", "tag": "n" })");
    plc->release_reads();
    REQUIRE(until(rt, [&] { return idle(plc); }, 5000));
    CHECK(plc->count("read n") == 72);
    CHECK(plc->mem(0) == 1001);
    CHECK(plc->count("write n=") == 73);
}

// Q7-2 (re-check before 0.14.0, #533): a held "+" (inc on "on_long_press_repeat", about 10 a second) on a device that
// answers slowly - every repeat was queued, and the value went on counting for seconds after the release
// (q7_held_plus_slow150). The repeat waits for the inc before it; separate presses by a person all count.
TEST_CASE("rmw: a held button's repeat sends the next inc only when the one before is done - separate presses all count (Q7-2)" * doctest::test_suite("safety"))
{
    Runtime rt;
    Done done;
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 1000);
    Plc* plc = start_plc(rt, { n });
    plc->set_mem(0, 10);
    lv_obj_t* scr = ui().build_screen(json::parse(R"({ "name": "held", "children": [ { "type": "button",
        "on_click": { "action": "inc", "tag": "n" }, "on_long_press_repeat": { "action": "inc", "tag": "n" } } ] })"), "");
    REQUIRE(scr);
    lv_obj_t* b = lv_obj_get_child(scr, 0);
    REQUIRE(b);
    auto send = [&](lv_event_code_t ev) { lv_obj_send_event(b, ev, nullptr); rt.pump(); };
    plc->hold_reads();                                   // (a slow device: the first inc's read waits)
    for(int i = 0; i < 10; i++) send(LV_EVENT_LONG_PRESSED_REPEAT);
    REQUIRE(until(rt, [&] { return plc->waiting(); }));
    for(int i = 0; i < 10; i++) send(LV_EVENT_LONG_PRESSED_REPEAT);
    plc->release_reads();                                // (released: one request was left, not 20)
    REQUIRE(until(rt, [&] { return idle(plc); }));
    CHECK(plc->count("read n") == 1);
    CHECK(plc->mem(0) == 11);
    send(LV_EVENT_LONG_PRESSED_REPEAT);                  // (the one before is done: the repeat goes on)
    REQUIRE(until(rt, [&] { return plc->mem(0) == 12 && idle(plc); }));
    plc->hold_reads();                                   // three presses by a person while the device is slow: three
    for(int i = 0; i < 3; i++) send(LV_EVENT_CLICKED);
    REQUIRE(until(rt, [&] { return plc->waiting(); }));
    plc->release_reads();
    REQUIRE(until(rt, [&] { return plc->mem(0) == 15 && idle(plc); }));
    CHECK(plc->count("read n") == 5);
}

TEST_CASE("rmw: an action list is one run of what its scripts read - [set 5, script n = n + 10, inc] writes 16 (#526 Q6-2)" * doctest::test_suite("functional suitability"))
{
    Runtime rt;
    Done done;
    Tag* n = rt.tag("n", TagType::Int, 0, 0, 1000);
    Tag* m = rt.tag("m", TagType::Int, 0, -1, 1000);       // (a tag of the HMI: what a script saw)
    Plc* plc = start_plc(rt, { n });
    SUBCASE("the script reads the set before it; the inc reads what the script wrote") {
        press(rt, R"([ { "action": "set", "tag": "n", "value": 5 }, { "action": "script", "code": "tag.n = tag.n + 10" }, { "action": "inc", "tag": "n" } ])");
        REQUIRE(until(rt, [&] { return plc->count("read n") == 1 && idle(plc); }));
        CHECK(plc->mem(0) == 16);                    // (0.14.0: 11 - the script added 10 to the 0 read before)
    }
    SUBCASE("the run ends with the list: the next press reads the tag's value") {
        press(rt, R"([ { "action": "set", "tag": "n", "value": 5 }, { "action": "script", "code": "tag.m = tag.n" } ])");
        CHECK(m->get_number() == 5);
        press(rt, R"({ "action": "script", "code": "tag.m = tag.n" })");
        CHECK(m->get_number() == 0);                 // (the PLC not read since: the tag still shows 0)
    }
    SUBCASE("an inc before the script: its value is computed when the PLC is read - the script reads the tag's value") {
        press(rt, R"([ { "action": "set", "tag": "n", "value": 5 }, { "action": "inc", "tag": "n" }, { "action": "script", "code": "tag.m = tag.n" } ])");
        CHECK(m->get_number() == 0);
        REQUIRE(until(rt, [&] { return plc->count("read n") == 1 && idle(plc); }));
        CHECK(plc->mem(0) == 6);
    }
}
