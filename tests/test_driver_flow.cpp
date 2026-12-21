// The common connection flow (driver_flow.hpp, #483) against a scripted fake transport: every transition, the write
// queue, the order of writes and reads, the back-off, the serial line.
#include "doctest.h"
#include "comm_watch.hpp"
#include "driver_flow.hpp"
#include "lvgl_fixture.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <thread>

using namespace hml;

namespace {

// A gate the fake's thread can be held at (inside a read or a write) until the test opens it.
struct Gate {
    std::mutex m;
    std::condition_variable cv;
    bool closed = false, waiting = false;
    void close() { std::lock_guard<std::mutex> l(m); closed = true; }
    void open() { { std::lock_guard<std::mutex> l(m); closed = false; } cv.notify_all(); }
    void pass(const std::function<bool()>& give_up)
    {
        std::unique_lock<std::mutex> l(m);
        waiting = closed;
        while(closed && !give_up()) cv.wait_for(l, std::chrono::milliseconds(2));
        waiting = false;
    }
    bool held() { std::lock_guard<std::mutex> l(m); return waiting; }
};

class Fake : public FlowDriver {
public:
    explicit Fake(std::vector<Tag*> rows, std::vector<int> units = { -1, -1 }, FlowConfig c = quick())
        : rows_(std::move(rows)), units_(std::move(units)) { flow_config(c); set_name("fake"); }
    ~Fake() override { stop(); }
    static FlowConfig quick() { FlowConfig c; c.poll_ms = 10; c.timeout_ms = 50; c.reconnect_ms = 5; c.reconnect_max_ms = 40; return c; }

    const char* type() const override { return "fake"; }
    std::string describe() const override { return "here"; }

    // the script: what each call answers (default Ok)
    std::function<Answer()> on_open;
    std::function<Answer(size_t)> on_read;
    std::function<Answer(size_t, const Value&)> on_write;
    std::function<Answer()> on_device;
    std::function<Answer()> on_pump;
    std::atomic<bool> first_values{ true };
    std::atomic<bool> subscription{ false };
    std::atomic<bool> keepalive{ false };
    std::atomic<uint32_t> deadline{ 0 };
    Gate read_gate, write_gate;

    std::vector<std::string> events()
    {
        std::lock_guard<std::mutex> l(m_);
        return ev_;
    }
    void clear() { std::lock_guard<std::mutex> l(m_); ev_.clear(); }
    size_t count(const std::string& e)
    {
        std::lock_guard<std::mutex> l(m_);
        return static_cast<size_t>(std::count(ev_.begin(), ev_.end(), e));
    }
    std::vector<uint32_t> backoffs()
    {
        std::lock_guard<std::mutex> l(m_);
        return backoffs_;
    }
    void write_tag(Tag& t, double v) { on_tag_changed(t, Value::number(v, TagType::Int), nullptr); }
    using FlowDriver::write_pending;
    using FlowDriver::flow_status_tag;
    using FlowDriver::queue_write;
    bool alive() const { return running(); }
    // which unit reads which tag (Driver::unit_reads_tag; set before start)
    std::map<const Tag*, int> tag_unit;
    bool unit_reads_tag(int unit, const Tag& t) const override { auto it = tag_unit.find(&t); return it != tag_unit.end() && it->second == unit; }

protected:
    Answer open() override
    {
        add("open");
        { std::lock_guard<std::mutex> l(m_); backoffs_.push_back(backoff_ms()); }
        return on_open ? on_open() : Answer::ok();
    }
    void close() override { add("close"); }
    size_t read_requests() const override { return units_.size(); }
    int read_unit(size_t i) const override { return units_[i]; }
    Answer read(size_t i) override
    {
        add("read " + std::to_string(i));
        read_gate.pass([this] { return !running(); });
        if(!running()) return Answer::no_answer("stopped");
        for(Tag* t : rows_) if(write_pending(*t)) add("pending " + t->name());
        return on_read ? on_read(i) : Answer::ok();
    }
    Source source() const override { return subscription ? Source::Subscription : Source::Polling; }
    Answer pump(uint32_t ms) override
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms < 2 ? ms : 2));
        return on_pump ? on_pump() : Answer::ok();
    }
    bool all_first_values() const override { return first_values; }
    Liveness liveness() const override { return keepalive ? Liveness::KeepAlive : FlowDriver::liveness(); }
    uint32_t keepalive_deadline_ms() const override { return deadline; }
    void unit_answering(int unit, bool answering) override { add("unit " + std::to_string(unit) + (answering ? " answers" : " silent")); }
    size_t write_rows() const override { return rows_.size(); }
    Tag& write_row_tag(size_t row) const override { return *rows_[row]; }
    std::string misfit(size_t row, const Value& v) const override { (void)row; return v.as_number() > 1000 ? "too big" : ""; }
    Answer write(size_t row, const Value& v) override
    {
        add("write " + rows_[row]->name() + "=" + v.format());
        write_gate.pass([this] { return !running(); });
        if(!running()) return Answer::no_answer("stopped");
        return on_write ? on_write(row, v) : Answer::ok();
    }
    Answer device(const DeviceRequest& rq, DeviceResult& rs) override
    {
        add("device " + rq.address);
        rs.ok = true;
        return on_device ? on_device() : Answer::ok();
    }

private:
    void add(const std::string& e) { std::lock_guard<std::mutex> l(m_); ev_.push_back(e); }
    std::vector<Tag*> rows_;
    std::vector<int> units_;
    std::mutex m_;
    std::vector<std::string> ev_;
    std::vector<uint32_t> backoffs_;
};

// Pumps the tag store (the main loop) until pred, at most ms.
bool until(hmltest::Runtime& rt, const std::function<bool()>& pred, uint32_t ms = 2000)
{
    const auto t0 = std::chrono::steady_clock::now();
    while(!pred()) {
        if(std::chrono::steady_clock::now() - t0 > std::chrono::milliseconds(ms)) return false;
        rt.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

Fake* add(hmltest::Runtime& rt, std::unique_ptr<Fake> f)
{
    Fake* p = f.get();
    rt.drivers.add(std::move(f));
    REQUIRE(p->start());
    return p;
}

std::vector<std::string> rows_named(const std::vector<std::string>& ev, const std::string& prefix)
{
    std::vector<std::string> out;
    for(const auto& e : ev) if(e.rfind(prefix, 0) == 0) out.push_back(e);
    return out;
}

size_t index_of(const std::vector<std::string>& ev, const std::string& e, size_t from = 0)
{
    for(size_t i = from; i < ev.size(); i++) if(ev[i] == e) return i;
    return SIZE_MAX;
}

std::mutex s_log_lock;
std::vector<std::string> s_log;
void log_sink(LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(s_log_lock); s_log.push_back(m); }
size_t logged(const std::string& part)
{
    std::lock_guard<std::mutex> l(s_log_lock);
    size_t n = 0;
    for(const auto& m : s_log) if(m.find(part) != std::string::npos) n++;
    return n;
}
struct LogCapture {
    LogCapture() { { std::lock_guard<std::mutex> l(s_log_lock); s_log.clear(); } set_log_sink(log_sink); }
    ~LogCapture() { set_log_sink(nullptr); }
};

const WriteNotice* notice(const std::vector<WriteNotice>& ns, const std::string& tag)
{
    for(const auto& n : ns) if(n.tag == tag) return &n;
    return nullptr;
}

} // namespace

TEST_CASE("flow: T1 / T2 / T4 - connected, a whole round read, writes taken, status 1")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    Tag* ok = rt.tag("ok", TagType::Bool);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a });
    f->flow_status_tag(ok);
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }));
    CHECK(d->link_state() == 1);
    CHECK(d->link_read());
    CHECK(d->link_polls() >= 1);
    CHECK(ok->get().as_number() == 1);
    const auto ev = d->events();
    REQUIRE(ev.size() >= 3);
    CHECK(ev[0] == "open");
    CHECK(ev[1] == "read 0");
    CHECK(ev[2] == "read 1");
    CHECK(rt.wait_writable(2000));
    d->stop();
    CHECK(d->state() == FlowDriver::State::Stopped);
    CHECK(d->link_state() == 0);
    CHECK(ok->get().as_number() == 0);
}

