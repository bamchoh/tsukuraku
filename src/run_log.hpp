// When the runtime was running: "start" and "stop" in a table of a log database.
#pragma once
#include <cstdint>
#include <utility>
#include <vector>
#include "logdb.hpp"

namespace hml {

// A log keeps what happened while the runtime ran; for the time in between it knows nothing. That a
// counter "made 0 pieces" or an alarm "was active for 5 minutes" while the HMI was switched off is
// not true: the bar chart and the alarm statistics leave those stretches out. The data log and the
// alarm log each keep this table in their own database file.
class RunLog {
public:
    // with the log: "start" when it is opened for writing
    void open(const LogDbConfig& base, bool read_only)
    {
        LogDbConfig c = base;
        c.max_rows = 10000;
        c.rows_per.clear();
        if(db_.open(c, read_only) && !read_only) db_.add({ "start" });
    }
    // "stop" when the log is closed (a crash leaves none: that stretch is not known as off)
    void close()
    {
        if(db_.is_open() && !db_.read_only()) db_.add({ "stop" });
        db_.close();
    }
    // the stretches [stop, next start) that touch [from, to)
    std::vector<std::pair<int64_t, int64_t>> off(int64_t from, int64_t to)
    {
        std::vector<std::pair<int64_t, int64_t>> out;
        if(!db_.is_open()) return out;
        int64_t stopped = -1;
        for(const LogRow& r : db_.query("", {}, 0, false)) {          // id, ts, event (in the order written)
            if(r.size() < 3) continue;
            const std::string ev = r[2].str();
            if(ev == "stop") stopped = r[1].i;
            else if(ev == "start") {
                if(stopped >= 0 && r[1].i > stopped && r[1].i > from && stopped < to) out.emplace_back(stopped, r[1].i);
                stopped = -1;
            }
        }
        return out;
    }

private:
    LogDb db_{ "run log", "run", { { "event", "TEXT NOT NULL" } } };
};

} // namespace hml
