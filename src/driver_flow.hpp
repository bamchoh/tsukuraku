// One connection flow for the PLC drivers (issue #483): the thread, the states of the connection, the write queue,
// the back-off and what is said at each step - once, here, instead of in every driver. A driver that uses it says only
// how to open its connection, what its requests are and what each answer was (Answer); FlowDriver decides what follows.
//
// States (the numbers are the transitions of the design, docs of #483):
//   Stopped --start--> Connecting                                                        T1
//   Connecting --open Ok--> Initialising: link_set(true), "connected"                    T2
//   Connecting --open not Ok--> Backoff: close, requests of System > Addresses failed,
//              status tag 0, "cannot connect" once until a connection came               T3
//   Initialising --a complete round, every request answered (Ok or Refused; a serial line: one unit answered; a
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
//   Backoff --the wait is over--> Connecting                                              T8
//   any --stop--> Stopped (DriverRegistry::stop_all flushed the queue first)              T9
//   serial line (FlowConfig::shared_line): a read NoAnswer for unit u --> u's rows greyed (unit_answering), "unit u"
//              in not_answering, the rest of u's reads skipped in this round, asked again in the next; an answer
//              to a read of u (read_unit) un-greys it. A write or an address request without an answer from a unit
//              (NoAnswer naming the unit, also on a connection of its own) is said for itself: no re-init   T10
//   serial line: a round with requests and not one answered --> T5 (the line is re-opened)   T11
//   serial line: Broken (the stream failed) --> T5                                        T12
//   a parked driver is never started (Driver::park)                                       T13
//
// The log of losses that come again and again (review Q5A-4): a connection lost after read done is said at once
// ("communication error", then "connected" when it is read again), and a unit's "does not answer" / "answers again" -
// but once the connection (or a unit) was lost kFlapCount times within flap_window_ms (10 min), the next losses and
// what follows them are not said one by one: a summary "lost N times in the last 10 min" at most every 10 min, and
// "no loss in the last 10 min" when it has settled (then each one is said again). The bound: a connection that keeps
// being lost writes at most 10 lines before it is folded, then one line per 10 min (6 an hour); the same for each unit.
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
    int unit = -1;              // a unit that did not answer (a serial line; a gateway's unit: Refused) (-1: the line)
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
        bool     shared_line = false;                              // serial units on one line (T10 / T11)
        uint32_t old_min_ms = kValuesOldMinMs;                     // T14: values are old after max(5 x poll_ms, this)
        uint32_t flap_window_ms = kFlapWindowMs;                   // losses that come again and again: folded into a summary
    };
    static constexpr int kFlapCount = 5;                           // losses within flap_window_ms before they are folded
    static constexpr uint32_t kFlapWindowMs = 10 * 60 * 1000;
    // T14: the least time after which values count as old, whatever poll_ms is - more than a request that takes the
    // whole default timeout_ms (1 s) and still answers, plus a round and the wait of the default poll_ms (200 ms), and
    // more than the half-second look of comm_watch: a hiccup does not grey a fast-polling driver.
    static constexpr uint32_t kValuesOldMinMs = 2000;

    ~FlowDriver() override;
    bool start() override;           // UI thread: subscribes the written tags, starts the thread
    void stop() override;            // UI thread: ends the thread (a request on the wire is given up: running() false)
    bool writes_waiting() override;
    void device_posted() override;   // (UI thread) a request of System > Addresses ends the wait between rounds
    bool link_polls_cyclically() const override { return source() == Source::Polling; }
    bool link_reports_reads() const override { return true; }
    std::vector<std::string> not_answering() const override;

    State    state() const { return state_.load(); }
    // How long the last complete round of reading took (0: none yet) - for the later "old" rule (5 x poll_ms).
    uint32_t last_round_ms() const { return last_round_ms_.load(); }
    // T14: the values are old - no complete round for longer than old_ms(), or the last took longer: how long ago that
    // round began, the age of its oldest value (0: not old, or not reading in rounds now - Initialising / Backoff grey by
    // themselves, a subscription has its keep-alive). Any thread.
    uint32_t values_old_ms() const override;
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
    // The connection is lost again and again (folded into a summary): what a driver says at each connect (the S7 PDU
    // length, the EtherNet/IP session) is not said either. The driver's thread.
    bool flapping() const { return conn_flap_.folded; }

    // ---- the transport (the driver's thread)
    virtual std::string describe() const = 0;                     // "127.0.0.1:502", "COM3" - for the log
    virtual Answer open() = 0;                                    // connect, and the protocol's handshake
    virtual void   close() = 0;
    // ---- reading
    virtual void   begin_round() {}
    virtual size_t read_requests() const = 0;                     // the requests of one round, in plan order
    virtual int    read_unit(size_t i) const { (void)i; return -1; }     // a serial line: the unit request i asks
    virtual Answer read(size_t i) = 0;                            // send, receive, classify, apply the values
    virtual bool   round_complete() const { return true; }        // false: the round is to be done again (a re-plan)
    virtual Source source() const { return Source::Polling; }
    virtual Answer pump(uint32_t wait_ms) { (void)wait_ms; return {}; }   // a subscription: wait for what comes
    virtual bool   all_first_values() const { return true; }      // a subscription: every item had its first value
    virtual Liveness liveness() const { return read_requests() > 0 ? Liveness::Reads : Liveness::None; }
    virtual uint32_t keepalive_deadline_ms() const { return 0; }  // KeepAlive: millis() by which an answer is due (0: none)
    // A serial line: unit u stopped answering (false) / answers again (true) - grey / un-grey its rows.
    virtual void   unit_answering(int unit, bool answering) { (void)unit; (void)answering; }
    // ---- writing
    virtual size_t write_rows() const = 0;                        // rows of the map that are written
    virtual Tag&   write_row_tag(size_t row) const = 0;
    virtual std::string misfit(size_t row, const Value& v) const = 0;     // why v does not fit the row ("" = it does)
    virtual Answer write(size_t row, const Value& v) = 0;
    virtual Answer device(const DeviceRequest& rq, DeviceResult& rs) = 0; // System > Addresses
    // Read-skip guard: a write of the tag waits or is on the wire - a read of it is older than that write: not applied.
    bool write_pending(const Tag& t) const;

    // (tests) a write of a mapped tag, as a TagStore subscriber would hand it
    void on_tag_changed(Tag& tag, const Value& v, const void* source);
    // (UI thread; tests) a write of row `row` that accept_write took joins the queue - unless the connection went since
    // (T5 / T9 closed the queue until the next read done): then it is said as a write that waited when it went. True: queued.
    bool queue_write(size_t row, const Value& v);

