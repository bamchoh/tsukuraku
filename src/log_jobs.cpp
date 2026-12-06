#include "log_jobs.hpp"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include "system_i18n.hpp"
#include "tag.hpp"
#include "util.hpp"

namespace hml {
namespace {

constexpr const char* kBusyTag = "sys.export.busy";
constexpr const char* kStatusTag = "sys.export.status";
constexpr const char* kErrorTag = "sys.export.error";

void set_bool(const char* name, bool on)
{
    if(Tag* t = tags().find(name); t && (t->get_number() != 0) != on) t->set_number(on ? 1 : 0, nullptr);
}

void set_text(const char* name, const std::string& s)
{
    if(Tag* t = tags().find(name); t && t->get().str != s) t->set_string(s, nullptr);
}

} // namespace

struct LogJobs::Impl {
    struct Job {
        std::string key, what, shown;     // what: for the log (English); shown: for the status tag
        Work work;
        Done done;
        bool ok = false;
        std::string note;
    };
    mutable std::mutex mu;
    std::condition_variable cv;
    std::deque<std::shared_ptr<Job>> waiting, ended;
    std::shared_ptr<Job> running;
    std::atomic<bool> stop_job{ false };
    bool quit = false, threaded = false;
    std::thread th;
    const Job* shown = nullptr;         // (UI thread) the running job the status tag names
    // (UI thread) the kinds of job ("Upload a", "Data log fast": Job::what) whose last one failed, with what the status
    // said, oldest first. sys.export.error stays 1 while one is here: a failed upload was hidden by another one that went
    // well in the same run (review 5, Z2). A kind leaves when a job of it ends well.
    std::vector<std::pair<std::string, std::string>> failed;

    // UI thread: a job of this kind ended (ok) or failed / was not taken (text: what the status says of it)
    void settle(const std::string& kind, bool ok, const std::string& text)
    {
        failed.erase(std::remove_if(failed.begin(), failed.end(), [&](const auto& f) { return f.first == kind; }), failed.end());
        if(!ok) failed.emplace_back(kind, text);
        // The status says what happened to THIS job - an export that went well read "failed" when another kind had
        // failed before (review 5, Y8). A failure that stands is named after it: sys.export.error says that one does.
        std::string shown = text;
        if(ok && !failed.empty()) {
            std::string kinds;
            for(const auto& f : failed) kinds += (kinds.empty() ? "" : ", ") + f.first;
            shown += "  (" + sys_text("not written before") + ": " + kinds + ")";
        }
        set_text(kStatusTag, shown);
        set_bool(kErrorTag, !failed.empty());
    }

    void run()
    {
        std::unique_lock<std::mutex> l(mu);
        for(;;) {
            cv.wait(l, [this] { return quit || !waiting.empty(); });
            if(quit) return;
            running = waiting.front();
            waiting.pop_front();
            const std::shared_ptr<Job> job = running;
            l.unlock();
            job->ok = job->work(stop_job, job->note);
            l.lock();
            running.reset();
            if(!stop_job) ended.push_back(job);
        }
    }

    // the running job is told to end, the waiting ones are dropped, the thread is joined
    void halt()
    {
        if(th.joinable()) {
            size_t dropped = 0;
            {
                std::lock_guard<std::mutex> l(mu);
                quit = true;
                stop_job = true;
                dropped = waiting.size() + (running ? 1 : 0);
                waiting.clear();
            }
            if(dropped) HML_INFO("%zu job(s) on the logs (exports, uploads, a backup) are stopped: what they were writing is removed", dropped);
            cv.notify_all();
            th.join();
        }
        ended.clear();
        failed.clear();
        quit = false;
        stop_job = false;
        threaded = false;
        shown = nullptr;
    }

