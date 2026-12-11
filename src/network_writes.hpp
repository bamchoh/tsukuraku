// Writes from the network: put in a queue on the network thread, written on the UI thread (issue #483, "threads").
//
// An MQTT message on a subscribed topic (driver_mqtt.cpp) and a write of an OPC UA client to the server
// (driver_opcua.cpp) arrive on their drivers' own threads. They do not write the tag there: they put the write in this
// queue (post) and nothing else. The UI thread - the one that starts, stops and reloads the drivers - takes the queue in
// its loop (run: main.cpp, before the tag store's dispatch) and writes each through the one write pipeline (write_tag),
// in the order they arrived. So write_tag, the drivers it asks and the tag's commit are the UI thread's only: a driver is
// never stopped or replaced while a write to it is checked (what #475 / #477 guarded with a shared_ptr and a lock).
//
//   - The OPC UA server answers its client with the pipeline's result: its write callback waits for it (wait) at most
//     kAnswerMs (1 s). Not taken by the UI thread by then (a frozen screen, a long reload): BadTimeout, and the write is
//     cancelled - it is never done after the answer. One the UI thread has taken is finished and answered (write_tag
//     never waits for a network thread).
//     One Write request of a client with many values comes one value at a time (the server's thread posts the next
//     only after the answer of the one before): a pass of the loop that answered such a write goes on taking what comes
//     next - for at most kBatchMs, and only while the next comes within kGapUs - so that a request of 600 values is
//     written in a few passes, not in 600 (and the other clients do not wait behind it for seconds).
//   - MQTT has nobody to answer: queue only; the driver says a refusal in the log (`done`, on the UI thread).
//   - The drivers stop (stop_all: a reload, Driver Apply, the runtime stops): what still waits is dropped, never written
//     to the drivers started next (close at the start of stop_all, open at its end; a waiting OPC UA callback gives up at
//     once - the server is stopped next, its thread joined). A network driver stopped on its own drops its own (forget).
//   - At most kLimit writes wait. Past that (a peer that sends faster than the screen's loop takes them - an MQTT
//     flood) only the newest value of each tag is kept, as in the drivers' write queue: a new write takes the place of
//     the one of its tag that waits and goes to the end; a tag that does not wait takes the place of the oldest write.
//     So the last command always wins. Counted (dropped: merged or dropped), and said in the system log at most once
//     a second, with the count.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include "write_tag.hpp"

namespace hml {

class Driver;

class NetworkWrites {
public:
    static constexpr size_t   kLimit = 1024;      // writes that wait at most (past it: merged by tag, else refused)
    static constexpr uint32_t kAnswerMs = 1000;   // the OPC UA server waits this long for the UI thread's result

    struct Entry;
    // UI thread, after write_tag: the poster's own word on the result (MQTT: the log)
    using Done = std::function<void(const WriteResult&)>;
    // Why a write was not queued, or not answered (Full: a flood - a newer write of its tag took its place, or it was refused)
    enum class Lost { None, Full, Stopping, TimedOut };

    // Network thread: the write of `v` to `tag` for `origin`, from driver `owner`. nullptr: not queued (`lost`: the
    // drivers are stopping, or Full: kLimit writes of other tags wait) - nothing is written. A flood: an older write of
    // a tag written again gives its place.
    // `answer`: the poster waits for the result (wait) and may post the next value of the same request right after it.
    std::shared_ptr<Entry> post(const Driver* owner, Tag& tag, Value v, const WriteOrigin& origin, Done done = {}, Lost* lost = nullptr,
                                bool answer = false);
    // Network thread: the result of `e`, waited for at most `ms`. nullopt: not written and never will be (`lost`: not
    // taken in time - cancelled now -, dropped because the drivers stop, or a newer write took its place: Full). `keep_going` (the poster's "running"): false
    // ends the wait within kSliceMs, cancelled as well - the UI thread that stops the poster joins its thread.
    static constexpr uint32_t kSliceMs = 20;
    std::optional<WriteResult> wait(const std::shared_ptr<Entry>& e, uint32_t ms, Lost* lost = nullptr, const std::atomic<bool>* keep_going = nullptr);

    // UI thread: writes what waits, in the order it came (what came while it runs: the next pass - but after a write a
    // poster waits for, what comes within kGapUs is taken too, for at most kBatchMs in all). How many were written.
    static constexpr uint32_t kBatchMs = 10;
    static constexpr uint32_t kGapUs = 1000;
    int run();
    // UI thread: the drivers stop - what waits is dropped and nothing is queued until open()
    void close();
    void open();
    // Any thread (the driver's stop): what `owner` posted and still waits is dropped
    void forget(const Driver* owner);

    size_t   waiting() const;
    uint64_t dropped() const { return dropped_.load(); }     // since the start: gave their place to a newer write, or refused (a flood)
    // Tests: the next flood is said at the next run, with its own count - not held back by a flood of an earlier test
    // within the last second (#593)
    void reset_said_for_tests();

private:
    void drop_locked(Entry& e, Lost why);
    mutable std::mutex lock_;
    std::condition_variable answered_;
    std::deque<std::shared_ptr<Entry>> queue_;
    bool closed_ = false;
    std::atomic<uint64_t> dropped_{ 0 };
    std::atomic<uint64_t> posted_{ 0 };          // queued since the start (run: did one come?)
    uint64_t dropped_said_ = 0;                  // (UI thread) the count the system log said last
    uint32_t said_at_ = 0;
};

NetworkWrites& network_writes();

} // namespace hml