private:
    struct Write { size_t row; Value v; };
    enum class Step { Go, Lost, Stopped };

    void thread_main();
    bool connect();                                    // T1 / T2 / T3
    Step round();                                      // one round of reading (or of pumping), writes between
    Step serve_writes_and_devices(bool device_too);    // what waits before the next request
    Step do_write();
    Step keepalive_due();
    void lost(const Answer& a, const char* what);      // T5
    void backoff_wait();                               // T8
    void idle_wait(uint32_t ms);                       // T7: until the next round, a write or an address request
    void drop_queue(bool no_answer = false);          // and closed until the next read done (no_answer: Driver::write_dropped)
    void open_queue();                                 // T4: writes are taken from now on
    void unit_state(int unit, bool answering);
    void late_round(uint32_t elapsed, size_t requests);
    // Losses that come again and again: one of them (the connection's, or a unit's) at `now`. True: say it as before.
    struct Flap {
        std::deque<uint32_t> at;          // the losses within the window
        bool folded = false;              // said as a summary now
        uint32_t since = 0, summary_ms = 0;
        std::string last;
    };
    bool flap_note(Flap& f, uint32_t now, const std::string& what);
    void flap_tick();                                  // the summaries, and the end of a fold (the driver's thread)
    void read_done_said();                             // T4: "connected" (once an episode)
    void try_failed(bool connecting, const std::string& why);      // before T4: said once an episode, then a summary
    // a NoAnswer of one unit (a shared line, or a unit behind a gateway), not of the connection: no re-init
    bool unit_no_answer(const Answer& a) const { return a.kind == Outcome::NoAnswer && (cfg_.shared_line || a.unit >= 0); }

    FlowConfig cfg_;
    Tag* status_ = nullptr;
    std::thread thread_;
    std::atomic<bool> running_{ false };
    std::atomic<State> state_{ State::Stopped };
    std::atomic<uint32_t> backoff_{ 500 }, last_round_ms_{ 0 };
    std::atomic<uint64_t> last_round_{ 0 };            // T14: the last complete round - millis() it began << 32 | how long it took

    mutable std::mutex qlock_;
    std::condition_variable wake_;
    std::deque<Write> queue_;
    std::map<const Tag*, int> pending_;                // writes of the tag waiting or on the wire
    bool taking_ = false;                              // the queue takes writes: from read done (T4) to the loss (T5) or the stop (T9)
    bool in_flight_ = false;
    bool queue_full_said_ = false;

    mutable std::mutex unit_lock_;
    std::set<int> silent_units_;

    // The log of an episode - from the start (or a loss after read done) to read done: a device that takes the connection
    // and never answers is said once, then as a summary at most every 10 minutes, not at every back-off (#483).
    bool cannot_connect_said_ = false, no_answer_said_ = false, connected_said_ = false;
    uint32_t tries_ = 0, episode_ms_ = 0, summary_ms_ = 0;
    int  late_rounds_ = 0, timely_rounds_ = 0;
    bool late_said_ = false;
    Flap conn_flap_;                                   // the connection lost after read done
    std::map<int, Flap> unit_flap_;                    // a unit that stops answering
};

} // namespace hml
