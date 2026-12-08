#include "network_writes.hpp"
#include <algorithm>
#include <chrono>
#include "util.hpp"

namespace hml {

struct NetworkWrites::Entry {
    enum class State { Waiting, Running, Done, Dropped };
    const Driver* owner;
    Tag*          tag;
    Value         value;
    WriteOrigin   origin;
    Done          done;
    State         state = State::Waiting;   // (lock_)
    Lost          lost = Lost::None;        // (Dropped)
    WriteResult   result;                   // (Done)
};

NetworkWrites& network_writes()
{
    static NetworkWrites inst;
    return inst;
}

void NetworkWrites::drop_locked(Entry& e, Lost why)
{
    e.state = Entry::State::Dropped;
    e.lost = why;
}

std::shared_ptr<NetworkWrites::Entry> NetworkWrites::post(const Driver* owner, Tag& tag, Value v, const WriteOrigin& origin, Done done, Lost* lost)
{
    std::unique_lock<std::mutex> l(lock_);
    if(lost) *lost = closed_ ? Lost::Stopping : Lost::None;
    if(closed_) return nullptr;
    bool gave = false;
    if(queue_.size() >= kLimit) {
        // A flood: the newest value of a tag is the one that counts (as the drivers' write queue) - it takes the place of
        // the one of that tag that waits, and goes to the end (the writes still go in the order they were made). A tag
        // that does not wait: the oldest write gives its place. The last command always wins, at most kLimit wait.
        auto old = std::find_if(queue_.rbegin(), queue_.rend(), [&](const std::shared_ptr<Entry>& x) { return x->tag == &tag; });
        auto gone = old != queue_.rend() ? std::next(old).base() : queue_.begin();
        drop_locked(**gone, Lost::Full);                         // (an OPC UA client that waits for it: answered now)
        queue_.erase(gone);
        dropped_++;
        gave = true;
    }
    auto e = std::make_shared<Entry>(Entry{ owner, &tag, std::move(v), origin, std::move(done) });
    queue_.push_back(e);
    l.unlock();
    if(gave) answered_.notify_all();
    return e;
}

std::optional<WriteResult> NetworkWrites::wait(const std::shared_ptr<Entry>& e, uint32_t ms, Lost* lost, const std::atomic<bool>* keep_going)
{
    std::unique_lock<std::mutex> l(lock_);
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    // (Running: the UI thread has it - write_tag never waits for this thread, so it ends soon: waited for past `ms`)
    while(e->state == Entry::State::Waiting && (!keep_going || *keep_going)) {
        const auto now = std::chrono::steady_clock::now();
        if(now >= until) break;
        answered_.wait_until(l, std::min(until, now + std::chrono::milliseconds(kSliceMs)));
    }
    if(e->state == Entry::State::Waiting) {                                    // (never written after the answer)
        drop_locked(*e, keep_going && !*keep_going ? Lost::Stopping : Lost::TimedOut);
        for(auto it = queue_.begin(); it != queue_.end(); ++it) if(*it == e) { queue_.erase(it); break; }
    }
    answered_.wait(l, [&] { return e->state != Entry::State::Running; });
    if(e->state == Entry::State::Done) return e->result;
    if(lost) *lost = e->lost;
    return std::nullopt;
}

int NetworkWrites::run()
{
    int n = 0;
    {
        // (a flood: the queue was full - said at most once a second, with the count)
        std::lock_guard<std::mutex> l(lock_);
        const uint64_t dropped = dropped_.load();
        if(dropped != dropped_said_ && (dropped_said_ == 0 || millis() - said_at_ >= 1000)) {
            HML_WARN("network writes: %llu merged or dropped (%llu since the start) - over %u waiting only the newest value of each tag is kept: a peer sends faster than the screen takes them",
                     static_cast<unsigned long long>(dropped - dropped_said_), static_cast<unsigned long long>(dropped), static_cast<unsigned>(kLimit));
            dropped_said_ = dropped;
            said_at_ = millis();
        }
    }
    for(size_t left = waiting(); left > 0; left--) {
        std::shared_ptr<Entry> e;
        {
            std::lock_guard<std::mutex> l(lock_);
            if(queue_.empty()) break;
            e = std::move(queue_.front());
            queue_.pop_front();
            if(e->state != Entry::State::Waiting) continue;      // (cancelled: answered BadTimeout, or its driver stopped)
            e->state = Entry::State::Running;
        }
        const WriteResult r = write_tag(*e->tag, WriteInput::exact(e->value), e->origin);
        if(e->done) e->done(r);
        {
            std::lock_guard<std::mutex> l(lock_);
            e->result = r;
            e->state = Entry::State::Done;
        }
        answered_.notify_all();
        n++;
    }
    return n;
}

void NetworkWrites::close()
{
    {
        std::lock_guard<std::mutex> l(lock_);
        closed_ = true;
        for(auto& e : queue_) if(e->state == Entry::State::Waiting) drop_locked(*e, Lost::Stopping);
        queue_.clear();
    }
    answered_.notify_all();
}

void NetworkWrites::open()
{
    std::lock_guard<std::mutex> l(lock_);
    closed_ = false;
}

void NetworkWrites::forget(const Driver* owner)
{
    {
        std::lock_guard<std::mutex> l(lock_);
        for(auto it = queue_.begin(); it != queue_.end();) {
            if((*it)->owner != owner) { ++it; continue; }
            if((*it)->state == Entry::State::Waiting) drop_locked(**it, Lost::Stopping);
            it = queue_.erase(it);
        }
    }
    answered_.notify_all();
}

size_t NetworkWrites::waiting() const
{
    std::lock_guard<std::mutex> l(lock_);
    return queue_.size();
}

} // namespace hml
