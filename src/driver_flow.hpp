// One connection flow for the PLC drivers (issue #483): the thread, the states of the connection, the write queue,
// the back-off and what is said at each step - once, here, instead of in every driver. A driver that uses it says only
// how to open its connection, what its requests are and what each answer was (Answer); FlowDriver decides what follows.
//
// States (the numbers are the transitions of the design, docs of #483):
//   Stopped --start--> Connecting                                                        T1
//   Connecting --open Ok--> Initialising: link_set(true), "connected"                    T2
//   Connecting --open not Ok--> Backoff: close, requests of System > Addresses failed,
//              status tag 0, "cannot connect" once until a connection came               T3
//   Initialising --a complete round, every request answered (Ok or Refused; units: one unit answered (T10); a
//              subscription: all_first_values)--> Running: link_polled (writes are taken from now on), status tag 1,
//              the back-off starts again from reconnect_ms                                T4
//   Initialising / Running --NoAnswer or Broken on a read, a write, an address request, the keep-alive or the pump-->
//              Backoff: close, link_set(false), the write on the wire write_done(NoAnswer), the writes waiting
//              write_dropped, address requests failed, status tag 0, one line in the log  T5
//   Running --a read Refused--> Running (the driver greys its rows)                      T6
//   a read Refused for a unit (Answer::unit; a gateway: the unit behind it does not answer, Modbus 0x0A / 0x0B) -->
//              as T10, but the request was answered: no re-init, counted as read (T4)   T6u
//   Running --a write's result--> Running: write_done                                    T6w
//   a complete round --> link_polled, the late-round count, wait until the next round (a write wakes it)   T7
//   Running, polling: no complete round has ended for longer than old_ms(), or the last one took longer (writes that
//              keep coming and starve the reads, a device that answers slowly) --> the values are old
//              (values_old_ms: greyed, alarms not checked, comm_watch); writes go on. Until a round that took no
//              longer than old_ms() ends (a round of 1.5 s with old_ms() 2 s is never old: no blinking)      T14
//              Several units (#523): decided for each unit, by the time since its last complete read (a round in which
//              all its reads were answered); the time spent waiting for another unit's read that got no answer (T10) -
//              or is still on the wire - does not count, up to one timeout_ms for each complete read of the unit (Q7-3:
//              with many silent units the values of the one that answers are really old), and a unit that does not
//              answer (silent, resting) is "no answer", not old. The rounds' time is the driver's (also without those
//              timeouts): rounds that are slow make every answering unit old. One unit (a driver without units): as
//              above, unchanged                                                                              T14u
//   Backoff --the wait is over--> Connecting                                              T8
//   any --stop--> Stopped (DriverRegistry::stop_all flushed the queue first)              T9
//   a read NoAnswer for unit u (read_unit; a serial line or a TCP gateway with several units, #523) --> u's rows
//              greyed (unit_answering), "unit u" in not_answering, the rest of u's reads skipped in this round, asked
//              again after its rest (T15); an answer to a read of u (read_unit) un-greys it. No re-init - unless T11 says so.
//              A write or an address request without an answer from a unit (NoAnswer naming the unit, or any NoAnswer
//              on a serial line) is said for itself: no re-init, no change of the unit's state (reads decide)   T10
//   a read NoAnswer, and no unit has answered in its latest read (#523): every unit the round reads was read on this
//              connection and not one answered - an error answer (Refused, a gateway's 0x0A / 0x0B) is an answer, a
//              unit not read yet is not, so a first round in which no unit answers is quiet; one unit (a driver
//              without units is one): its timeout is the path's --> T5 (the port is re-opened, the TCP connection
//              made anew). A re-init is a start: the units' states are cleared                                   T11
//   a unit that did not answer its read (T10; several units - with one T11 re-inits) rests (#523): the rounds' reads skip
//              it until reconnect_ms after the timeout, then ask it again; each further timeout doubles the wait, up to
//              reconnect_max_ms. A read it answers (Ok, an error answer, a gateway's 0x0A / 0x0B) ends the rest: read in
//              every round again. Writes and address requests to it go at once and leave the rest as it is (reads
//              decide); inc / dec / toggle to it are refused unsent (below). A resting unit keeps its latest read (no
//              answer) for T11; a re-init clears the rests                                                         T15
//   serial line: Broken (the stream failed) --> T5                                        T12
//   a parked driver is never started (Driver::park)                                       T13
//
// inc / dec / toggle of a tag the device reads (#531, driver.hpp read_modify_write): ONE entry of the write queue -
// when its turn comes, read_row reads the row's address now (applied to the tag as a read), the value is computed and
// written (write). A refused read or write: write_done(Refused), the next goes on. NoAnswer / Broken: T5 - the queue is
// dropped, nothing is sent again. A unit that does not answer (T10): write_done(NoAnswer), no re-init. A unit whose
// latest read - a round's or an inc's - got no answer (a gateway's 0x0A / 0x0B too; resting, T15) is not asked at all:
// write_done(NoAnswer) at once, nothing read or written, until it answers a read of a round (Q7-1: on a serial line the
// late answer to the read that timed out would be taken as the inc's read - a value nobody chose written).
// Never merged with another entry, also when many wait.
//
// Scheduling: before every request a write if one waits; else a request of System > Addresses; else the next read.
// Between two rounds a write or a request of System > Addresses ends the wait and is served at once.
// Writes go out in the order they were made; with more than 64 waiting a row keeps one place (its newest value, moved
// to the end), at most 2048 wait (the oldest gives its place). Between rounds the thread waits poll_ms minus the time
// the round took; a write ends that wait. Nothing is written before the device was read on this connection
// (Driver::accept_write).
#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include "driver.hpp"