TEST_CASE("flow: T3 - cannot connect: said once, status 0, back-off doubles up to the cap")
{
    hmltest::Runtime rt;
    LogCapture lc;
    Tag* a = rt.tag("a", TagType::Int);
    Tag* ok = rt.tag("ok", TagType::Bool, 1);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a });
    f->on_open = [] { return Answer::no_answer("refused"); };
    f->flow_status_tag(ok);
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->backoffs().size() >= 6; }));
    d->stop();
    const auto b = d->backoffs();
    CHECK(b[0] == 5);
    CHECK(b[1] == 10);
    CHECK(b[2] == 20);
    CHECK(b[3] == 40);
    CHECK(b[4] == 40);          // (the cap)
    CHECK(d->count("read 0") == 0);
    CHECK(d->count("close") >= 5);
    CHECK(ok->get().as_number() == 0);
    CHECK(logged("cannot connect (refused)") == 1);
    CHECK(d->link_state() == 0);
}

TEST_CASE("flow: the back-off starts again only once a round was read - not at the connect")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a });
    std::atomic<bool> fail{ true };
    f->on_read = [&](size_t) { return fail ? Answer::no_answer("timeout") : Answer::ok(); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->backoffs().size() >= 4; }));
    auto b = d->backoffs();
    CHECK(b[0] == 5);
    CHECK(b[1] == 10);          // (connected each time, never read: no reset)
    CHECK(b[2] == 20);
    CHECK(b[3] == 40);
    fail = false;
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }));
    CHECK(d->backoff_ms() == 5);  // T4: from reconnect_ms again
    const size_t opens = d->backoffs().size();
    fail = true;
    REQUIRE(until(rt, [&] { return d->backoffs().size() > opens; }));
    CHECK(d->backoffs()[opens] == 10);       // (one wait of 5 ms, then doubled)
    d->stop();
}

TEST_CASE("flow: T5 - a read without an answer: closed, link down, status 0, connected again")
{
    hmltest::Runtime rt;
    LogCapture lc;
    Tag* a = rt.tag("a", TagType::Int);
    Tag* ok = rt.tag("ok", TagType::Bool);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a });
    std::atomic<int> reads{ 0 };
    f->on_read = [&](size_t) { return ++reads == 5 ? Answer::no_answer("timeout") : Answer::ok(); };
    f->flow_status_tag(ok);
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->count("open") >= 2 && d->state() == FlowDriver::State::Running; }));
    const auto ev = d->events();
    const size_t close_at = index_of(ev, "close");
    REQUIRE(close_at != SIZE_MAX);
    CHECK(ev[close_at - 1] == "read 0");              // (the fifth read: the third round's first)
    CHECK(ev[close_at + 1] == "open");
    CHECK(logged("communication error (reading: timeout), reconnecting") == 1);
    CHECK(d->link_epoch() == 2);
    d->stop();
}

TEST_CASE("flow: a broken answer is T5 too; a refused read is not (T6)")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a });
    std::atomic<int> reads{ 0 };
    f->on_read = [&](size_t i) {
        const int n = ++reads;
        if(i == 1) return Answer::refused("end code 4031");         // (always: still read done)
        return n == 7 ? Answer::broken("answer to another request") : Answer::ok();
    };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }));
    CHECK(d->link_read());                                         // (a refused read counts as read)
    REQUIRE(until(rt, [&] { return d->count("close") == 1; }));
    CHECK(reads.load() >= 7);
    d->stop();
}

TEST_CASE("flow: writes are refused before the device was read on the connection")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a });
    f->read_gate.close();
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->read_gate.held(); }));
    CHECK(d->state() == FlowDriver::State::Initialising);
    CHECK(d->link_state() == 1);
    d->write_tag(*a, 5);
    CHECK_FALSE(d->writes_waiting());
    CHECK_FALSE(d->write_pending(*a));
    d->read_gate.open();
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }));
    REQUIRE(rt.wait_writable());
    CHECK(d->count("write a=5") == 0);                              // (not kept for later: rule A)
    d->write_tag(*a, 6);
    REQUIRE(until(rt, [&] { return d->count("write a=6") == 1; }));
    d->stop();
}

TEST_CASE("flow: a write goes before the next read; the read of a tag being written is told (read-skip guard)")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    Fake* d = add(rt, std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ -1, -1, -1 }));
    REQUIRE(rt.wait_writable());
    d->read_gate.close();
    REQUIRE(until(rt, [&] { return d->read_gate.held(); }));
    const std::string at = d->events().back();                      // the read the thread is held in
    d->write_tag(*a, 9);
    CHECK(d->write_pending(*a));
    CHECK(d->writes_waiting());
    d->read_gate.open();
    REQUIRE(until(rt, [&] { return d->count("write a=9") == 1; }));
    const auto ev = d->events();
    const size_t p = index_of(ev, "pending a");                     // (the read held: a write of a waits - not applied)
    REQUIRE(p != SIZE_MAX);
    REQUIRE(p > 0);
    CHECK(ev[p - 1] == at);
    CHECK(ev[p + 1] == "write a=9");                                // (straight after that read, before the next one)
    CHECK(d->count("pending a") == 1);
    CHECK_FALSE(d->write_pending(*a));
    d->stop();
}

TEST_CASE("flow: a write between two rounds wakes the wait and goes out at once")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    FlowDriver::FlowConfig c = Fake::quick();
    c.poll_ms = 60000;
    Fake* d = add(rt, std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ -1 }, c));
    REQUIRE(rt.wait_writable());
    REQUIRE(until(rt, [&] { return d->count("read 0") == 1 && !d->read_gate.held(); }));
    const auto t0 = std::chrono::steady_clock::now();
    d->write_tag(*a, 3);
    REQUIRE(until(rt, [&] { return d->count("write a=3") == 1; }, 1000));
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(500));
    CHECK(d->count("read 0") == 1);                                  // (the round's time is kept: no read yet)
    d->stop();
}

TEST_CASE("flow: the write queue - in order up to 64, then the newest value of a row at the end, at most 2048")
{
    hmltest::Runtime rt;
    LogCapture lc;
    std::vector<Tag*> rows;
    for(int i = 0; i < 2050; i++) rows.push_back(rt.tag("t" + std::to_string(i), TagType::Int));
    Fake* d = add(rt, std::make_unique<Fake>(rows, std::vector<int>{ -1 }));
    REQUIRE(rt.wait_writable());
    d->read_gate.close();
    REQUIRE(until(rt, [&] { return d->read_gate.held(); }));
    write_notices_clear();
    d->clear();
    for(int i = 0; i < 64; i++) d->write_tag(*rows[static_cast<size_t>(i)], 1);   // 64 in order
    d->write_tag(*rows[0], 2);                                     // the 65th: t0 has a place - its newest value goes to the end
    d->write_tag(*rows[1], 2);
    for(int i = 64; i < 2048; i++) d->write_tag(*rows[static_cast<size_t>(i)], 1);   // 2048 waiting now
    d->write_tag(*rows[2048], 1);                                  // full: the oldest (t2 = 1) gives its place
    d->write_tag(*rows[2049], 1);                                  // ... and t3
    const auto ns = write_notices(millis(), 60000);
    REQUIRE(notice(ns, "t2") != nullptr);
    CHECK(notice(ns, "t2")->why == WriteProblem::QueueFull);
    CHECK_FALSE(d->write_pending(*rows[2]));
    CHECK(d->write_pending(*rows[0]));
    d->read_gate.open();
    REQUIRE(until(rt, [&] { return d->count("write t2049=1") == 1; }, 5000));
    const auto w = rows_named(d->events(), "write ");
    REQUIRE(w.size() == 2048);
    CHECK(w[0] == "write t4=1");                                   // (t0, t1 moved to the end; t2, t3 dropped)
    CHECK(w[59] == "write t63=1");
    CHECK(w[60] == "write t0=2");
    CHECK(w[61] == "write t1=2");
    CHECK(w[62] == "write t64=1");
    CHECK(w[2047] == "write t2049=1");
    CHECK(logged("t2' = 1 was waiting to be sent when too many writes were waiting") == 1);
    d->stop();
}

