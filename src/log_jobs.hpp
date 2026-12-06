// The long jobs on what was recorded - a log written to a CSV file (the "*.export" actions), the files of an upload
// ("upload.run"), a backup to a USB memory - run here: on one thread of their own, one after the other, never on the
// thread that draws the screens. A data log at its default size took 15 s and 1.2 GB as one pass of the main loop
// (review 5 P1): nothing was drawn, no touch, no alarm, no script, no write to a PLC meanwhile.
//
// What a screen can show (tags only the runtime writes):
//   sys.export.busy    1 while a job runs or waits
//   sys.export.status  what the last job says: "<what>: writing ...", "<what>: 1000000 rows written", "<what>: failed - <why>";
//                      while a failure stands (below), a job that ends well does not say over it: the newest failure stays
//   sys.export.error   1 while a job failed (or was not taken) and no job of the SAME kind ("Upload a", "Data log fast")
//                      has ended well since - another job that goes well does not hide it (review 5, Z2)
//
// A second job started meanwhile waits for its turn. The same job twice (the same file) is not taken a second time
// while the first waits or runs, nor are more than kMaxWaiting (32) waiting ones: a job that is not taken is an error -
// sys.export.error 1, the status "<what>: failed - it is being written already / too many jobs are waiting", the log.
// What belongs together is ONE job (the files of an upload: upload.cpp), so that the limit never takes a part of it. A stop of the runtime (or of the
// project) ends the running job at its next row; what it was writing is removed - every file is written under another
// name ("<file>.part") and gets its own when all of it is there.
//
// Until start() (the tests, --check, an export from the command line) a job runs at once, in post().
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include "logdb.hpp"

namespace hml {

class LogJobs {
public:
    // The job, on the job thread: true = done. note: what the status says after "<what>: " (why it failed).
    // stop becomes true when the runtime stops: end at once, leave nothing half written.
    using Work = std::function<bool(const std::atomic<bool>& stop, std::string& note)>;
    // on the UI thread (poll()) when the job has ended - not for one that was stopped
    using Done = std::function<void(bool ok, const std::string& note)>;
    static constexpr size_t kMaxWaiting = 32;

    LogJobs();
    ~LogJobs();
    void start();                       // jobs run on the thread from now on
    void stop();                        // ends the running job, drops the waiting ones; back to "at once in post()"
    // key: what tells two jobs apart (the file written). title ("Data log": English, shown in the language of the
    // system screens) and detail (a group, a file) name the job in the status. False: not taken (said in the log).
    bool post(const std::string& key, const std::string& title, const std::string& detail, Work work, Done done = nullptr);
    void poll();                        // UI thread: the Done of the jobs that ended, the tags
    bool busy() const;
    void wait_idle();                   // (tests) until no job waits or runs; their Done have run
    void create_tags();                 // sys.export.* (when the project is loaded)

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

LogJobs& log_jobs();

// A CSV export as a job: title and detail name the log ("Data log", "fast"), `path` is the file. The log line and the
// status are written when it has ended; `done` (optional) runs after them with the number of rows (-1: failed).
bool start_export(const std::string& title, const std::string& detail, const std::string& path, LogExport job, std::function<void(int64_t rows)> done = nullptr);

} // namespace hml