namespace hml {

// What became of one request. NotSent: a write the driver did not send (its encode said no: why says what).
enum class Outcome { Ok, Refused, NoAnswer, Broken, NotSent };
struct Answer {
    Outcome kind = Outcome::Ok;
    std::string why;            // for the log: "end code C059", "timeout", "connection closed" ...
    int unit = -1;              // a unit that did not answer (a serial line, a TCP gateway; a gateway's unit: Refused) (-1: the line)
    static Answer ok() { return {}; }
    static Answer refused(std::string w = "") { return { Outcome::Refused, std::move(w), -1 }; }
    static Answer no_answer(std::string w = "", int u = -1) { return { Outcome::NoAnswer, std::move(w), u }; }
    static Answer broken(std::string w = "") { return { Outcome::Broken, std::move(w), -1 }; }
    static Answer not_sent(std::string w) { return { Outcome::NotSent, std::move(w), -1 }; }
    bool lost() const { return kind == Outcome::NoAnswer || kind == Outcome::Broken; }
};
// How the driver knows the device is there: the answers to its reads, a keep-alive of its protocol, or nothing but
// the connection (a driver with no row to read).
enum class Liveness { Reads, KeepAlive, None };
// Values come by reading in rounds, or by a subscription (the device sends them: pump).
enum class Source { Polling, Subscription };

class FlowDriver : public Driver {
public:
    enum class State { Stopped, Connecting, Initialising, Running, Backoff };
    struct FlowConfig {
        uint32_t poll_ms = 200, timeout_ms = 1000;
        uint32_t reconnect_ms = 500, reconnect_max_ms = 5000;     // the back-off: from reconnect_ms, doubled up to the cap
        bool     shared_line = false;                              // serial units on one line: a write NoAnswer is the unit's (T10)
        uint32_t old_min_ms = kValuesOldMinMs;                     // T14: values are old after max(5 x poll_ms, this)
        uint32_t send_wait_ms = 0;                                 // #579: the least time from an answer to the next request
    };
    // T14: the least time after which values count as old, whatever poll_ms is - more than a request that takes the
    // whole default timeout_ms (1 s) and still answers, plus a round and the wait of the default poll_ms (200 ms), and
    // more than the half-second look of comm_watch: a hiccup does not grey a fast-polling driver.
    static constexpr uint32_t kValuesOldMinMs = 2000;

    ~FlowDriver() override;
    bool start() override;           // UI thread: subscribes the written tags, starts the thread
    void stop() override;            // UI thread: ends the thread (a request on the wire is given up: running() false)
    bool writes_waiting() override;
    bool does_rmw() const override { return true; }
    bool read_modify_write(Tag& tag, const Rmw& op) override;     // (UI thread)
    bool rmw_waiting(const Tag& tag) const override;
    void device_posted() override;   // (UI thread) a request of System > Addresses ends the wait between rounds
    bool link_polls_cyclically() const override { return source() == Source::Polling; }
    bool link_reports_reads() const override { return true; }
    std::vector<std::string> not_answering() const override;