TEST_CASE("flow: a value that does not fit is not queued; NotSent from the driver is DoesNotFit")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a });
    f->on_write = [](size_t, const Value&) { return Answer::not_sent("only the PLC knows"); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(rt.wait_writable());
    write_notices_clear();
    d->write_tag(*a, 5000);
    CHECK_FALSE(d->writes_waiting());
    d->write_tag(*a, 7);
    REQUIRE(until(rt, [&] { return d->count("write a=7") == 1 && !d->writes_waiting(); }));
    const auto ns = write_notices(millis(), 60000);
    const auto* n = notice(ns, "a");
    REQUIRE(n);
    CHECK(n->why == WriteProblem::DoesNotFit);
    CHECK(d->state() == FlowDriver::State::Running);
    d->stop();
}

// Those waiting behind it are said with the reason the connection was given up for: "no answer" when the device did not
// answer (the connection did not go first - a held button's OFF said "no connection" there: #483, Q4-7), "no connection"
// when it broke.
TEST_CASE("flow: T5 with writes - the one on the wire NoAnswer, those waiting dropped, nothing sent after the reconnect")
{
    bool broken = false;
    SUBCASE("the device does not answer") { broken = false; }
    SUBCASE("the connection breaks") { broken = true; }
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    Tag* b = rt.tag("b", TagType::Int);
    Tag* c = rt.tag("c", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a, b, c });
    f->on_write = [broken](size_t row, const Value&) { return row != 0 ? Answer::ok() : broken ? Answer::broken("reset") : Answer::no_answer("timeout"); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(rt.wait_writable());
    write_notices_clear();
    d->write_gate.close();
    d->write_tag(*a, 1);
    REQUIRE(until(rt, [&] { return d->write_gate.held(); }));
    d->write_tag(*b, 2);
    d->write_tag(*c, 3);
    d->write_gate.open();
    REQUIRE(until(rt, [&] { return d->count("open") >= 2 && d->state() == FlowDriver::State::Running; }));
    const auto ns = write_notices(millis(), 60000);
    REQUIRE(notice(ns, "a"));
    CHECK(notice(ns, "a")->why == WriteProblem::NoAnswer);
    const WriteProblem behind = broken ? WriteProblem::NotConnected : WriteProblem::NoAnswer;
    REQUIRE(notice(ns, "b"));
    CHECK(notice(ns, "b")->why == behind);
    REQUIRE(notice(ns, "c"));
    CHECK(notice(ns, "c")->why == behind);
    CHECK(d->count("write b=2") == 0);
    CHECK(d->count("write c=3") == 0);
    CHECK_FALSE(d->write_pending(*b));
    CHECK_FALSE(d->writes_waiting());
    d->stop();
}

TEST_CASE("flow: a write accepted in the instant the connection goes is not kept - it does not wait through the failed tries to go out before the next connection is read (review Q5A-6)" * doctest::test_suite("safety"))
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    std::atomic<bool> silent{ false }, refuse{ false };
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ -1 });
    f->on_read = [&](size_t) { return silent ? Answer::no_answer("timeout") : Answer::ok(); };
    f->on_open = [&] { return refuse ? Answer::broken("refused") : Answer::ok(); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(rt.wait_writable());
    write_notices_clear();
    refuse = true;
    silent = true;
    REQUIRE(until(rt, [&] { return d->count("open") >= 2 && d->link_state() == 0; }));     // lost (T5), and a try that failed (T3)
    // the UI thread had passed accept_write just before the loss (a window of ~100 ns): its write comes to the queue now
    CHECK_FALSE(d->queue_write(0, Value::number(7, TagType::Int)));
    CHECK_FALSE(d->writes_waiting());
    CHECK_FALSE(d->write_pending(*a));
    const auto ns = write_notices(millis(), 60000);
    REQUIRE(notice(ns, "a"));
    CHECK(notice(ns, "a")->why == WriteProblem::NotConnected);
    d->clear();
    refuse = false;
    silent = false;
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running && d->count("read 0") >= 3; }));
    CHECK(d->count("write a=7") == 0);                        // (was: written first on the new connection, before its first read)
    d->stop();
}

TEST_CASE("flow: System > Addresses - after the writes, before the next read; failed when the connection goes")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a });
    std::atomic<bool> lose{ false };
    f->on_device = [&] { return lose ? Answer::no_answer("timeout") : Answer::ok(); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(rt.wait_writable());
    d->read_gate.close();
    REQUIRE(until(rt, [&] { return d->read_gate.held(); }));
    DeviceRequest rq;
    rq.address = "D100";
    const uint64_t id = d->device_post(rq);
    d->write_tag(*a, 4);
    d->clear();
    d->read_gate.open();
    DeviceResult rs;
    REQUIRE(until(rt, [&] { return d->device_take(id, rs); }));
    CHECK(rs.ok);
    // (the answer is taken as soon as the thread hands it over - the read after it may not have begun yet: wait for it,
    // or ev[dv + 1] is read past the end, which crashed now and then)
    REQUIRE(until(rt, [&] { const auto e = d->events(); const size_t i = index_of(e, "device D100"); return i != SIZE_MAX && i + 1 < e.size(); }));
    const auto ev = d->events();
    const size_t w = index_of(ev, "write a=4"), dv = index_of(ev, "device D100");
    REQUIRE(w != SIZE_MAX);
    REQUIRE(dv + 1 < ev.size());
    CHECK(dv == w + 1);
    CHECK(ev[dv + 1].rfind("read ", 0) == 0);
    lose = true;
    const uint64_t id2 = d->device_post(rq);
    DeviceResult rs2;
    REQUIRE(until(rt, [&] { return d->device_take(id2, rs2); }));
    CHECK_FALSE(rs2.error.empty());
    REQUIRE(until(rt, [&] { return d->count("close") >= 1; }));
    d->stop();
}

TEST_CASE("flow: System > Addresses between two rounds - the request ends the wait and is served at once, not at the next round (review Q5A-7)")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    FlowDriver::FlowConfig c = Fake::quick();
    c.poll_ms = 1500;                                        // (as poll_ms 10 s: the page gave up before the next round)
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ -1 }, c);
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running && d->count("read 0") == 1; }));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));          // (in the wait now)
    d->clear();
    DeviceRequest rq;
    rq.address = "D100";
    const auto t0 = std::chrono::steady_clock::now();
    const uint64_t id = d->device_post(rq);
    DeviceResult rs;
    REQUIRE(until(rt, [&] { return d->device_take(id, rs); }, 1300));
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(500));
    CHECK(rs.ok);
    CHECK(d->count("read 0") == 0);                          // (served in the wait: no round came first)
    // ... and the wait goes on: the next round comes at its time, not at once
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    CHECK(d->count("read 0") == 0);
    d->stop();
}

