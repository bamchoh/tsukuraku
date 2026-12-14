#include "system_log.hpp"
#include "logdb.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <sqlite3.h>

namespace hml {
namespace {

constexpr size_t  kMaxQueue = 5000;         // rows kept in memory while the database is closed or stalled
constexpr size_t  kMaxMessage = 2000;       // bytes per message
constexpr int64_t kPruneEveryMs = 3600 * 1000;

int64_t now_ms()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

std::tm local_tm(int64_t ms)
{
    std::time_t t = static_cast<std::time_t>(ms / 1000);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return tm;
}

std::string format_time(int64_t ms)
{
    std::tm tm = local_tm(ms);
    char buf[80];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d:%02d.%03d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec, static_cast<int>(ms % 1000));
    return buf;
}

std::string parent_dir(const std::string& path)
{
    size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? "." : path.substr(0, slash);
}

struct Pending {
    int64_t     ts;
    int         level;
    std::string source, message;
};

void sink(LogLevel level, const std::string& msg)
{
    system_log().add(level, msg);
}

} // namespace

const char* log_level_name(LogLevel level)
{
    return level == LogLevel::Info ? "info" : level == LogLevel::Warn ? "warn" : "error";
}

LogLevel log_level_from_name(const std::string& name, LogLevel fallback)
{
    if(iequals(name, "info")) return LogLevel::Info;
    if(iequals(name, "warn") || iequals(name, "warning")) return LogLevel::Warn;
    if(iequals(name, "error")) return LogLevel::Error;
    return fallback;
}

struct SystemLog::Impl {
    // queue (any thread)
    std::mutex         qmu;
    std::deque<Pending> queue;
    bool               capturing = false;
    std::atomic<int>   min_level{ 0 };

    // database (writer thread, flush(), query()); lock order: dbmu, then qmu
    std::mutex    dbmu;
    sqlite3*      db = nullptr;
    sqlite3_stmt* ins = nullptr;
    sqlite3_stmt* upd = nullptr;
    bool          read_only = false;
    bool          write_failed = false;     // reported once, see write_pending()
    SystemLogConfig     cfg;
    std::atomic<bool> opened{ false };
    std::atomic<bool> read_failed{ false };     // said once until the file is replaced
    std::atomic<bool> damaged{ false };         // broken inside: the writer thread sets the file aside
    std::atomic<bool> stopping{ false };
    bool          aside_failed = false;         // the damaged file could not be moved (until the next start)
    // the last row written, to fold repeats into it
    int64_t       last_id = 0;
    int           last_level = -1;
    std::string   last_source, last_message;
    int64_t       last_prune = 0;
    std::atomic<bool> prune_more{ false };      // a prune is not done: the writer goes on with it (#750)

    // writer thread
    std::thread             writer;
    std::mutex              wmu;
    std::condition_variable cv;
    bool                    stop = false;

    bool exec(const char* sql)
    {
        char* err = nullptr;
        if(sqlite3_exec(db, sql, nullptr, nullptr, &err) == SQLITE_OK) return true;
        std::fprintf(stderr, "[hml ERROR] system log: %s (%s)\n", err ? err : "sqlite error", sql);
        sqlite3_free(err);
        return false;
    }

    // dbmu held. The old rows, a part at a time (#750: 2.9 M rows in one DELETE held the first screen 3 s on a PC - it
    // was done in open(); now by the writer thread, which lets go of the database between the parts)
    static constexpr int kPrunePart = 20000;
    void prune()
    {
        last_prune = now_ms();
        prune_more = prune_part();
    }
    bool prune_part()
    {
        bool more = false;
        if(cfg.retention_days > 0) {
            sqlite3_stmt* st = nullptr;
            if(sqlite3_prepare_v2(db, "DELETE FROM log WHERE id IN (SELECT id FROM log WHERE last_ts < ?1 ORDER BY id LIMIT ?2)", -1, &st, nullptr) == SQLITE_OK) {
                sqlite3_bind_int64(st, 1, now_ms() - static_cast<int64_t>(cfg.retention_days) * 86400 * 1000);
                sqlite3_bind_int(st, 2, kPrunePart);
                if(sqlite3_step(st) == SQLITE_DONE) more = more || sqlite3_changes(db) >= kPrunePart;
            }
            sqlite3_finalize(st);
        }
        if(cfg.max_rows > 0) {
            sqlite3_stmt* st = nullptr;
            if(sqlite3_prepare_v2(db, "DELETE FROM log WHERE id IN (SELECT id FROM log WHERE id <= (SELECT id FROM log ORDER BY id DESC LIMIT 1 OFFSET ?1) ORDER BY id LIMIT ?2)",
                                  -1, &st, nullptr) == SQLITE_OK) {
                sqlite3_bind_int(st, 1, cfg.max_rows);
                sqlite3_bind_int(st, 2, kPrunePart);
                if(sqlite3_step(st) == SQLITE_DONE) more = more || sqlite3_changes(db) >= kPrunePart;
            }
            sqlite3_finalize(st);
        }
        return more;
    }