    // UI thread: the job has ended
    void finish(Job& job)
    {
        settle(job.what, job.ok, job.shown + ": " + (job.ok ? job.note : sys_text("failed") + " - " + job.note));
        if(job.done) job.done(job.ok, job.note);
    }
};

LogJobs::LogJobs() : impl_(std::make_unique<Impl>()) {}
LogJobs::~LogJobs() { impl_->halt(); }      // (not stop(): the tags may be gone when the program ends)

void LogJobs::start()
{
    Impl& m = *impl_;
    if(m.threaded) return;
    m.threaded = true;
    m.th = std::thread([&m] { m.run(); });
}

void LogJobs::stop()
{
    const bool dropped = busy();
    impl_->halt();
    set_bool(kBusyTag, false);
    // (jobs that were running or waiting are gone: not a success)
    if(dropped) { set_text(kStatusTag, sys_text("stopped")); set_bool(kErrorTag, true); }
}

bool LogJobs::post(const std::string& key, const std::string& title, const std::string& detail, Work work, Done done)
{
    Impl& m = *impl_;
    auto job = std::make_shared<Impl::Job>();
    job->key = key;
    job->what = title + (detail.empty() ? "" : " " + detail);
    job->shown = sys_text(title) + (detail.empty() ? "" : " " + detail);
    const std::string& what = job->what;
    job->work = std::move(work);
    job->done = std::move(done);
    if(!m.threaded) {
        static const std::atomic<bool> never{ false };
        job->ok = job->work(never, job->note);
        m.finish(*job);
        return true;
    }
    // A job that is not taken is an error, said where a failed one is: sys.export.error, the status, the log. (It was a
    // warning in the log alone: the files an upload did not get were missing without a sign - review 5, Q4.)
    const char* refused = nullptr;
    {
        std::lock_guard<std::mutex> l(m.mu);
        auto same = [&key](const std::shared_ptr<Impl::Job>& j) { return j && j->key == key; };
        if(same(m.running) || std::any_of(m.waiting.begin(), m.waiting.end(), same)) refused = "it is being written already";
        else if(m.waiting.size() >= kMaxWaiting) refused = "too many jobs are waiting";
        else m.waiting.push_back(job);
    }
    if(refused) {
        HML_ERROR("%s: not started: %s%s", what.c_str(), refused, refused[0] == 't' ? vformat(" (%zu; they run one after the other)", kMaxWaiting).c_str() : "");
        m.settle(job->what, false, job->shown + ": " + sys_text("failed") + " - " + sys_text(refused));
        return false;
    }
    m.cv.notify_all();
    set_bool(kBusyTag, true);
    return true;
}

void LogJobs::poll()
{
    Impl& m = *impl_;
    if(!m.threaded) return;
    std::deque<std::shared_ptr<Impl::Job>> ended;
    std::shared_ptr<Impl::Job> running;
    bool busy;
    {
        std::lock_guard<std::mutex> l(m.mu);
        ended.swap(m.ended);
        running = m.running;
        busy = m.running || !m.waiting.empty();
    }
    for(const auto& job : ended) m.finish(*job);
    if(running && (m.shown != running.get() || !ended.empty())) set_text(kStatusTag, running->shown + ": " + sys_text("writing ..."));
    m.shown = running.get();
    set_bool(kBusyTag, busy);
}

bool LogJobs::busy() const
{
    std::lock_guard<std::mutex> l(impl_->mu);
    return impl_->running || !impl_->waiting.empty();
}

void LogJobs::wait_idle()
{
    Impl& m = *impl_;
    for(;;) {
        poll();
        {
            std::lock_guard<std::mutex> l(m.mu);
            if(!m.running && m.waiting.empty() && m.ended.empty()) return;
        }
        sleep_ms(2);
    }
}

void LogJobs::create_tags()
{
    const Value off = Value::number(0, TagType::Bool), none = Value::string("");
    if(!tags().find(kBusyTag)) tags().create(kBusyTag, TagType::Bool, &off, false, 0, 0);
    if(!tags().find(kErrorTag)) tags().create(kErrorTag, TagType::Bool, &off, false, 0, 0);
    if(!tags().find(kStatusTag)) tags().create(kStatusTag, TagType::String, &none, false, 0, 0);
}

LogJobs& log_jobs()
{
    static LogJobs instance;
    return instance;
}

bool start_export(const std::string& title, const std::string& detail, const std::string& path, LogExport job, std::function<void(int64_t rows)> done)
{
    const std::string what = title + (detail.empty() ? "" : " " + detail);
    auto rows = std::make_shared<int64_t>(-1);
    // (the texts are looked up here, on the UI thread)
    const std::string written = sys_text("%lld rows written"), stopped = sys_text("stopped");
    return log_jobs().post(path, title, detail,
        [job = std::move(job), rows, written, stopped](const std::atomic<bool>& stop, std::string& note) {
            std::string why;
            *rows = job(&stop, &why);
            note = *rows >= 0 ? vformat(written.c_str(), static_cast<long long>(*rows)) : stop ? stopped : why;
            return *rows >= 0;
        },
        [what, path, rows, done = std::move(done)](bool ok, const std::string& note) {
            if(ok) HML_INFO("%s: %lld rows exported to '%s'", what.c_str(), static_cast<long long>(*rows), path.c_str());
            else HML_ERROR("%s: export failed: %s", what.c_str(), note.c_str());
            if(done) done(ok ? *rows : -1);
        });
}

} // namespace hml