TEST_CASE("flow: serial line T10 - a unit that does not answer is greyed and skipped in the round, the line goes on")
{
    hmltest::Runtime rt;
    LogCapture lc;
    Tag* a = rt.tag("a", TagType::Int);
    FlowDriver::FlowConfig c = Fake::quick();
    c.shared_line = true;
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ 1, 2, 2, 3 }, c);
    std::atomic<bool> silent{ true };
    f->on_read = [&](size_t i) { return (i == 1 || i == 2) && silent ? Answer::no_answer("timeout", 2) : Answer::ok(); };
    f->on_write = [](size_t, const Value&) { return Answer::no_answer("timeout", 2); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }));     // (units 1 and 3 answered: read done)
    CHECK(d->not_answering() == std::vector<std::string>{ "unit 2" });
    CHECK(d->count("unit 2 silent") == 1);
    REQUIRE(until(rt, [&] { return d->count("read 3") >= 3; }));
    CHECK(d->count("read 2") == 0);                                 // (the second request of unit 2: skipped)
    CHECK(d->count("close") == 0);
    CHECK(logged("unit 2 does not answer") == 1);
    REQUIRE(rt.wait_writable());
    d->write_tag(*a, 8);                                           // (sent - and its no answer said, no re-init)
    REQUIRE(until(rt, [&] { return d->count("write a=8") == 1 && !d->writes_waiting(); }));
    CHECK(d->count("close") == 0);
    silent = false;
    REQUIRE(until(rt, [&] { return d->count("unit 2 answers") == 1; }));
    CHECK(d->not_answering().empty());
    CHECK(d->state() == FlowDriver::State::Running);
    d->stop();
}

TEST_CASE("flow: serial line T11 - a round in which no unit answers is a timeout of the line")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    FlowDriver::FlowConfig c = Fake::quick();
    c.shared_line = true;
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ 1, 2 }, c);
    f->on_read = [](size_t i) { return Answer::no_answer("timeout", static_cast<int>(i) + 1); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->count("open") >= 2; }));
    CHECK(d->count("close") >= 1);
    CHECK(d->link_polls() == 0);
    CHECK_FALSE(d->link_read());
    d->stop();
}

// #523: one rule for serial lines and TCP - a unit's timeout is the unit's; the path is made anew only when no unit has
// answered in its latest read (an error answer is an answer, a unit not read yet is not; one unit: its timeout).
TEST_CASE("flow: units on a connection of their own (a TCP gateway) - a unit's timeout is the unit's, not the connection's (#523)")
{
    hmltest::Runtime rt;
    LogCapture lc;
    Tag* a = rt.tag("a", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ 1, 2, 3 });       // (not a shared line)
    std::atomic<bool> silent{ true };
    f->on_read = [&](size_t i) { return i == 1 && silent ? Answer::no_answer("unit 2: timeout", 2) : Answer::ok(); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }));
    CHECK(d->not_answering() == std::vector<std::string>{ "unit 2" });
    REQUIRE(until(rt, [&] { return d->count("read 2") >= 4; }));
    CHECK(d->count("close") == 0);
    CHECK(d->count("open") == 1);
    CHECK(d->count("unit 2 silent") == 1);
    CHECK(logged("unit 2 does not answer") == 1);
    CHECK(logged("communication error") == 0);
    silent = false;
    REQUIRE(until(rt, [&] { return d->count("unit 2 answers") == 1; }));
    CHECK(d->not_answering().empty());
    CHECK(d->count("close") == 0);
    d->stop();
}

TEST_CASE("flow: the path is made anew when no unit answered its latest read - every unit silent, after a round in which one answered too (#523)")
{
    hmltest::Runtime rt;
    LogCapture lc;
    Tag* a = rt.tag("a", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ 1, 2, 3 });
    std::atomic<int> rounds{ 0 };         // rounds 1 - 3: unit 2 silent (resting in some of them: T15); from round 4 on: all silent
    f->on_read = [&](size_t i) {
        if(i == 0) rounds++;
        return rounds > 3 || i == 1 ? Answer::no_answer("timeout", static_cast<int>(i) + 1) : Answer::ok();
    };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->count("close") >= 1; }));
    const auto ev = d->events();
    const size_t close_at = index_of(ev, "close");
    REQUIRE(close_at != SIZE_MAX);
    const std::vector<std::string> before(ev.begin(), ev.begin() + static_cast<std::ptrdiff_t>(close_at));
    CHECK(rows_named(before, "read 0").size() == 4);
    CHECK(rows_named(before, "read 2").size() == 4);
    CHECK(ev[close_at - 1] == "read 2");              // (round 4: units 1 and 2 silent - unit 3 answered its latest: no re-init yet)
    CHECK(logged("communication error (reading: no unit answers), reconnecting") == 1);
    // a re-init is a start: no unit is said to be not answering until it is read on the new connection
    CHECK(d->not_answering().empty());
    d->stop();
}

TEST_CASE("flow: an error answer counts as answered; a first round in which no unit answers is a timeout of the path (#523)")
{
    {
        hmltest::Runtime rt;
        Tag* a = rt.tag("a", TagType::Int);
        auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ 1, 2 });
        f->on_read = [](size_t i) { return i == 0 ? Answer::refused("exception 2") : Answer::no_answer("timeout", 2); };
        Fake* d = add(rt, std::move(f));
        REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running && d->count("read 1") >= 4; }));
        CHECK(d->count("close") == 0);                // (unit 1 refuses - it answers: the path is there)
        CHECK(d->not_answering() == std::vector<std::string>{ "unit 2" });
        d->stop();
    }
    hmltest::Runtime rt;
    Tag* b = rt.tag("b", TagType::Int);
    auto g = std::make_unique<Fake>(std::vector<Tag*>{ b }, std::vector<int>{ 1, 2 });
    g->on_read = [](size_t i) { return Answer::no_answer("timeout", static_cast<int>(i) + 1); };
    Fake* e = add(rt, std::move(g));
    REQUIRE(until(rt, [&] { return e->count("open") >= 2; }));
    e->stop();
    const auto ev = e->events();
    // (unit 1's timeout alone does not re-init: unit 2 was not read yet)
    CHECK(index_of(ev, "read 0") < index_of(ev, "read 1"));
    CHECK(index_of(ev, "read 1") < index_of(ev, "close"));
    CHECK(rows_named(std::vector<std::string>(ev.begin(), ev.begin() + static_cast<std::ptrdiff_t>(std::min(index_of(ev, "close"), ev.size()))), "read ").size() == 2);
    CHECK(e->link_polls() == 0);
}

TEST_CASE("flow: one unit (or a driver without units) - its timeout is the path's at once, the rest of the round is not read (#523, as before)")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    FlowDriver::FlowConfig c = Fake::quick();
    c.shared_line = true;
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ 1, 1 }, c);
    f->on_read = [](size_t) { return Answer::no_answer("unit 1: timeout", 1); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->count("open") >= 2; }));
    d->stop();
    const auto ev = d->events();
    REQUIRE(ev.size() >= 3);
    CHECK(ev[1] == "read 0");
    CHECK(ev[2] == "close");
    CHECK(d->count("unit 1 silent") == 0);
}

// #523 (T15): a unit whose read got no answer rests - the rounds' reads skip it for reconnect_ms, twice as long after
// each further timeout (up to reconnect_max_ms); a read it answers brings it back to every round. Writes are not held.
namespace {
using Clock = std::chrono::steady_clock;
long gap_ms(Clock::time_point a, Clock::time_point b) { return static_cast<long>(std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count()); }
} // namespace