    bool insert(const Pending& p)
    {
        sqlite3_reset(ins);
        sqlite3_bind_int64(ins, 1, p.ts);
        sqlite3_bind_int(ins, 2, p.level);
        sqlite3_bind_text(ins, 3, p.source.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(ins, 4, p.message.c_str(), -1, SQLITE_TRANSIENT);
        if(sqlite3_step(ins) != SQLITE_DONE) return false;
        last_id = sqlite3_last_insert_rowid(db);
        last_level = p.level;
        last_source = p.source;
        last_message = p.message;
        return true;
    }

    bool write(const Pending& p)
    {
        if(last_id && p.level == last_level && p.message == last_message && p.source == last_source) {
            sqlite3_reset(upd);
            sqlite3_bind_int64(upd, 1, p.ts);
            sqlite3_bind_int64(upd, 2, last_id);
            if(sqlite3_step(upd) != SQLITE_DONE) return false;
            if(sqlite3_changes(db) > 0) return true;        // (0: the row was pruned meanwhile)
        }
        return insert(p);
    }

    // Move the queue into the database in one transaction.
    void write_pending(bool by_writer = false)
    {
        std::lock_guard<std::mutex> dl(dbmu);
        if(by_writer && damaged && !aside_failed) restart_damaged();
        if(!db || read_only) return;
        std::deque<Pending> batch;
        {
            std::lock_guard<std::mutex> ql(qmu);
            batch.swap(queue);
        }
        if(!batch.empty()) {
            bool ok = exec("BEGIN");
            for(const Pending& p : batch) ok = ok && write(p);
            ok = exec(ok ? "COMMIT" : "ROLLBACK") && ok;
            // Not HML_ERROR: that would queue a new row and fail again on every flush.
            if(!ok && !write_failed) std::fprintf(stderr, "[hml ERROR] system log: cannot write to '%s': %s\n", cfg.path.c_str(), sqlite3_errmsg(db));
            write_failed = !ok;
            if(!ok) last_id = 0;
            if(const int code = sqlite3_errcode(db) & 0xff; !ok && (code == SQLITE_CORRUPT || code == SQLITE_NOTADB)) damaged = true;
        }
        if(now_ms() - last_prune > kPruneEveryMs) prune();
    }

    // A read that ended in an error is not the end of the log (review 5 FR8). Said once until the file is replaced; a
    // file broken inside is set aside by the writer thread.
    void read_error(sqlite3* from)
    {
        const int code = sqlite3_errcode(from) & 0xff;
        if(!read_failed.exchange(true)) HML_ERROR("system log: '%s' cannot be read: %s", cfg.path.c_str(), sqlite3_errmsg(from));
        if(code == SQLITE_CORRUPT || code == SQLITE_NOTADB) damaged = true;
    }

    // dbmu held. The connection and the table; false with why and SQLite's code.
    bool open_db(std::string& err, int& code)
    {
        std::lock_guard<std::recursive_mutex> files(log_db_file_mutex());
        // A reader opens read-write as well (never creating the file): a WAL database cannot always
        // be opened read-only. Read-only is the fallback for a file we may not write.
        int rc = sqlite3_open_v2(cfg.path.c_str(), &db, read_only ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
        if(rc != SQLITE_OK && read_only) {
            sqlite3_close(db);
            rc = sqlite3_open_v2(cfg.path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr);
        }
        bool ok = rc == SQLITE_OK;
        err = ok ? "" : sqlite3_errmsg(db);
        if(ok) {
            sqlite3_busy_timeout(db, 3000);
            log_db_limit_cache(db);
            if(!read_only) {
                // WAL + synchronous=NORMAL: a commit does not wait for the disk (kind to SD cards),
                // and the file stays consistent after a power cut (the last second may be lost).
                sqlite3_exec(db, "PRAGMA journal_mode=WAL", nullptr, nullptr, nullptr);   // not on every file system: fine
                sqlite3_exec(db, "PRAGMA synchronous=NORMAL", nullptr, nullptr, nullptr);
                ok = exec("CREATE TABLE IF NOT EXISTS log("
                            "id INTEGER PRIMARY KEY AUTOINCREMENT, ts INTEGER NOT NULL, last_ts INTEGER NOT NULL,"
                            "level INTEGER NOT NULL, source TEXT NOT NULL, message TEXT NOT NULL, count INTEGER NOT NULL DEFAULT 1)")
                  && exec("CREATE INDEX IF NOT EXISTS log_ts ON log(ts)")
                  && sqlite3_prepare_v2(db, "INSERT INTO log(ts, last_ts, level, source, message) VALUES(?1, ?1, ?2, ?3, ?4)", -1, &ins, nullptr) == SQLITE_OK
                  && sqlite3_prepare_v2(db, "UPDATE log SET count = count + 1, last_ts = ?1 WHERE id = ?2", -1, &upd, nullptr) == SQLITE_OK;
                if(!ok) err = sqlite3_errmsg(db);
            }
        }
        if(ok) return true;
        code = db ? (sqlite3_errcode(db) & 0xff) : SQLITE_ERROR;
        sqlite3_finalize(ins);
        sqlite3_finalize(upd);
        ins = upd = nullptr;
        sqlite3_close(db);
        db = nullptr;
        return false;
    }

    // dbmu held, the writer thread: a file found broken inside while it is in use is kept under another name and a new
    // one is started (as open() does for a file that is no database at all)
    void restart_damaged()
    {
        damaged = false;
        if(!db || read_only) return;
        sqlite3_finalize(ins);
        sqlite3_finalize(upd);
        ins = upd = nullptr;
        sqlite3_close(db);
        db = nullptr;
        last_id = 0;
        const std::string kept = log_db_set_aside(cfg.path);
        std::string err;
        int code = 0;
        const bool ok = open_db(err, code);
        if(ok) read_failed = kept.empty();          // (not moved: the same file again - not said, not tried a second time)
        else opened = false;
        aside_failed = kept.empty();
        // (after the new file is there: the line is its first row)
        if(!kept.empty()) HML_ERROR("system log: '%s' is damaged: kept as %s, a new one is started", cfg.path.c_str(), kept.c_str());
        else HML_ERROR("system log: '%s' is damaged and could not be set aside (it is open in another program?)", cfg.path.c_str());
        if(!ok) std::fprintf(stderr, "[hml ERROR] system log: cannot open '%s': %s\n", cfg.path.c_str(), err.c_str());
    }

    void close_db()
    {
        if(writer.joinable()) {
            stopping = true;
            {
                std::lock_guard<std::mutex> l(wmu);
                stop = true;
            }
            cv.notify_all();
            writer.join();
            stop = false;
            stopping = false;
        }
        write_pending();
        std::lock_guard<std::mutex> dl(dbmu);
        sqlite3_finalize(ins);
        sqlite3_finalize(upd);
        ins = upd = nullptr;
        if(db) sqlite3_close(db);
        db = nullptr;
        opened = false;
        last_id = 0;
    }

    void stop_capture()
    {
        set_log_sink(nullptr);
        std::lock_guard<std::mutex> l(qmu);
        capturing = false;
        queue.clear();
    }
};

SystemLog::SystemLog() : impl_(std::make_unique<Impl>()) {}
SystemLog::~SystemLog() { close(); }

void SystemLog::attach()
{
    {
        std::lock_guard<std::mutex> l(impl_->qmu);
        impl_->capturing = true;
    }
    set_log_sink(sink);
}

bool SystemLog::open(const SystemLogConfig& cfg, bool read_only)
{
    Impl& m = *impl_;
    m.close_db();
    if((!cfg.enabled && !read_only) || cfg.path.empty()) {
        m.stop_capture();
        return false;
    }

    std::unique_lock<std::mutex> dl(m.dbmu);
    m.cfg = cfg;
    m.read_only = read_only;
    m.write_failed = false;
    m.min_level = static_cast<int>(cfg.level);
    std::error_code ec;
    if(!read_only) {
        std::filesystem::create_directories(std::filesystem::u8path(parent_dir(cfg.path)), ec);
        log_export_leftovers(parent_dir(cfg.path));
    }

    std::string err;
    int code = 0;
    if(!m.open_db(err, code)) {
        dl.unlock();
        m.stop_capture();
        HML_ERROR("system log: cannot open '%s': %s", cfg.path.c_str(), err.c_str());
        // A damaged file stopped the system log for good (review 3 FR1): set aside, kept for a look, and a new one is
        // started, once - as the other logs do (LogDb).
        static thread_local bool retrying = false;
        if(!read_only && !retrying && (code == SQLITE_NOTADB || code == SQLITE_CORRUPT)) {
            const std::string kept = log_db_set_aside(cfg.path);
            if(!kept.empty()) {
                HML_ERROR("system log: '%s' is damaged: kept as %s, a new one is started", cfg.path.c_str(), kept.c_str());
                retrying = true;
                const bool again = open(cfg, read_only);
                retrying = false;
                return again;
            }
        }
        return false;
    }
    m.opened = true;
    if(read_only) return true;

    m.last_prune = 0;                                     // (the writer prunes first: not before the first screen - #750)
    dl.unlock();
    attach();
    m.read_failed = false;
    m.damaged = false;
    m.aside_failed = false;
    m.writer = std::thread([&m] {
        // a look at whether the file is sound inside (a header that is fine says nothing about the pages after it):
        // here, beside the HMI - on a large file it takes a while
        if(const std::string bad = log_db_check(m.cfg.path, &m.stopping); !bad.empty() && !m.stopping) {
            HML_ERROR("system log: '%s' is damaged inside: %s", m.cfg.path.c_str(), bad.c_str());
            m.damaged = true;
        }
        std::unique_lock<std::mutex> l(m.wmu);
        while(!m.stop) {
            l.unlock();
            m.write_pending(true);
            while(m.prune_more && !m.stopping) {
                std::lock_guard<std::mutex> dl(m.dbmu);
                if(!m.db) break;
                m.prune_more = m.prune_part();
            }
            l.lock();
            m.cv.wait_for(l, std::chrono::seconds(1), [&m] { return m.stop; });
        }
    });
    HML_INFO("system log: recording to '%s' (level %s, keep %d days / %d rows)", cfg.path.c_str(), log_level_name(cfg.level), cfg.retention_days, cfg.max_rows);
    return true;
}

void SystemLog::close()
{
    impl_->close_db();
    impl_->stop_capture();
}

bool SystemLog::is_open() const { return impl_->opened; }
const std::string& SystemLog::path() const { return impl_->cfg.path; }

std::string SystemLog::source_of(const std::string& msg)
{
    auto starts = [&msg](const char* p) { return msg.rfind(p, 0) == 0; };
    if(starts("script") || starts("[script]")) return "script";
    for(const char* p : { "modbus", "opcua", "sim:", "driver" }) if(starts(p)) return "driver";
    return "system";
}

void SystemLog::add(LogLevel level, const std::string& message)
{
    add(level, source_of(message), message);
}

void SystemLog::add(LogLevel level, const std::string& source, const std::string& message)
{
    Impl& m = *impl_;
    if(static_cast<int>(level) < m.min_level) return;
    int64_t ts = now_ms();
    std::lock_guard<std::mutex> l(m.qmu);
    if(!m.capturing) return;
    m.queue.push_back({ ts, static_cast<int>(level), source, message.size() > kMaxMessage ? message.substr(0, kMaxMessage) : message });
    if(m.queue.size() > kMaxQueue) m.queue.pop_front();
}

void SystemLog::flush()
{
    impl_->write_pending();
}

std::vector<SystemLogEntry> SystemLog::query(const SystemLogQuery& q)
{
    Impl& m = *impl_;
    flush();
    std::vector<SystemLogEntry> out;
    std::lock_guard<std::mutex> dl(m.dbmu);
    if(!m.db) return out;
    std::string sql = "SELECT id, ts, last_ts, level, source, message, count FROM log WHERE level >= ?1"
                      " AND (?2 = '' OR source = ?2) AND (?3 = '' OR instr(message, ?3) > 0)"
                      " AND (?4 = 0 OR last_ts >= ?4) AND (?5 = 0 OR ts <= ?5)";
    sql += q.newest_first ? " ORDER BY id DESC" : " ORDER BY id ASC";
    sql += " LIMIT ?6 OFFSET ?7";
    sqlite3_stmt* st = nullptr;
    if(sqlite3_prepare_v2(m.db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) {
        HML_ERROR("system log: query failed: %s", sqlite3_errmsg(m.db));
        sqlite3_finalize(st);
        return out;
    }
    sqlite3_bind_int(st, 1, static_cast<int>(q.min_level));
    sqlite3_bind_text(st, 2, q.source.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, q.text.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 4, q.since_ms);
    sqlite3_bind_int64(st, 5, q.until_ms);
    sqlite3_bind_int(st, 6, q.limit > 0 ? q.limit : -1);
    sqlite3_bind_int(st, 7, q.offset > 0 ? q.offset : 0);
    auto text = [st](int col) { const unsigned char* s = sqlite3_column_text(st, col); return std::string(s ? reinterpret_cast<const char*>(s) : ""); };
    int rc;
    while((rc = sqlite3_step(st)) == SQLITE_ROW) {
        SystemLogEntry e;
        e.id = sqlite3_column_int64(st, 0);
        e.ts_ms = sqlite3_column_int64(st, 1);
        e.last_ts_ms = sqlite3_column_int64(st, 2);
        int lv = sqlite3_column_int(st, 3);
        e.level = lv <= 0 ? LogLevel::Info : lv == 1 ? LogLevel::Warn : LogLevel::Error;
        e.source = text(4);
        e.message = text(5);
        e.count = sqlite3_column_int(st, 6);
        out.push_back(std::move(e));
    }
    // (a read that failed is not the end of the log: review 5 FR8)
    if(rc != SQLITE_DONE) m.read_error(m.db);
    sqlite3_finalize(st);
    return out;
}

int64_t SystemLog::count(const SystemLogQuery& q)
{
    Impl& m = *impl_;
    flush();
    std::lock_guard<std::mutex> dl(m.dbmu);
    if(!m.db) return 0;
    const char* sql = "SELECT COUNT(*) FROM log WHERE level >= ?1 AND (?2 = '' OR source = ?2) AND (?3 = '' OR instr(message, ?3) > 0)"
                      " AND (?4 = 0 OR last_ts >= ?4) AND (?5 = 0 OR ts <= ?5)";
    sqlite3_stmt* st = nullptr;
    if(sqlite3_prepare_v2(m.db, sql, -1, &st, nullptr) != SQLITE_OK) {
        HML_ERROR("system log: query failed: %s", sqlite3_errmsg(m.db));
        sqlite3_finalize(st);
        return 0;
    }
    sqlite3_bind_int(st, 1, static_cast<int>(q.min_level));
    sqlite3_bind_text(st, 2, q.source.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, q.text.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 4, q.since_ms);
    sqlite3_bind_int64(st, 5, q.until_ms);
    const int64_t n = sqlite3_step(st) == SQLITE_ROW ? sqlite3_column_int64(st, 0) : 0;
    sqlite3_finalize(st);
    return n;
}

namespace {
std::string query_sql(const SystemLogQuery& q)
{
    return std::string("SELECT id, ts, last_ts, level, source, message, count FROM log WHERE level >= ?1"
                       " AND (?2 = '' OR source = ?2) AND (?3 = '' OR instr(message, ?3) > 0)"
                       " AND (?4 = 0 OR last_ts >= ?4) AND (?5 = 0 OR ts <= ?5)")
           + (q.newest_first ? " ORDER BY id DESC" : " ORDER BY id ASC") + " LIMIT ?6 OFFSET ?7";
}

void bind_query(sqlite3_stmt* st, const SystemLogQuery& q)
{
    sqlite3_bind_int(st, 1, static_cast<int>(q.min_level));
    sqlite3_bind_text(st, 2, q.source.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, q.text.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 4, q.since_ms);
    sqlite3_bind_int64(st, 5, q.until_ms);
    sqlite3_bind_int(st, 6, q.limit > 0 ? q.limit : -1);
    sqlite3_bind_int(st, 7, q.offset > 0 ? q.offset : 0);
}
} // namespace

LogExport SystemLog::export_job(const std::string& csv_path, const SystemLogQuery& q)
{
    return [this, csv_path, q](const std::atomic<bool>* stop, std::string* err) -> int64_t {
        Impl& m = *impl_;
        auto fail = [err](const std::string& why) { if(err) *err = why; return -1; };
        if(!is_open()) return fail("system_log is not enabled");
        flush();
        // (the file is damaged and about to be moved away: no new connection to it - logdb.hpp)
        if(m.damaged || log_db_aside_pending(m.cfg.path)) return fail("the log file is damaged and is being replaced by a new one: try again");
        // a connection of its own: the rows one by one inside one read transaction, while the log goes on being written
        sqlite3* db = nullptr;
        {
            std::lock_guard<std::recursive_mutex> files(log_db_file_mutex());
            if(sqlite3_open_v2(m.cfg.path.c_str(), &db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
                sqlite3_close(db);
                db = nullptr;
                if(sqlite3_open_v2(m.cfg.path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
                    const std::string why = db ? sqlite3_errmsg(db) : "out of memory";
                    sqlite3_close(db);
                    return fail(why);
                }
            }
            sqlite3_busy_timeout(db, 3000);
            log_db_limit_cache(db);
            sqlite3_exec(db, "SELECT COUNT(*) FROM sqlite_master", nullptr, nullptr, nullptr);
        }
        // (a stop ends one long step too)
        if(stop) sqlite3_progress_handler(db, 1000, [](void* p) { return static_cast<const std::atomic<bool>*>(p)->load() ? 1 : 0; }, const_cast<std::atomic<bool>*>(stop));
        CsvFile f(csv_path);
        if(!f.ok()) { sqlite3_close(db); return fail("cannot write '" + csv_path + "'"); }
        f.text("time,level,source,message,count,last_time,utc_offset\r\n");
        int64_t rows = 0;
        std::string why;
        sqlite3_stmt* st = nullptr;
        bool ok = sqlite3_prepare_v2(db, query_sql(q).c_str(), -1, &st, nullptr) == SQLITE_OK;
        if(!ok) {
            why = sqlite3_errmsg(db);
            // (a database written by nobody yet has no table: that is an empty log, not an error)
            if((sqlite3_errcode(db) & 0xff) == SQLITE_ERROR && why.find("no such table") != std::string::npos) ok = true;
            else m.read_error(db);
        }
        else {
            bind_query(st, q);
            auto text = [st](int col) { const unsigned char* s = sqlite3_column_text(st, col); return std::string(s ? reinterpret_cast<const char*>(s) : ""); };
            int rc;
            while((rc = sqlite3_step(st)) == SQLITE_ROW) {
                if((stop && *stop) || !f.ok()) break;
                const int lv = sqlite3_column_int(st, 3), count = sqlite3_column_int(st, 6);
                f.text(format_time(sqlite3_column_int64(st, 1)) + ',' + log_level_name(lv <= 0 ? LogLevel::Info : lv == 1 ? LogLevel::Warn : LogLevel::Error) + ','
                       + csv_field(text(4)) + ',' + csv_field(text(5)) + ',' + std::to_string(count) + ','
                       + (count > 1 ? format_time(sqlite3_column_int64(st, 2)) : std::string()) + ','
                       + LogDb::utc_offset(sqlite3_column_int64(st, 1)) + "\r\n");
                rows++;
            }
            if(rc != SQLITE_ROW && rc != SQLITE_DONE && !(stop && *stop)) { why = sqlite3_errmsg(db); m.read_error(db); ok = false; }
        }
        sqlite3_finalize(st);
        sqlite3_close(db);
        if(stop && *stop) return fail("stopped");
        if(!ok) return fail(why);
        if(!f.finish()) return fail("cannot write '" + csv_path + "'");
        return rows;
    };
}

int64_t SystemLog::export_csv(const std::string& csv_path, const SystemLogQuery& q)
{
    if(!is_open()) { HML_ERROR("system log: export to '%s' failed: system_log is not enabled", csv_path.c_str()); return -1; }
    std::string why;
    const int64_t n = export_job(csv_path, q)(nullptr, &why);
    if(n < 0) HML_ERROR("system log: export to '%s' failed: %s", csv_path.c_str(), why.c_str());
    return n;
}

std::string SystemLog::default_export_path() const
{
    std::tm tm = local_tm(now_ms());
    char buf[80];
    std::snprintf(buf, sizeof buf, "system-log-%04d%02d%02d-%02d%02d%02d.csv", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return parent_dir(impl_->cfg.path) + "/" + buf;
}

SystemLog& system_log()
{
    static SystemLog instance;
    return instance;
}

} // namespace hml
