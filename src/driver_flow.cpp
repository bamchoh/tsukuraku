#include "driver_flow.hpp"
#include <algorithm>
#include <chrono>
#include "util.hpp"

namespace hml {
namespace {

constexpr size_t kWriteQueueLen = 64;        // more than these waiting: from there on a row has one place (its newest value)
constexpr size_t kWriteQueueMax = 2048;      // ... and this is all there is room for
constexpr uint32_t kPumpMs = 20;             // a subscription: the longest a pump waits (writes go out between)
constexpr uint32_t kSummaryMs = 10 * 60 * 1000;     // a device that does not get to read done: a summary line at most this often

Driver::WriteResult write_result(Outcome k)
{
    switch(k) {
        case Outcome::Ok: return Driver::WriteResult::Sent;
        case Outcome::Refused: return Driver::WriteResult::Refused;
        case Outcome::NotSent: return Driver::WriteResult::DoesNotFit;
        default: return Driver::WriteResult::NoAnswer;
    }
}

} // namespace

FlowDriver::~FlowDriver()
{
    // (a driver is stopped before it is destroyed; this is for one that was not - the thread must not outlive it.
    // The thread calls the driver's virtual functions: a class derived from FlowDriver calls stop() in its own
    // destructor, while those are still its own.)
    running_ = false;
    wake_.notify_all();
    if(thread_.joinable()) thread_.join();
}

bool FlowDriver::start()
{
    std::set<Tag*> seen;
    for(size_t r = 0; r < write_rows(); r++) {
        Tag* t = &write_row_tag(r);
        if(!seen.insert(t).second) continue;
        t->subscribe(SubGroup::Driver, [this](Tag& tag, const Value& v, const void* src) { on_tag_changed(tag, v, src); }, true);
    }
    running_ = true;
    state_ = State::Connecting;
    thread_ = std::thread([this] { thread_main(); });
    return true;
}

void FlowDriver::stop()
{
    if(!running_.exchange(false) && !thread_.joinable()) return;
    wake_.notify_all();
    if(thread_.joinable()) thread_.join();
}

void FlowDriver::device_posted()
{
    { std::lock_guard<std::mutex> lock(qlock_); }       // (idle_wait looks under this lock: the wake cannot fall between)
    wake_.notify_all();
}

bool FlowDriver::writes_waiting()
{
    std::lock_guard<std::mutex> lock(qlock_);
    return !queue_.empty() || in_flight_;
}

uint32_t FlowDriver::values_old_ms() const
{
    uint32_t most = 0;
    for(const OldValues& o : values_old_units()) most = std::max(most, o.ms);
    return most;
}

// T14 / T14u: a unit is old when the time since its last complete read ended is longer than old_ms(), or that read took
// longer - without the time spent on other units' reads that got no answer (lost_ms_ since then, and a read of another
// unit still on the wire), but at most one timeout_ms of it (Q7-3: with many silent units every round waits for several
// timeouts, and the values of the unit that answers are really that old). One unit: the driver's rounds, as #506 had it.
std::vector<Driver::OldValues> FlowDriver::values_old_units() const
{
    if(source() != Source::Polling || state_.load() != State::Running || reads_nothing_.load()) return {};
    const uint32_t limit = old_ms();
    // (the read on the wire first, then lost_ms_: the thread adds a timeout to lost_ms_ before it clears wire_, so a
    // timeout that ends between the two is taken off twice - never not at all; lost_ms_ under the lock: not older than
    // the pass_ it is compared with)
    const uint64_t wire = wire_.load();
    const int wire_unit = wire ? static_cast<int>(static_cast<uint32_t>(wire)) - 2 : 0;
    std::vector<OldValues> out;
    std::lock_guard<std::mutex> lock(unit_lock_);
    const uint32_t lost = lost_ms_.load(), now = millis();          // (now: after all that is read here)
    const uint32_t wire_ms = wire ? now - static_cast<uint32_t>(wire >> 32) : 0;
    for(const auto& [u, p] : pass_) {
        if(silent_units_.count(u)) continue;                            // ("no answer": not old as well)
        uint64_t left_out = static_cast<uint32_t>(lost - p.lost);
        if(wire && wire_unit != u) left_out += wire_ms;                 // (another unit's read: maybe a timeout)
        const int64_t since = static_cast<int64_t>(static_cast<uint32_t>(now - p.ended)) - static_cast<int64_t>(std::min<uint64_t>(left_out, cfg_.timeout_ms));
        if(since > static_cast<int64_t>(limit) || p.took > limit) out.push_back({ units_read_ > 1 ? u : -1, now - p.began });
    }
    return out;
}

std::string FlowDriver::values_old_advice() const
{
    if(source() != Source::Polling || state_.load() != State::Running || reads_nothing_.load()) return "";
    const uint32_t took = static_cast<uint32_t>(last_round_.load()), limit = old_ms();
    if(took <= limit) return "";
    return vformat("a round of reading takes %.1f s, longer than the %.1f s after which the values count as old (5 x poll_ms %u ms, "
                   "at least %u s) - raise poll_ms (the limit is 5 x poll_ms) or read fewer rows",
                   took / 1000.0, limit / 1000.0, static_cast<unsigned>(cfg_.poll_ms), static_cast<unsigned>(cfg_.old_min_ms / 1000));
}

bool FlowDriver::write_pending(const Tag& t) const
{
    std::lock_guard<std::mutex> lock(qlock_);
    auto it = pending_.find(&t);
    return it != pending_.end() && it->second > 0;
}

std::vector<std::string> FlowDriver::not_answering() const
{
    std::lock_guard<std::mutex> lock(unit_lock_);
    std::vector<std::string> out;
    for(int u : silent_units_) out.push_back("unit " + std::to_string(u));
    return out;
}

// UI thread: a mapped tag was written. Each row of it that is written gets the value, unless it does not fit (said:
// refuse_write) or the driver does not take writes now (accept_write: not connected, not read on this connection).
void FlowDriver::on_tag_changed(Tag& tag, const Value& v, const void* source)
{
    if(source == this) return;
    bool queued = false;
    for(size_t r = 0; r < write_rows(); r++) {
        if(&write_row_tag(r) != &tag) continue;
        if(refuse_write(tag.name(), misfit(r, v))) continue;
        if(!accept_write(tag, v)) continue;
        if(queue_write(r, v)) queued = true;
    }
    if(queued) wake_.notify_all();          // (between two rounds: the write goes out now)
}

bool FlowDriver::read_modify_write(Tag& tag, const Rmw& op)
{
    bool queued = false;
    for(size_t r = 0; r < write_rows(); r++) {
        if(&write_row_tag(r) != &tag) continue;
        const Value now = tag.get();
        if(!accept_write(tag, now)) continue;              // (not connected, not read yet: said there)
        if(queue_write(r, now, &op)) queued = true;
    }
    if(queued) wake_.notify_all();
    return queued;
}

bool FlowDriver::rmw_waiting(const Tag& tag) const
{
    std::lock_guard<std::mutex> lock(qlock_);
    if(in_flight_rmw_ == &tag) return true;
    for(const Write& w : queue_) if(w.rmw && &write_row_tag(w.row) == &tag) return true;
    return false;
}

bool FlowDriver::queue_write(size_t r, const Value& v, const Rmw* op)
{
    Tag& tag = write_row_tag(r);
    const Write w{ r, v, op != nullptr, op ? *op : Rmw{} };
    std::vector<Write> dropped;                  // (said outside the lock)
    bool closed = false;
    {
        std::lock_guard<std::mutex> lock(qlock_);
        // accept_write said yes, and the connection went before the write got here (review Q5A-6): it would wait through
        // the failed tries and go out first on the next connection, before the device was read - not queued
        if(!taking_) closed = true;
        else if(queue_.size() < kWriteQueueLen) { queue_.push_back(w); pending_[&tag]++; }
        else {
            // Many are waiting: the newest value of a row is the one that counts - it takes the place of the one waiting
            // and goes to the end (the writes still go out in the order they were made). A row that is not waiting gets a
            // place while there is room; with none left the oldest write gives its place. An inc / dec / toggle is never
            // merged: it neither takes the place of another nor gives its own (#531).
            if(!queue_full_said_ && link_state() != 1) {
                queue_full_said_ = true;
                HML_WARN("%s: %zu writes are waiting (no connection?): from now on only the newest value of each tag is kept", type(), queue_.size());
            }
            auto old = std::find_if(queue_.rbegin(), queue_.rend(), [r](const Write& q) { return q.row == r; });
            if(!w.rmw && old != queue_.rend() && !old->rmw) { queue_.erase(std::next(old).base()); queue_.push_back(w); }
            else if(queue_.size() < kWriteQueueMax) { queue_.push_back(w); pending_[&tag]++; }
            else {
                const Write gone = queue_.front();
                queue_.pop_front();
                pending_[&write_row_tag(gone.row)]--;
                queue_.push_back(w);
                pending_[&tag]++;
                dropped.push_back(gone);
            }
        }
    }
    if(closed) { write_dropped(tag, v); return false; }
    for(const Write& d : dropped) write_dropped(write_row_tag(d.row), d.v, true);
    return true;
}

// ---------------------------------------------------------------- the thread

void FlowDriver::thread_main()
{
    while(running_) {
        if(!connect()) { backoff_wait(); continue; }
        bool stopped = false;
        for(;;) {
            const uint32_t t0 = millis();
            const Step s = round();
            if(s == Step::Stopped || !running_) { stopped = true; break; }
            if(s == Step::Lost) { backoff_wait(); break; }
            if(source() == Source::Polling) {
                const uint32_t elapsed = millis() - t0;
                if(elapsed < cfg_.poll_ms) idle_wait(cfg_.poll_ms - elapsed);
                if(state_ == State::Backoff) { backoff_wait(); break; }       // (a write between rounds lost the device)
                if(!running_) { stopped = true; break; }
            }
        }
        if(stopped) break;
    }
    // T9: stopped (DriverRegistry::stop_all let the queue go out first)
    const bool was = connected_said_;
    connected_said_ = cannot_connect_said_ = no_answer_said_ = false;
    tries_ = 0;
    close();
    drop_queue();
    device_fail_all("not connected");
    link_set(false);
    if(status_) status_->set_number(0, this);
    if(was) HML_INFO("%s %s disconnected", type(), describe().c_str());
    state_ = State::Stopped;
}

// T1 / T2 / T3
bool FlowDriver::connect()
{
    state_ = State::Connecting;
    const Answer a = open();
    if(!running_) { close(); return false; }
    if(a.kind != Outcome::Ok) {
        close();
        device_fail_all("not connected");
        if(status_) status_->set_number(0, this);
        try_failed(true, a.why.empty() ? "no answer" : a.why);
        state_ = State::Backoff;
        return false;
    }
    state_ = State::Initialising;
    link_set(true);                           // ("connected" is said at read done: read_done_said)
    return true;
}

FlowDriver::Step FlowDriver::keepalive_due()
{
    if(liveness() != Liveness::KeepAlive) return Step::Go;
    const uint32_t due = keepalive_deadline_ms();
    if(due == 0 || static_cast<int32_t>(millis() - due) < 0) return Step::Go;
    lost(Answer::no_answer("no keep-alive"), "keep-alive");
    return Step::Lost;
}

FlowDriver::Step FlowDriver::round()
{
    if(source() == Source::Subscription) {
        Step s = serve_writes_and_devices(true);
        if(s != Step::Go) return s;
        if((s = keepalive_due()) != Step::Go) return s;
        const Answer a = pump(kPumpMs);
        if(!running_) return Step::Stopped;
        if(a.lost()) { lost(a, "waiting for data"); return Step::Lost; }
        if(state_ == State::Initialising && all_first_values()) {          // T4
            open_queue();
            state_ = State::Running;
            backoff_ = cfg_.reconnect_ms;
            link_polled();
            read_done_said();
        }
        return Step::Go;
    }

    const uint32_t t0 = millis();
    begin_round();
    const size_t n = read_requests();
    reads_nothing_ = n == 0;                  // (T14: writes that keep the round busy make no value old - there is none)
    size_t asked = 0;
    bool all_answered = true;
    std::set<int> skip;                       // the units that did not answer a read in this round (T10)
    std::set<int> units;                      // the units this round reads (-1: a driver without units - the path is one)
    for(size_t i = 0; i < n; i++) units.insert(read_unit(i));
    if(units.empty()) units.insert(-1);       // (nothing to read: the driver is one - T14 as before, e.g. writes only)
    std::set<int> resting;                    // T15: units whose rest is not over - not asked in this round
    for(const auto& r : rest_) if(static_cast<int32_t>(t0 - r.second.due) < 0) resting.insert(r.first);
    uint32_t lost_here = 0;                   // T14u: the ms of this round's reads that got no answer (a unit's, T10)
    if(n == 0) {                              // nothing to read: what waits goes out all the same (System > Addresses)
        const Step s = serve_writes_and_devices(true);
        if(s != Step::Go) return s;
    }
    for(size_t i = 0; i < n; i++) {
        Step s = serve_writes_and_devices(true);        // a write before the next read
        if(s != Step::Go) return s;
        if((s = keepalive_due()) != Step::Go) return s;
        const int unit = read_unit(i);
        if(skip.count(unit) || resting.count(unit)) { all_answered = false; continue; }
        pace();
        // (#779: the wait ends at once when the driver is stopped - no read of the round goes out after that, without its wait)
        if(!running_) return Step::Stopped;
        const uint32_t sent = millis();
        wire_ = (static_cast<uint64_t>(sent) << 32) | static_cast<uint32_t>(unit + 2);
        const Answer a = read(i);
        answered();
        if(a.kind == Outcome::NoAnswer && units.size() > 1) {            // T14u: not counted against the other units
            const uint32_t ms = millis() - sent;
            lost_here += ms;
            lost_ms_ += ms;
        }
        wire_ = 0;
        asked++;
        if(!running_) return Step::Stopped;
        if(a.kind == Outcome::Refused && a.unit >= 0) {                 // T6u: a gateway says the unit behind it does not answer
            latest_[a.unit] = true;                                     // (the device answered: read done, no re-init)
            rest_.erase(a.unit);                                        // (an answer: no rest - T15)
            skip.insert(a.unit);
            all_answered = false;
            unanswered_.insert(a.unit);
            unit_state(a.unit, false);
            continue;
        }
        if(a.kind == Outcome::Ok || a.kind == Outcome::Refused || a.kind == Outcome::NotSent) {
            latest_[unit] = true;                                       // (an error answer is an answer: T11)
            rest_.erase(unit);                                          // (... and ends a rest: T15)
            unanswered_.erase(unit);                                    // (... and lets inc / dec / toggle to it go again)
            if(unit >= 0) unit_state(unit, true);
            continue;
        }
        if(a.kind == Outcome::NoAnswer) {
            const int u = a.unit >= 0 ? a.unit : unit;
            latest_[u] = false;
            if(path_quiet(units)) {                                     // T11: no unit answers - the path's timeout
                lost(units.size() > 1 ? Answer::no_answer("no unit answers") : a, "reading");
                return Step::Lost;
            }
            skip.insert(u);                                             // T10: this unit's problem, the path goes on
            rest_unit(u);                                               // T15: asked again after a rest
            unanswered_.insert(u);
            all_answered = false;
            unit_state(u, false);
            continue;
        }
        lost(a, "reading");                                             // T5 / T12
        return Step::Lost;
    }
    if(!round_complete()) return Step::Go;                              // (the round is done again: a re-plan)
    const uint32_t elapsed = millis() - t0, took = elapsed > lost_here ? elapsed - lost_here : 0;
    last_round_ms_ = elapsed;
    last_round_ = (static_cast<uint64_t>(t0) << 32) | took;             // (T14: one value - read whole from the UI thread)
    {
        // T14u: the units read whole in this round (not silent, not resting, every read answered) have a new complete read
        std::lock_guard<std::mutex> lock(unit_lock_);
        units_read_ = units.size();
        const uint32_t lost = lost_ms_.load();
        // (at most one timeout_ms of the round's timeouts is left out of a unit's measure - Q7-3)
        const uint32_t left_out = std::min(lost_here, cfg_.timeout_ms), took_u = elapsed > left_out ? elapsed - left_out : 0;
        for(int u : units) if(!skip.count(u) && !resting.count(u)) pass_[u] = { t0, took_u, t0 + elapsed, lost };
    }
    if(state_ == State::Initialising) open_queue();                     // (before link_polled lets accept_write say yes)
    link_polled();                                                      // T7 (the first on a connection: T4)
    if(state_ == State::Initialising) {
        state_ = State::Running;
        backoff_ = cfg_.reconnect_ms;                                   // (only here: never at the TCP connect)
        read_done_said();
    }
    else if(all_answered) late_round(elapsed, asked);
    return Step::Go;
}

FlowDriver::Step FlowDriver::serve_writes_and_devices(bool device_too)
{
    for(;;) {
        if(!running_) return Step::Stopped;
        bool write = false;
        {
            std::lock_guard<std::mutex> lock(qlock_);
            write = !queue_.empty();
            if(queue_.empty()) queue_full_said_ = false;
        }
        Step s = Step::Go;
        if(write) s = do_write();
        else if(device_too) {
            uint64_t id = 0;
            DeviceRequest rq;
            if(!device_next(id, rq)) return Step::Go;
            DeviceResult rs;
            pace();
            const Answer a = device(rq, rs);
            answered();
            if(a.lost() && rs.error.empty()) rs.error = "no answer";
            device_done(id, std::move(rs));
            if(!running_) return Step::Stopped;
            if(a.lost() && !unit_no_answer(a)) { lost(a, "System > Addresses"); return Step::Lost; }
            continue;
        }
        else return Step::Go;
        if(s != Step::Go) return s;
    }
}

FlowDriver::Step FlowDriver::do_write()
{
    Write w;
    {
        std::lock_guard<std::mutex> lock(qlock_);
        if(queue_.empty()) return Step::Go;
        w = queue_.front();
        queue_.pop_front();
        in_flight_ = true;
        if(w.rmw) in_flight_rmw_ = &write_row_tag(w.row);
    }
    Tag& tag = write_row_tag(w.row);
    Value v = w.v;
    pace();
    const Answer a = w.rmw ? read_modify(w, v) : write(w.row, w.v);
    answered();
    write_done(tag, v, write_result(a.kind), a.kind == Outcome::NotSent ? a.why : std::string());      // (T6w; T5: NoAnswer)
    {
        std::lock_guard<std::mutex> lock(qlock_);
        pending_[&tag]--;
        in_flight_ = false;
        in_flight_rmw_ = nullptr;
    }
    if(!running_) return Step::Stopped;
    if(!a.lost() || unit_no_answer(a)) return Step::Go;              // (a unit's: said, no re-init)
    lost(a, w.rmw ? "inc / dec / toggle" : "writing");
    return Step::Lost;
}

// inc / dec / toggle (#531): the row is read now, the value read is the tag's (a read), the new one is computed from it -
// at the tag's limits, as write_tag fits an inc (Fit::Clamp) - and written. out: what was written (or the tag's value
// when nothing was).
Answer FlowDriver::read_modify(const Write& w, Value& out)
{
    Tag& tag = write_row_tag(w.row);
    // Q7-1: a unit whose latest read got no answer (resting too) is not asked - neither read nor written. On a serial line
    // the late answer to that read may still come, and would be taken as this read's: a value nobody chose written.
    const int unit = write_unit(w.row);
    if(unit >= 0 && unanswered_.count(unit)) return Answer::no_answer(vformat("unit %d does not answer", unit), unit);
    double now = 0;
    const Answer a = read_row(w.row, now);
    answered();
    if(a.kind != Outcome::Ok) {
        // (a gateway: the unit behind it does not answer - as a write that gets that: "no answer", no re-init)
        if(a.kind == Outcome::Refused && a.unit >= 0) { unanswered_.insert(a.unit); return Answer::no_answer(a.why, a.unit); }
        if(a.kind == Outcome::NoAnswer && unit >= 0) {
            // Q8-1: a read: handled as a round's read that got no answer (T10, T15) - the unit rests, so the round does not
            // ask it again at once and take this read's late answer (on a serial line) as its own
            const int u = a.unit >= 0 ? a.unit : unit;
            latest_[u] = false;
            rest_unit(u);
            unanswered_.insert(u);
            unit_state(u, false);
        }
        if(a.lost()) return a;
        // refused: as a refused read of a round, the tag does not hold the device's value - greyed until the next value
        tag.set_device_refused(true);
        HML_WARN("%s: '%s' is not written: the read before the %s was refused (%s)", type(), tag.name().c_str(), w.op.toggle ? "toggle" : "inc / dec",
                 a.why.c_str());
        return Answer::refused(a.why);
    }
    tag.set_number_from_device(now, this);
    double n = w.op.toggle ? (now != 0 ? 0 : 1) : now + w.op.by;
    double lo = 0, hi = 0;
    if(!w.op.toggle && tag.limits(lo, hi) && (tag.type() == TagType::Int || tag.type() == TagType::Float)) n = std::min(std::max(n, lo), hi);
    out = tag.coerced(Value::number(n));
    if(std::string why = misfit(w.row, out); !why.empty()) return Answer::not_sent(why);
    pace();
    return write(w.row, out);
}

// #579: a device (an RS-485 converter that turns round slowly, an old unit or gateway) that misses a request sent right
// after its answer gets "send_wait_ms" between them. 0 (the default): none, as always.
void FlowDriver::pace()
{
    if(!cfg_.send_wait_ms || !answered_once_) return;
    const auto until = answered_at_ + std::chrono::milliseconds(cfg_.send_wait_ms);
    std::unique_lock<std::mutex> lock(qlock_);
    // (until it is really over: a wait of the condition may end a little early - 142 of 150 ms on Windows)
    while(running_.load() && std::chrono::steady_clock::now() < until) wake_.wait_until(lock, until);
}
void FlowDriver::answered()
{
    answered_at_ = std::chrono::steady_clock::now();
    answered_once_ = true;
}

// T5: the connection is given up - what waited is said, nothing is kept for the next one (a reconnect is a start).
void FlowDriver::lost(const Answer& a, const char* what)
{
    close();
    link_set(false);
    // (what waited behind a write or read that got no answer: "no answer" - the connection did not go first; #483, Q4-7)
    drop_queue(a.kind == Outcome::NoAnswer);
    device_fail_all("not connected");
    if(status_) status_->set_number(0, this);
    const std::string why = !a.why.empty() ? a.why : a.kind == Outcome::NoAnswer ? "no answer" : "connection lost";
    if(running_ && connected_said_) {          // a loss after read done: one line, and a new episode
        connected_said_ = false;
        HML_WARN("%s %s: communication error (%s: %s), reconnecting", type(), describe().c_str(), what, why.c_str());
    }
    else if(running_) try_failed(false, std::string(what) + ": " + why);
    clear_units();
    state_ = State::Backoff;
}

// T11: no unit has answered in its latest read - every unit the round reads was read on this connection, and not one of
// them answered (an error answer is an answer; a unit not read yet keeps this from being said: a first round in which
// no unit answers is quiet, one in which some were not asked yet is not). One unit: its timeout is the path's.
bool FlowDriver::path_quiet(const std::set<int>& units) const
{
    for(int u : units) {
        auto it = latest_.find(u);
        if(it == latest_.end() || it->second) return false;
    }
    return !units.empty();
}

// A re-init is a start: no unit is "not answering" and none has a latest read (its rows were greyed with the link).
void FlowDriver::clear_units()
{
    latest_.clear();
    rest_.clear();
    unanswered_.clear();
    std::lock_guard<std::mutex> lock(unit_lock_);
    silent_units_.clear();
    pass_.clear();
}

// T15: the unit's read got no answer - not asked by the rounds' reads for reconnect_ms after now, then twice as long after
// each further timeout, up to reconnect_max_ms.
void FlowDriver::rest_unit(int unit)
{
    const uint32_t cap = std::max(cfg_.reconnect_max_ms, cfg_.reconnect_ms);
    auto it = rest_.find(unit);
    const uint32_t ms = it == rest_.end() ? cfg_.reconnect_ms : std::min<uint32_t>(it->second.wait_ms * 2 > it->second.wait_ms ? it->second.wait_ms * 2 : it->second.wait_ms, cap);
    rest_[unit] = { ms, millis() + ms };
}

// T4: read done - the end of an episode; "connected" is said here, not at the TCP connect (a device that takes the
// connection and never answers would say "connected" and "communication error" at every back-off: #483).
void FlowDriver::read_done_said()
{
    if(connected_said_) return;
    connected_said_ = true;
    if(tries_ > 0) HML_INFO("%s %s connected (after %u failed tries)", type(), describe().c_str(), static_cast<unsigned>(tries_));
    else HML_INFO("%s %s connected", type(), describe().c_str());
    cannot_connect_said_ = no_answer_said_ = false;
    tries_ = 0;
}

// A try that did not get to read done: the first of each kind in an episode is said, then (while it goes on) a summary
// at most every kSummaryMs - not a line at every back-off.
void FlowDriver::try_failed(bool connecting, const std::string& why)
{
    const char* first = connecting ? "cannot connect" : "connected, but cannot get an answer";
    const uint32_t now = millis();
    if(tries_++ == 0) episode_ms_ = summary_ms_ = now;
    bool& said = connecting ? cannot_connect_said_ : no_answer_said_;
    if(!said) {
        said = true;
        summary_ms_ = now;
        HML_WARN("%s %s: %s (%s), trying again", type(), describe().c_str(), first, why.c_str());
        return;
    }
    if(now - summary_ms_ < kSummaryMs) return;
    summary_ms_ = now;
    HML_WARN("%s %s: still no answer - %u tries in %u min (the last: %s: %s), trying again", type(), describe().c_str(),
             static_cast<unsigned>(tries_), static_cast<unsigned>((now - episode_ms_) / 60000), first, why.c_str());
}

void FlowDriver::open_queue()
{
    std::lock_guard<std::mutex> lock(qlock_);
    taking_ = true;
}

void FlowDriver::drop_queue(bool no_answer)
{
    std::deque<Write> gone;
    {
        std::lock_guard<std::mutex> lock(qlock_);
        taking_ = false;                         // (closed: a write accepted just before the loss is not kept - queue_write)
        gone.swap(queue_);
        for(const Write& w : gone) pending_[&write_row_tag(w.row)]--;
        queue_full_said_ = false;
    }
    for(const Write& w : gone) write_dropped(write_row_tag(w.row), w.v, false, no_answer);
}

// T8: wait, then the next wait is twice as long (up to the cap) - until a round was read (T4).
void FlowDriver::backoff_wait()
{
    state_ = State::Backoff;
    const uint32_t ms = backoff_.load();
    {
        std::unique_lock<std::mutex> lock(qlock_);
        wake_.wait_for(lock, std::chrono::milliseconds(ms), [this] { return !running_.load(); });
    }
    backoff_ = std::min<uint32_t>(ms * 2 > ms ? ms * 2 : ms, std::max(cfg_.reconnect_max_ms, cfg_.reconnect_ms));
}

// T7: until the next round - a write, a request of System > Addresses (or a stop) ends the wait; it is served and the
// wait goes on. (The requests of System > Addresses were served only in a round: with a long poll_ms the page gave up
// after 10 s and the write reached the device later - review Q5A-7.)
void FlowDriver::idle_wait(uint32_t ms)
{
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while(running_) {
        auto deadline = until;
        if(liveness() == Liveness::KeepAlive && keepalive_deadline_ms() != 0) {
            const int32_t left = static_cast<int32_t>(keepalive_deadline_ms() - millis());
            deadline = std::min(deadline, std::chrono::steady_clock::now() + std::chrono::milliseconds(left > 0 ? left : 0));
        }
        {
            std::unique_lock<std::mutex> lock(qlock_);
            wake_.wait_until(lock, deadline, [this] { return !running_.load() || !queue_.empty() || device_waiting(); });
        }
        if(!running_) return;
        if(keepalive_due() != Step::Go) return;
        bool write = false;
        { std::lock_guard<std::mutex> lock(qlock_); write = !queue_.empty(); }
        if((write || device_waiting()) && serve_writes_and_devices(true) != Step::Go) return;
        if(std::chrono::steady_clock::now() >= until) return;
    }
}

void FlowDriver::unit_state(int unit, bool answering)
{
    {
        std::lock_guard<std::mutex> lock(unit_lock_);
        const bool silent = silent_units_.count(unit) != 0;
        if(silent != answering) return;                     // (no change)
        if(answering) silent_units_.erase(unit);
        else { silent_units_.insert(unit); pass_.erase(unit); }        // (T14u: old again only after a complete read)
    }
    if(answering) HML_INFO("%s %s: unit %d answers again", type(), describe().c_str(), unit);
    else HML_WARN("%s %s: unit %d does not answer", type(), describe().c_str(), unit);
    unit_answering(unit, answering);
}

// A round that takes longer than "poll_ms": said once when three in a row were late (every request answered), again
// only after the rounds were in time for a while (review 5 PCP3; was Modbus only).
void FlowDriver::late_round(uint32_t elapsed, size_t requests)
{
    if(elapsed > cfg_.poll_ms) {
        timely_rounds_ = 0;
        if(++late_rounds_ >= 3 && !late_said_) {
            late_said_ = true;
            HML_WARN("%s: a round of reading takes %u ms, longer than \"poll_ms\" (%u ms): %zu request(s), about %u ms each. The values are that much "
                     "older than asked for - a longer \"poll_ms\" or fewer items help",
                     type(), static_cast<unsigned>(elapsed), static_cast<unsigned>(cfg_.poll_ms), requests,
                     static_cast<unsigned>(requests > 0 ? elapsed / static_cast<uint32_t>(requests) : 0));
        }
        return;
    }
    late_rounds_ = 0;
    if(late_said_ && ++timely_rounds_ >= 50) {
        late_said_ = false;
        HML_INFO("%s: the rounds of reading are within \"poll_ms\" (%u ms) again", type(), static_cast<unsigned>(cfg_.poll_ms));
    }
}

} // namespace hml