TEST_CASE("flow: a unit that does not answer rests - asked after reconnect_ms, twice as long after each timeout up to the cap; the others every round; a write goes at once and does not end the rest (#523)")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    FlowDriver::FlowConfig c = Fake::quick();
    c.reconnect_ms = 60;
    c.reconnect_max_ms = 240;
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ 1, 2, 3, 4 }, c);
    std::mutex m;
    std::vector<Clock::time_point> asks;             // the reads of unit 3
    std::vector<Clock::time_point> writes;
    std::atomic<bool> silent{ true }, write_silent{ false };
    f->on_read = [&](size_t i) {
        if(i != 2) return Answer::ok();
        { std::lock_guard<std::mutex> l(m); asks.push_back(Clock::now()); }
        return silent ? Answer::no_answer("unit 3: timeout", 3) : Answer::ok();
    };
    f->on_write = [&](size_t, const Value&) {
        { std::lock_guard<std::mutex> l(m); writes.push_back(Clock::now()); }
        return write_silent ? Answer::no_answer("unit 3: timeout", 3) : Answer::ok();
    };
    Fake* d = add(rt, std::move(f));
    auto n_asks = [&] { std::lock_guard<std::mutex> l(m); return asks.size(); };
    auto ask = [&](size_t k) { std::lock_guard<std::mutex> l(m); return asks[k]; };
    REQUIRE(until(rt, [&] { return n_asks() >= 5; }, 4000));
    // a write to the resting unit, answered: it goes at once - and the rest goes on (reads decide)
    REQUIRE(rt.wait_writable());
    const auto asked_at = Clock::now();
    d->write_tag(*a, 8);
    REQUIRE(until(rt, [&] { return n_asks() >= 6 && d->count("write a=8") == 1; }, 4000));
    {
        std::lock_guard<std::mutex> l(m);
        REQUIRE(writes.size() == 1);
        CHECK(gap_ms(asked_at, writes[0]) < 60);
    }
    // the gaps between the asks of unit 3: 60, 120, 240, 240 (the cap), 240 (the write did not end it)
    const long want[5] = { 60, 120, 240, 240, 240 };
    for(size_t k = 0; k < 5; k++) {
        const long g = gap_ms(ask(k), ask(k + 1));
        INFO("gap ", k, ": ", g, " ms");
        CHECK(g >= want[k] - 2);                     // (millis() counts whole ms)
        CHECK(g < 2 * want[k]);
    }
    // units 1, 2 and 4 are read in every round; unit 3 in few of them
    CHECK(d->count("read 0") >= 4 * d->count("read 2"));
    CHECK(d->count("read 3") + 1 >= d->count("read 0"));
    CHECK(d->count("read 1") + 1 >= d->count("read 0"));
    CHECK(d->count("close") == 0);
    CHECK(d->count("unit 3 silent") == 1);
    CHECK(d->not_answering() == std::vector<std::string>{ "unit 3" });
    // a write it does not answer: "no answer", no re-init, the rest goes on
    write_notices_clear();
    write_silent = true;
    d->write_tag(*a, 9);
    REQUIRE(until(rt, [&] { return n_asks() >= 7 && d->count("write a=9") == 1; }, 4000));
    CHECK(gap_ms(ask(5), ask(6)) >= 238);
    REQUIRE(until(rt, [&] { const auto ns = write_notices(millis(), 60000); const WriteNotice* w = notice(ns, "a"); return w && w->why == WriteProblem::NoAnswer; }));
    CHECK(d->count("close") == 0);
    write_notices_clear();
    // it answers a read: every round again
    silent = false;
    REQUIRE(until(rt, [&] { return d->count("unit 3 answers") == 1; }, 4000));
    d->clear();
    REQUIRE(until(rt, [&] { return d->count("read 0") >= 10; }));
    CHECK(d->count("read 2") + 1 >= d->count("read 0"));
    CHECK(d->not_answering().empty());
    d->stop();
}

TEST_CASE("flow: a resting unit keeps its latest read - the others falling silent make the path anew without asking it; the re-init clears the rests (#523)")
{
    hmltest::Runtime rt;
    LogCapture lc;
    Tag* a = rt.tag("a", TagType::Int);
    FlowDriver::FlowConfig c = Fake::quick();
    c.reconnect_ms = 30;
    c.reconnect_max_ms = 2000;
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ 1, 2, 3, 4 }, c);
    std::atomic<int> timeouts3{ 0 };
    std::atomic<bool> all_silent{ false };
    f->on_read = [&](size_t i) {
        if(i == 2) { timeouts3++; return Answer::no_answer("unit 3: timeout", 3); }
        if(i == 0 && timeouts3 >= 5) all_silent = true;       // (after the fifth timeout of unit 3 - its rest is 480 ms now - no unit answers)
        return all_silent ? Answer::no_answer("timeout", static_cast<int>(i) + 1) : Answer::ok();
    };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->count("open") >= 2; }, 4000));
    REQUIRE(until(rt, [&] { return d->count("open") >= 3; }, 4000));
    d->stop();
    const auto ev = d->events();
    const size_t close_at = index_of(ev, "close");
    REQUIRE(close_at != SIZE_MAX);
    // unit 3 was asked five times, not again after its fifth timeout: units 1, 2 and 4 alone decided the re-init
    CHECK(rows_named(std::vector<std::string>(ev.begin(), ev.begin() + static_cast<std::ptrdiff_t>(close_at)), "read 2").size() == 5);
    CHECK(ev[close_at - 1] == "read 3");
    CHECK(logged("communication error (reading: no unit answers), reconnecting") == 1);
    // the re-init is a start: on the new connection unit 3 is asked in the first round, its rest of 480 ms is gone
    const size_t open2 = index_of(ev, "open", close_at);
    REQUIRE(open2 != SIZE_MAX);
    const size_t close2 = index_of(ev, "close", open2);
    REQUIRE(close2 != SIZE_MAX);
    const std::vector<std::string> round2(ev.begin() + static_cast<std::ptrdiff_t>(open2 + 1), ev.begin() + static_cast<std::ptrdiff_t>(close2));
    CHECK(round2 == std::vector<std::string>{ "read 0", "unit 1 silent", "read 1", "unit 2 silent", "read 2", "unit 3 silent", "read 3" });
}

TEST_CASE("flow: serial line T12 - a broken stream is T5")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    FlowDriver::FlowConfig c = Fake::quick();
    c.shared_line = true;
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ 1, 2 }, c);
    f->on_read = [](size_t i) { return i == 1 ? Answer::broken("port gone") : Answer::ok(); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->count("open") >= 2; }));
    CHECK(d->count("close") >= 1);
    d->stop();
}

TEST_CASE("flow: T9 - stop while a request waits for its answer")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    Tag* ok = rt.tag("ok", TagType::Bool);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a });
    f->flow_status_tag(ok);
    Fake* d = add(rt, std::move(f));
    REQUIRE(rt.wait_writable());
    d->read_gate.close();
    REQUIRE(until(rt, [&] { return d->read_gate.held(); }));
    const auto t0 = std::chrono::steady_clock::now();
    d->stop();
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(500));
    CHECK(d->state() == FlowDriver::State::Stopped);
    CHECK(d->events().back() == "close");
    CHECK(d->link_state() == 0);
    CHECK(ok->get().as_number() == 0);
}

TEST_CASE("flow: zero requests - read done at once (liveness None); a subscription - read done at the first values")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    Fake* d = add(rt, std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{}));
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }));
    CHECK(d->link_read());
    // ... and with nothing to read, System > Addresses is still served (an SLMP driver with an empty map: #483 SLMP)
    DeviceRequest rq;
    rq.address = "D100";
    const uint64_t id = d->device_post(rq);
    DeviceResult rs;
    REQUIRE(until(rt, [&] { return d->device_take(id, rs); }));
    CHECK(rs.ok);
    d->stop();

    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{});
    f->subscription = true;
    f->first_values = false;
    Fake* s = add(rt, std::move(f));
    CHECK_FALSE(s->link_polls_cyclically());
    CHECK(s->link_reports_reads());
    REQUIRE(until(rt, [&] { return s->state() == FlowDriver::State::Initialising; }));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK_FALSE(s->link_read());
    s->first_values = true;
    REQUIRE(until(rt, [&] { return s->state() == FlowDriver::State::Running; }));
    CHECK(s->link_read());
    REQUIRE(until(rt, [&] { return s->takes_writes(); }));        // (d is stopped: wait_writable would wait for it)
    s->write_tag(*a, 2);
    REQUIRE(until(rt, [&] { return s->count("write a=2") == 1; }));
    s->stop();
}