    State    state() const { return state_.load(); }
    // How long the last complete round of reading took (0: none yet) - for the later "old" rule (5 x poll_ms).
    uint32_t last_round_ms() const { return last_round_ms_.load(); }
    // T14: the values are old - no complete round for longer than old_ms(), or the last took longer: how long ago that
    // round began, the age of its oldest value (0: not old, or not reading in rounds now - Initialising / Backoff grey by
    // themselves, a subscription has its keep-alive; or nothing is read: a map of "wo" rows). Several units: the longest
    // of values_old_units (T14u). Any thread.
    uint32_t values_old_ms() const override;
    std::vector<OldValues> values_old_units() const override;      // T14u
    std::string values_old_advice() const override;
    uint32_t old_ms() const { return std::max<uint32_t>(cfg_.poll_ms > UINT32_MAX / 5 ? UINT32_MAX : cfg_.poll_ms * 5, cfg_.old_min_ms); }
    // The wait of the next back-off (reconnect_ms .. reconnect_max_ms).
    uint32_t backoff_ms() const { return backoff_.load(); }

protected:
    FlowDriver() { link_set(false); }       // (a driver with a connection to lose: not connected until it is)
    // Before start(): the timing, and the status tag (1 once read on a connection, 0 when it goes).
    void flow_config(const FlowConfig& c) { cfg_ = c; backoff_ = c.reconnect_ms; }
    const FlowConfig& flow() const { return cfg_; }
    void flow_status_tag(Tag* t) { status_ = t; link_status_tag(t); }
    // False once stop() was called: a request waiting for its answer gives up (and may say NoAnswer).
    bool running() const { return running_.load(); }

    // ---- the transport (the driver's thread)
    virtual std::string describe() const = 0;                     // "127.0.0.1:502", "COM3" - for the log
    virtual Answer open() = 0;                                    // connect, and the protocol's handshake
    virtual void   close() = 0;
    // ---- reading
    virtual void   begin_round() {}
    virtual size_t read_requests() const = 0;                     // the requests of one round, in plan order
    virtual int    read_unit(size_t i) const { (void)i; return -1; }     // the unit request i asks (-1: no units - one)
    virtual int    write_unit(size_t row) const { (void)row; return -1; }    // the unit write row `row` goes to (-1: no units)
    virtual Answer read(size_t i) = 0;                            // send, receive, classify, apply the values
    virtual bool   round_complete() const { return true; }        // false: the round is to be done again (a re-plan)
    virtual Source source() const { return Source::Polling; }
    virtual Answer pump(uint32_t wait_ms) { (void)wait_ms; return {}; }   // a subscription: wait for what comes
    virtual bool   all_first_values() const { return true; }      // a subscription: every item had its first value
    virtual Liveness liveness() const { return read_requests() > 0 ? Liveness::Reads : Liveness::None; }
    virtual uint32_t keepalive_deadline_ms() const { return 0; }  // KeepAlive: millis() by which an answer is due (0: none)
    // Unit u stopped answering (false) / answers again (true) - grey / un-grey its rows (T10).
    virtual void   unit_answering(int unit, bool answering) { (void)unit; (void)answering; }
    // ---- writing
    virtual size_t write_rows() const = 0;                        // rows of the map that are written
    virtual Tag&   write_row_tag(size_t row) const = 0;
    virtual std::string misfit(size_t row, const Value& v) const = 0;     // why v does not fit the row ("" = it does)
    virtual Answer write(size_t row, const Value& v) = 0;
    // inc / dec / toggle: the value of row `row` read from the device now, alone (scale / offset applied: the tag's) - not
    // given to the tag (FlowDriver does that). Ok, Refused, NoAnswer, Broken as a read of a round; a value that is no
    // number (a text, a value that is not BCD): Refused.
    virtual Answer read_row(size_t row, double& value) { (void)row; (void)value; return Answer::refused("a row is not read alone"); }
    virtual Answer device(const DeviceRequest& rq, DeviceResult& rs) = 0; // System > Addresses
    // Read-skip guard: a write of the tag waits or is on the wire - a read of it is older than that write: not applied.
    bool write_pending(const Tag& t) const;

    // (tests) a write of a mapped tag, as a TagStore subscriber would hand it
    void on_tag_changed(Tag& tag, const Value& v, const void* source);
    // (UI thread; tests) a write of row `row` that accept_write took joins the queue - unless the connection went since
    // (T5 / T9 closed the queue until the next read done): then it is said as a write that waited when it went. True: queued.
    bool queue_write(size_t row, const Value& v, const Rmw* op = nullptr);      // (op: inc / dec / toggle - v the tag's value then)

private:
    struct Write { size_t row; Value v; bool rmw = false; Rmw op; };
    enum class Step { Go, Lost, Stopped };