TEST_CASE("flow: a subscription that is lost, a keep-alive that is missed: T5")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{});
    f->subscription = true;
    std::atomic<int> pumps{ 0 };
    f->on_pump = [&] { return ++pumps == 10 ? Answer::broken("session closed") : Answer::ok(); };
    Fake* s = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return s->count("close") == 1; }));
    s->stop();

    auto g = std::make_unique<Fake>(std::vector<Tag*>{ a });
    g->keepalive = true;
    Fake* k = add(rt, std::move(g));
    REQUIRE(until(rt, [&] { return k->state() == FlowDriver::State::Running; }));
    k->deadline = millis() + 30;
    REQUIRE(until(rt, [&] { return k->count("close") == 1; }));
    k->deadline = 0;
    k->stop();
}

TEST_CASE("flow: a round later than poll_ms three times in a row is said once")
{
    hmltest::Runtime rt;
    LogCapture lc;
    Tag* a = rt.tag("a", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ -1 });
    f->on_read = [](size_t) { std::this_thread::sleep_for(std::chrono::milliseconds(15)); return Answer::ok(); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->count("read 0") >= 6; }));
    d->stop();
    CHECK(logged("a round of reading takes") == 1);
    CHECK(d->last_round_ms() >= 10);
}

TEST_CASE("flow: a device that takes the connection and never answers - a bounded number of lines, not two at every back-off (#483)")
{
    hmltest::Runtime rt;
    LogCapture lc;
    Tag* a = rt.tag("a", TagType::Int);
    FlowDriver::FlowConfig c = Fake::quick();
    c.reconnect_max_ms = 5;                           // (a short back-off: many tries in a short test)
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ -1, -1 }, c);
    std::atomic<int> opens{ 0 };
    std::atomic<bool> answer{ false }, refuse_some{ false };
    f->on_open = [&] { return refuse_some && ++opens % 2 == 0 ? Answer::no_answer("refused") : Answer::ok(); };
    f->on_read = [&](size_t) { return answer ? Answer::ok() : Answer::no_answer("timeout"); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->backoffs().size() >= 30; }, 5000));
    CHECK(d->count("close") >= 29);
    CHECK(logged("fake here: connected, but cannot get an answer (reading: timeout), trying again") == 1);
    CHECK(logged(" connected") == 1);                 // (only that line: no "connected" at the TCP connect)
    CHECK(logged("communication error") == 0);
    CHECK(logged("fake here") == 1);

    // now some connects are refused too: said once in the episode, beside the other
    refuse_some = true;
    const size_t n = d->backoffs().size();
    REQUIRE(until(rt, [&] { return d->backoffs().size() >= n + 10; }, 5000));
    CHECK(logged("cannot connect (refused), trying again") == 1);
    CHECK(logged("fake here") == 2);

    // read done: the episode ends with "connected"
    refuse_some = false;
    answer = true;
    REQUIRE(until(rt, [&] { return logged("fake here connected (after ") == 1; }));        // (said just after Running)
    CHECK(d->state() == FlowDriver::State::Running);
    CHECK(logged("fake here") == 3);

    // a real loss after read done: one line; then a new episode that says the no-answer once again
    answer = false;
    REQUIRE(until(rt, [&] { return d->backoffs().size() >= n + 30; }, 5000));
    CHECK(logged("communication error (reading: timeout), reconnecting") == 1);
    CHECK(logged("cannot get an answer") == 2);
    CHECK(logged("fake here") == 5);
    d->stop();
    CHECK(logged("disconnected") == 0);               // (not connected when stopped: nothing to say)
}

// ---------------------------------------------------------------- T14: the values are old (#483)

namespace {
FlowDriver::FlowConfig old_cfg(uint32_t floor_ms)
{
    FlowDriver::FlowConfig c = Fake::quick();          // poll_ms 10: 5 x poll_ms is 50 ms - the floor counts
    c.old_min_ms = floor_ms;
    return c;
}
double tagnum(const char* n) { Tag* t = tags().find(n); return t ? t->get().as_number() : -1; }
} // namespace

TEST_CASE("flow: T14 - writes that keep coming starve the reads: the values are old after max(5 x poll_ms, the floor), greyed until the next round")
{
    hmltest::Runtime rt;
    LogCapture lc;
    Tag* a = rt.tag("a", TagType::Int);
    Tag* b = rt.tag("b", TagType::Int);
    std::vector<Tag*> rows{ a };
    for(int i = 0; i < 50; i++) rows.push_back(rt.tag("w" + std::to_string(i), TagType::Int));
    for(Tag* t : rows) t->set_device_driver("fake");
    b->set_device_driver("fake");
    comm_watch_configure(nullptr);
    CHECK(FlowDriver::FlowConfig{}.old_min_ms == FlowDriver::kValuesOldMinMs);
    CHECK(FlowDriver::kValuesOldMinMs == 2000);
    auto f = std::make_unique<Fake>(rows, std::vector<int>{ -1 }, old_cfg(150));
    f->on_write = [](size_t, const Value&) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); return Answer::ok(); };
    Fake* d = f.get();
    drivers().add(std::move(f));                             // (the drivers comm_watch looks at)
    REQUIRE(d->start());
    REQUIRE(rt.wait_writable());
    CHECK(d->old_ms() == 150);
    REQUIRE(until(rt, [&] { return d->count("read 0") >= 3; }));
    CHECK(d->values_old_ms() == 0);
    comm_watch_poll(millis());
    CHECK_FALSE(tag_values_old(*b));

    // a storm: 51 tags written again and again, each write 1 ms - a write is always waiting, it goes before the next read
    std::atomic<bool> storm{ true };
    std::thread writer([&] {
        for(int v = 0; storm; v = (v + 1) % 1000) {
            for(Tag* t : rows) d->write_tag(*t, v);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
    struct Join { std::atomic<bool>& on; std::thread& t; ~Join() { on = false; if(t.joinable()) t.join(); } } join{ storm, writer };
    REQUIRE(until(rt, [&] { return d->count("write a=5") >= 1; }));
    REQUIRE(until(rt, [&] { return d->values_old_ms() > 0; }, 3000));
    CHECK(d->values_old_ms() > 150);                         // (not before the floor)
    CHECK(d->state() == FlowDriver::State::Running);         // (no reconnect: the device answers the writes)
    const size_t reads = d->count("read 0");
    const size_t writes = rows_named(d->events(), "write ").size();
    // what the screen does: its tags greyed, the badge, sys.comm.old - writes go on
    comm_watch_poll(millis());
    CHECK(tag_values_old(*a));
    CHECK(tag_values_old(*b));
    CHECK(tagnum("sys.comm.old") == 1);
    CHECK(comm_watch_text().find("fake: values old (last read 0 s ago)") != std::string::npos);
    CHECK(logged("driver 'fake': the values are old") == 1);
    CHECK(d->values_old_advice().empty());                   // (the rounds are not slow: the writes are the cause)
    CHECK(logged("raise poll_ms") == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(rows_named(d->events(), "write ").size() > writes);
    CHECK(d->count("read 0") <= reads + 1);                  // (starved)
    comm_watch_poll(millis());
    CHECK(logged("driver 'fake': the values are old") == 1);  // (once)

    // the storm is over: the next complete round ends it
    storm = false;
    writer.join();
    REQUIRE(until(rt, [&] { return d->values_old_ms() == 0; }, 3000));
    CHECK(d->count("read 0") > reads);
    comm_watch_poll(millis());
    CHECK_FALSE(tag_values_old(*a));
    CHECK(tagnum("sys.comm.old") == 0);
    CHECK(comm_watch_text().empty());
    CHECK(logged("driver 'fake': the values are read in time again") == 1);
    d->stop();
    comm_watch_configure(nullptr);
}

TEST_CASE("flow: T14 - a device that answers slowly: old as long as its rounds take longer, not while Initialising or in the back-off")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    std::atomic<bool> slow{ true }, refuse{ false };
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ -1, -1 }, old_cfg(150));
    f->on_read = [&](size_t) {
        if(slow) std::this_thread::sleep_for(std::chrono::milliseconds(120));
        return refuse ? Answer::no_answer("timeout") : Answer::ok();
    };
    Fake* d = add(rt, std::move(f));
    d->read_gate.close();
    REQUIRE(until(rt, [&] { return d->read_gate.held(); }));
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    CHECK(d->state() == FlowDriver::State::Initialising);
    CHECK(d->values_old_ms() == 0);                          // (Initialising greys by itself)
    d->read_gate.open();
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }, 3000));
    // every round takes ~240 ms (two reads of 120 ms): the values are that old at their newest - old the whole time,
    // not in a blink at each round's end
    for(int i = 0; i < 60; i++) {
        CHECK(d->values_old_ms() > 150);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    // what to do, for the log (comm_watch says it once an episode)
    const std::string advice = d->values_old_advice();
    CHECK(advice.find("a round of reading takes 0.") == 0);
    CHECK(advice.find("raise poll_ms (the limit is 5 x poll_ms) or read fewer rows") != std::string::npos);
    // it answers in time again: the first round read in time ends it
    slow = false;
    REQUIRE(until(rt, [&] { return d->values_old_ms() == 0; }, 3000));
    CHECK(d->values_old_advice().empty());
    // gone: the back-off says it (no connection), not this rule
    refuse = true;
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Backoff; }, 3000));
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    for(int i = 0; i < 20; i++) {
        CHECK(d->state() != FlowDriver::State::Running);
        CHECK(d->values_old_ms() == 0);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    d->stop();
}

TEST_CASE("flow: T14 - a hiccup shorter than the floor does not make a fast-polling driver's values old")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    std::atomic<int> hiccups{ 0 };
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ -1 }, old_cfg(400));
    f->on_read = [&](size_t) {
        if(hiccups > 0) { hiccups--; std::this_thread::sleep_for(std::chrono::milliseconds(100)); }   // (twice 5 x poll_ms)
        return Answer::ok();
    };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }));
    hiccups = 1;
    uint32_t most = 0;
    const auto t0 = std::chrono::steady_clock::now();
    while(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(300)) {
        most = std::max(most, d->values_old_ms());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(hiccups == 0);
    CHECK(most == 0);
    d->stop();
}

TEST_CASE("flow: T14 - a driver that reads nothing (only \"wo\" rows) is never old, however long its writes keep it busy (review Q5A-5)")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{}, old_cfg(100));
    f->on_write = [](size_t, const Value&) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); return Answer::ok(); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->takes_writes(); }));
    // writes that keep coming: the round of nothing to read serves them until the queue is empty - for longer than the limit
    uint32_t most = 0;
    std::string advice;
    // (for 500 ms and at least 15 writes: a sleep of 20 ms took 60 on the macOS machines of the CI)
    const auto t0 = std::chrono::steady_clock::now();
    auto elapsed = [&] { return std::chrono::steady_clock::now() - t0; };
    for(int v = 1; elapsed() < std::chrono::seconds(3) &&
                   (elapsed() < std::chrono::milliseconds(500) || rows_named(d->events(), "write ").size() < 15); v++) {
        d->write_tag(*a, v);
        most = std::max(most, d->values_old_ms());
        if(advice.empty()) advice = d->values_old_advice();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(rows_named(d->events(), "write ").size() >= 15);
    CHECK(d->state() == FlowDriver::State::Running);
    CHECK(most == 0);                                        // (was: old - "its tags are shown greyed" for a driver reading none)
    CHECK(advice.empty());
    d->stop();
}

TEST_CASE("flow: T14 - rounds that each take most of the limit are never old: the values do not blink")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a }, std::vector<int>{ -1 }, old_cfg(150));
    // (how long the sleep of 90 ms really took: on the macOS machines of the CI up to 160 ms - a round longer than the
    // limit, whose values are old indeed)
    std::atomic<long long> longest{ 0 };
    f->on_read = [&longest](size_t) {
        const auto s = std::chrono::steady_clock::now();
        std::this_thread::sleep_for(std::chrono::milliseconds(90));
        const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - s).count();
        if(ms > longest) longest = ms;
        return Answer::ok();
    };
    Fake* d = add(rt, std::move(f));
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }));
    // (the oldest value is up to ~180 ms old at the end of a round - but a round ends every ~90 ms, within the 150)
    uint32_t most = 0;
    const auto t0 = std::chrono::steady_clock::now();
    while(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(500)) {
        most = std::max(most, d->values_old_ms());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(d->count("read 0") >= 4);
#ifdef __APPLE__
    // (only the macOS runners overshoot that much: elsewhere the check always runs, so a skip is never silent)
    if(longest >= 130) {
        MESSAGE("a sleep of 90 ms took " << longest.load() << " ms here: the rounds were not within the limit");
    } else
#endif
    {
        CHECK(most == 0);
    }
    d->stop();
}

// ---------------------------------------------------------------- T14u: old values unit by unit (#523)

namespace {
// Four units, a tag each (unit u reads tag u<u>), the tags the device's (comm_watch greys them).
struct FourUnits {
    std::vector<Tag*> tags;
    explicit FourUnits(hmltest::Runtime& rt)
    {
        for(int u = 1; u <= 4; u++) {
            Tag* t = rt.tag("u" + std::to_string(u), TagType::Int);
            t->set_device_driver("fake");
            tags.push_back(t);
        }
    }
    void map(Fake& f) const { for(int u = 1; u <= 4; u++) f.tag_unit[tags[u - 1]] = u; }
};
std::vector<int> old_units(const Driver& d)
{
    std::vector<int> out;
    for(const auto& o : d.values_old_units()) out.push_back(o.unit);
    return out;
}
} // namespace

TEST_CASE("flow: T14u - a silent unit whose timeout is longer than the limit does not make the other units' values old; it is no answer, not old (#523)")
{
    hmltest::Runtime rt;
    LogCapture lc;
    FourUnits four(rt);
    comm_watch_configure(nullptr);
    // limit 150 ms; unit 3 takes 200 ms to time out (timeout_ms), and is asked again every 5 .. 40 ms (T15): 0.13.0 and
    // #506 made every unit old at each of its timeouts (the round took longer than the limit)
    FlowDriver::FlowConfig cfg = old_cfg(150);
    cfg.timeout_ms = 200;
    auto f = std::make_unique<Fake>(four.tags, std::vector<int>{ 1, 2, 3, 4 }, cfg);
    four.map(*f);
    std::atomic<int> asked{ 0 };
    f->on_read = [&](size_t i) {
        if(i != 2) return Answer::ok();
        asked++;
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        return Answer::no_answer("unit 3: timeout", 3);
    };
    Fake* d = f.get();
    drivers().add(std::move(f));
    REQUIRE(d->start());
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }, 3000));
    uint32_t most = 0;
    bool tag_old = false, badge_old = false;
    const auto t0 = std::chrono::steady_clock::now();
    while(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(900)) {
        most = std::max(most, d->values_old_ms());
        comm_watch_poll(millis());
        for(Tag* t : four.tags) tag_old = tag_old || tag_values_old(*t);
        badge_old = badge_old || comm_watch_text().find("values old") != std::string::npos;
        rt.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    CHECK(asked >= 3);                                       // (several timeouts of unit 3 in the time)
    CHECK(d->count("read 0") >= 6);                          // (units 1, 2, 4 read on)
    CHECK(most == 0);
    CHECK_FALSE(tag_old);
    CHECK_FALSE(badge_old);
    CHECK(tagnum("sys.comm.old") == 0);
    CHECK(logged("the values are old") == 0);
    CHECK(d->not_answering() == std::vector<std::string>{ "unit 3" });
    CHECK(comm_watch_text().find("fake unit 3: no answer") != std::string::npos);
    CHECK(d->count("close") == 0);
    d->stop();
    comm_watch_configure(nullptr);
}