    void thread_main();
    bool connect();                                    // T1 / T2 / T3
    Step round();                                      // one round of reading (or of pumping), writes between
    Step serve_writes_and_devices(bool device_too);    // what waits before the next request
    Step do_write();
    // #579 "send_wait_ms": before a request, the rest of the wait since the last answer (ended at once by a stop); after
    // it, the time of its answer. (The driver's thread.)
    void pace();
    void answered();
    Answer read_modify(const Write& w, Value& out);     // the read and the write of an inc / dec / toggle
    Step keepalive_due();
    void lost(const Answer& a, const char* what);      // T5
    void backoff_wait();                               // T8
    void idle_wait(uint32_t ms);                       // T7: until the next round, a write or an address request
    void drop_queue(bool no_answer = false);          // and closed until the next read done (no_answer: Driver::write_dropped)
    void open_queue();                                 // T4: writes are taken from now on
    void unit_state(int unit, bool answering);
    void late_round(uint32_t elapsed, size_t requests);
    bool path_quiet(const std::set<int>& units) const;     // T11
    void clear_units();                                 // T5: a re-init is a start
    void rest_unit(int unit);                           // T15: a read of the unit got no answer - the next rest
    void read_done_said();                             // T4: "connected" (once an episode)
    void try_failed(bool connecting, const std::string& why);      // before T4: said once an episode, then a summary
    // a NoAnswer of one unit (a shared line, or a unit named: a TCP gateway), not of the connection: no re-init
    bool unit_no_answer(const Answer& a) const { return a.kind == Outcome::NoAnswer && (cfg_.shared_line || a.unit >= 0); }

    FlowConfig cfg_;
    Tag* status_ = nullptr;
    std::thread thread_;
    std::atomic<bool> running_{ false };
    std::atomic<State> state_{ State::Stopped };
    std::atomic<uint32_t> backoff_{ 500 }, last_round_ms_{ 0 };
    std::atomic<uint64_t> last_round_{ 0 };            // T14: the last complete round - millis() it began << 32 | how long it took
    std::atomic<bool> reads_nothing_{ false };         // T14: the last round had no request - a driver that only writes has no values to age

    mutable std::mutex qlock_;
    std::condition_variable wake_;
    std::chrono::steady_clock::time_point answered_at_{};   // (#579: the end of the last request - the driver's thread)
    bool answered_once_ = false;
    std::deque<Write> queue_;
    std::map<const Tag*, int> pending_;                // writes of the tag waiting or on the wire
    bool taking_ = false;                              // the queue takes writes: from read done (T4) to the loss (T5) or the stop (T9)
    bool in_flight_ = false;
    const Tag* in_flight_rmw_ = nullptr;               // the tag of the inc / dec / toggle on the wire (rmw_waiting)
    bool queue_full_said_ = false;

    mutable std::mutex unit_lock_;
    std::set<int> silent_units_;
    std::map<int, bool> latest_;                       // (the thread) each unit's latest read on this connection: answered (T11)
    struct Rest { uint32_t wait_ms, due; };
    std::map<int, Rest> rest_;                         // (the thread) T15: units not asked by the rounds' reads before millis() due
    std::set<int> unanswered_;                         // (the thread) units whose latest read (a round's, an inc's) got no answer:
                                                       // an inc / dec / toggle to them is refused unsent (Q7-1)
    // T14u (under unit_lock_): each answering unit's last complete read - when that round began, how long it took (without
    // the timeouts of other units), when it ended, and lost_ms_ then. A unit that falls silent has none until its next one.
    struct Pass { uint32_t began, took, ended, lost; };
    std::map<int, Pass> pass_;
    size_t units_read_ = 0;                            // (under unit_lock_) how many units the rounds read (1: the driver is one)
    std::atomic<uint32_t> lost_ms_{ 0 };               // T14u: the ms spent on reads of units that got no answer (T10), all told
    std::atomic<uint64_t> wire_{ 0 };                  // T14u: a read on the wire - millis() it went << 32 | its unit + 2 (0: none)

    // The log of an episode - from the start (or a loss after read done) to read done: a device that takes the connection
    // and never answers is said once, then as a summary at most every 10 minutes, not at every back-off (#483).
    bool cannot_connect_said_ = false, no_answer_said_ = false, connected_said_ = false;
    uint32_t tries_ = 0, episode_ms_ = 0, summary_ms_ = 0;
    int  late_rounds_ = 0, timely_rounds_ = 0;
    bool late_said_ = false;
};

} // namespace hml