// Q7-3 (re-check before 0.14.0, #537): five silent units of 60 ms each (timeout_ms) - a round waits for up to 300 ms of
// timeouts, and the values of unit 1, read once a round, are that old: more than the limit of 150 ms. All of the
// timeouts were left out, and unit 1 was never old (q7_rtu_many_silent_1000). At most one timeout_ms is left out for each
// complete read of a unit.
TEST_CASE("flow: T14u - many silent units: the unit that answers is old when its values really are older than the limit - one timeout is left out per read, not all (Q7-3)")
{
    hmltest::Runtime rt;
    LogCapture lc;
    comm_watch_configure(nullptr);
    std::vector<Tag*> rows;
    for(int u = 1; u <= 6; u++) {
        rows.push_back(rt.tag("u" + std::to_string(u), TagType::Int));
        rows.back()->set_device_driver("fake");
    }
    FlowDriver::FlowConfig cfg = old_cfg(150);
    cfg.timeout_ms = 60;
    auto f = std::make_unique<Fake>(rows, std::vector<int>{ 1, 2, 3, 4, 5, 6 }, cfg);
    for(int u = 1; u <= 6; u++) f->tag_unit[rows[u - 1]] = u;
    std::atomic<bool> silent{ false };
    f->on_read = [&](size_t i) {
        if(i == 0 || !silent) return Answer::ok();
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        return Answer::no_answer("timeout", static_cast<int>(i) + 1);
    };
    Fake* d = f.get();
    drivers().add(std::move(f));
    REQUIRE(d->start());
    REQUIRE(until(rt, [&] { return d->state() == FlowDriver::State::Running; }, 3000));
    silent = true;
    REQUIRE(until(rt, [&] { return d->not_answering().size() == 5; }, 3000));
    bool old1 = false, tag_old = false;
    const auto t0 = std::chrono::steady_clock::now();
    while(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(1500) && !(old1 && tag_old)) {
        old1 = old1 || old_units(*d) == std::vector<int>{ 1 };
        comm_watch_poll(millis());
        tag_old = tag_old || tag_values_old(*rows[0]);
        rt.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    CHECK(old1);
    CHECK(tag_old);
    for(size_t i = 1; i < rows.size(); i++) CHECK_FALSE(tag_values_old(*rows[i]));      // (silent: "no answer", not old)
    CHECK(d->count("close") == 0);
    d->stop();
    comm_watch_configure(nullptr);
}

TEST_CASE("flow: T14u - writes that keep coming make every unit old (as #506); the badge names the units, sys.comm.old counts the driver once")
{
    hmltest::Runtime rt;
    LogCapture lc;
    FourUnits four(rt);
    comm_watch_configure(nullptr);
    std::vector<Tag*> rows = four.tags;
    for(int i = 0; i < 50; i++) {
        rows.push_back(rt.tag("w" + std::to_string(i), TagType::Int));
        rows.back()->set_device_driver("fake");
    }
    auto f = std::make_unique<Fake>(rows, std::vector<int>{ 1, 2, 3, 4 }, old_cfg(150));
    four.map(*f);
    f->on_write = [](size_t, const Value&) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); return Answer::ok(); };
    Fake* d = f.get();
    drivers().add(std::move(f));
    REQUIRE(d->start());
    REQUIRE(rt.wait_writable());
    REQUIRE(until(rt, [&] { return d->count("read 3") >= 3; }));
    CHECK(d->values_old_units().empty());

    std::atomic<bool> storm{ true };
    std::thread writer([&] {
        for(int v = 0; storm; v = (v + 1) % 1000) {
            for(Tag* t : rows) d->write_tag(*t, v);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
    struct Join { std::atomic<bool>& on; std::thread& t; ~Join() { on = false; if(t.joinable()) t.join(); } } join{ storm, writer };
    REQUIRE(until(rt, [&] { return old_units(*d).size() == 4; }, 3000));
    CHECK(old_units(*d) == std::vector<int>{ 1, 2, 3, 4 });
    CHECK(d->values_old_ms() > 150);
    comm_watch_poll(millis());
    for(Tag* t : four.tags) CHECK(tag_values_old(*t));
    CHECK(tagnum("sys.comm.old") == 1);                     // (drivers with an old unit)
    CHECK(comm_watch_text().find("fake unit 1, unit 2 (+2): values old (last read 0 s ago)") != std::string::npos);
    CHECK(logged("driver 'fake' units 1, 2, 3, 4: the values are old") == 1);     // (one line a driver)
    CHECK(logged("the values are old") == 1);
    CHECK(logged("raise poll_ms") == 0);                     // (the writes are the cause)

    storm = false;
    writer.join();
    REQUIRE(until(rt, [&] { return d->values_old_ms() == 0; }, 3000));
    comm_watch_poll(millis());
    for(Tag* t : four.tags) CHECK_FALSE(tag_values_old(*t));
    CHECK(tagnum("sys.comm.old") == 0);
    CHECK(comm_watch_text().empty());
    CHECK(logged("driver 'fake' units 1, 2, 3, 4: the values are read in time again") == 1);
    d->stop();
    comm_watch_configure(nullptr);
}

TEST_CASE("flow: T14u - a unit whose many rows make the rounds slow: the others are read only once a round too - every answering unit old, steadily, and the advice; a silent unit's tags are not old")
{
    hmltest::Runtime rt;
    LogCapture lc;
    FourUnits four(rt);
    comm_watch_configure(nullptr);
    // unit 4: five rows of 40 ms - a round takes ~200 ms, more than the limit of 150 ms; unit 3 does not answer
    auto f = std::make_unique<Fake>(four.tags, std::vector<int>{ 1, 2, 3, 4, 4, 4, 4, 4 }, old_cfg(150));
    four.map(*f);
    f->on_read = [](size_t i) {
        if(i == 2) return Answer::no_answer("unit 3: timeout", 3);
        if(i >= 3) std::this_thread::sleep_for(std::chrono::milliseconds(40));
        return Answer::ok();
    };
    Fake* d = f.get();
    drivers().add(std::move(f));
    REQUIRE(d->start());
    REQUIRE(until(rt, [&] { return old_units(*d).size() == 3; }, 3000));
    for(int i = 0; i < 60; i++) {                            // (not in a blink at each round's end)
        CHECK(old_units(*d) == std::vector<int>{ 1, 2, 4 });
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    comm_watch_poll(millis());
    CHECK(tag_values_old(*four.tags[0]));
    CHECK(tag_values_old(*four.tags[3]));
    CHECK_FALSE(tag_values_old(*four.tags[2]));              // (unit 3: "no answer")
    CHECK(comm_watch_text().find("fake unit 1, unit 2 (+1): values old") != std::string::npos);
    CHECK(comm_watch_text().find("fake unit 3: no answer") != std::string::npos);
    CHECK(logged("driver 'fake': a round of reading takes 0.") == 1);
    d->stop();
    comm_watch_configure(nullptr);
}

TEST_CASE("flow: T14u - a driver that only writes has no unit that is old: writes that leave no time make nothing old (review Q5A-5)")
{
    hmltest::Runtime rt;
    Tag* a = rt.tag("a", TagType::Int);
    Tag* b = rt.tag("b", TagType::Int);
    Tag* c = rt.tag("c", TagType::Int);
    auto f = std::make_unique<Fake>(std::vector<Tag*>{ a, b, c }, std::vector<int>{}, old_cfg(150));
    std::atomic<int> written{ 0 };
    f->on_write = [&](size_t, const Value&) { std::this_thread::sleep_for(std::chrono::milliseconds(120)); written++; return Answer::ok(); };
    Fake* d = add(rt, std::move(f));
    REQUIRE(rt.wait_writable());
    CHECK(d->values_old_ms() == 0);
    d->write_tag(*a, 1);
    d->write_tag(*b, 2);
    d->write_tag(*c, 3);
    bool old = false;                                                            // (360 ms of writes, no round ends)
    until(rt, [&] { old = old || d->values_old_ms() > 0 || !old_units(*d).empty(); return written.load() == 3; }, 2000);
    CHECK(written.load() == 3);
    CHECK_FALSE(old);
    d->stop();
}
