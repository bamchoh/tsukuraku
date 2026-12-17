#include "logdb.hpp"
#include <set>
#include "project_archive.hpp"
#include <algorithm>
#include "util.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <map>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <sqlite3.h>

namespace hml {
namespace {

constexpr size_t  kMaxQueue = 20000;        // rows kept in memory while the disk is stalled

// the logs that cannot be written now (LogDb::write_problem): the writer threads note it, the UI reads it
std::mutex g_problem_mu;
std::map<const void*, std::pair<std::string, std::string>> g_problems;   // (the file, why)
std::atomic<bool> g_problem_changed{ false };
void note_problem(const void* who, const std::string& file, const std::string& why)
{
    std::lock_guard<std::mutex> l(g_problem_mu);
    if(file.empty()) g_problems.erase(who); else g_problems[who] = { file, why };
    g_problem_changed = true;
}
constexpr int64_t kPruneEveryMs = 3600 * 1000;
constexpr int64_t kSizeCheckEveryMs = 60 * 1000;     // a big log can grow by many MB a minute
// Several logs can share a file (the tables of the data log). When one of them sets the file aside as damaged, the
// others open the new one too (they went on writing into the file that was put away); and the file is looked at
// for damage once after a start, not once by each of them.
std::mutex g_files_mu;
std::map<std::string, uint64_t> g_aside;                         // file -> how often it was set aside
std::map<std::string, int> g_open;                               // file -> how many logs have it open (for writing)
std::map<std::string, bool> g_checked;                           // file -> a check of it was begun since the first of them opened it
void file_opened(const std::string& path)
{
    std::lock_guard<std::mutex> l(g_files_mu);
    g_open[path]++;
}
void file_closed(const std::string& path)
{
    std::lock_guard<std::mutex> l(g_files_mu);
    if(--g_open[path] <= 0) { g_open.erase(path); g_checked.erase(path); }
}
uint64_t aside_count(const std::string& path)
{
    std::lock_guard<std::mutex> l(g_files_mu);
    auto it = g_aside.find(path);
    return it == g_aside.end() ? 0 : it->second;
}
uint64_t aside_note(const std::string& path)
{
    std::lock_guard<std::mutex> l(g_files_mu);
    return ++g_aside[path];
}
std::map<std::string, bool> g_aside_wanted;                      // file -> one of its logs waits for the others to let go of it
void aside_want(const std::string& path, bool on)
{
    std::lock_guard<std::mutex> l(g_files_mu);
    if(on) g_aside_wanted[path] = true; else g_aside_wanted.erase(path);
}
bool aside_wanted(const std::string& path)
{
    std::lock_guard<std::mutex> l(g_files_mu);
    return g_aside_wanted.count(path) > 0;
}
thread_local const std::atomic<bool>* t_query_stop = nullptr;    // (LogDbStop)
int stop_progress(void* p) { return static_cast<const std::atomic<bool>*>(p)->load() ? 1 : 0; }
std::set<std::string> g_cleaned_dirs;                             // (log_export_leftovers: once for a folder)
bool claim_check(const std::string& path)
{
    std::lock_guard<std::mutex> l(g_files_mu);
    if(g_checked[path]) return false;
    return g_checked[path] = true;
}
// a table up to this size is trimmed in open(), before the first screen (a few ms); a larger one by the writer thread
constexpr int64_t kTrimAtOpenRows = 50000;
constexpr int64_t kTrimAtOpenBytes = 64LL * 1024 * 1024;

std::string parent_dir(const std::string& path)
{
    size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? "." : path.substr(0, slash);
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

void bind_cell(sqlite3_stmt* st, int idx, const LogCell& c)
{
    switch(c.type) {
        case LogCell::Int:  sqlite3_bind_int64(st, idx, c.i); break;
        case LogCell::Real: sqlite3_bind_double(st, idx, c.d); break;
        case LogCell::Text: sqlite3_bind_text(st, idx, c.s.c_str(), -1, SQLITE_TRANSIENT); break;
        default:            sqlite3_bind_null(st, idx); break;
    }
}

} // namespace

std::string LogCell::str() const
{
    switch(type) {
        case Int:  return std::to_string(i);
        case Real: return number_text(d);
        case Text: return s;
        default:   return std::string();
    }
}

int log_max_rows(const json& section, int dflt, std::string* problem)
{
    const int n = static_cast<int>(std::clamp(jnum(section, "max_rows", dflt), -1.0, 2000000000.0));
    if(n <= 0) return 0;
    if(n >= kMinLogRows || !section.is_object() || !section.contains("max_rows")) return n;   // (what the project wrote, not a default)
    if(problem) *problem = "max_rows " + std::to_string(n) + ": a log keeps at least " + std::to_string(kMinLogRows) + " rows (0 = no limit) - " + std::to_string(kMinLogRows) + " are kept";
    return kMinLogRows;
}

LogDbConfig parse_log_config(const json* section, const std::string& base_dir, const std::string& default_path, int default_max_rows)
{
    LogDbConfig c;
    c.max_rows = default_max_rows;
    if(!section || !section->is_object()) return c;
    c.enabled = jbool(*section, "enabled", true);
    std::string rel = jstr(*section, "path", default_path);
    // A database file of the project (README: relative to project.json). Anywhere else - an absolute path, "..", a file
    // that is not a .db - a project could create files where the runtime may write, or have one it cannot read as a
    // database set aside as damaged (the program itself, project.json ...).
    const bool db = rel.size() > 3 && rel.compare(rel.size() - 3, 3, ".db") == 0;
    if(!db || !project_rel_path(rel)) {
        HML_WARN("log path '%s': only a .db file inside the project folder - '%s' is used", rel.c_str(), default_path.c_str());
        rel = default_path;
    }
    c.path = base_dir.empty() ? rel : base_dir + "/" + rel;
    c.retention_days = static_cast<int>(jnum(*section, "retention_days", 30));
    std::string few;
    c.max_rows = log_max_rows(*section, default_max_rows, &few);
    if(!few.empty()) HML_WARN("log '%s': %s", rel.c_str(), few.c_str());
    c.max_size_mb = static_cast<int>(jnum(*section, "max_size_mb", 1000));
    c.commit_s = static_cast<int>(std::clamp(jnum(*section, "commit_s", 5), 1.0, 60.0));
    if(c.retention_days < 0) c.retention_days = 0;
    if(c.max_rows < 0) c.max_rows = 0;
    if(c.max_size_mb < 0) c.max_size_mb = 0;
    return c;
}

// ---------------------------------------------------------------- a file that is damaged inside

std::recursive_mutex& log_db_file_mutex()
{
    static std::recursive_mutex mu;
    return mu;
}

std::string log_db_set_aside(const std::string& path)
{
    std::lock_guard<std::recursive_mutex> files(log_db_file_mutex());
    std::time_t now = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&now));
    const std::string kept = path + ".damaged-" + stamp;
    std::error_code ec;
    for(const char* ext : { "", "-wal", "-shm" }) {
        const auto from = std::filesystem::u8path(path + ext);
        if(!std::filesystem::exists(from, ec)) continue;
        std::filesystem::rename(from, std::filesystem::u8path(kept + ext), ec);
        if(ec && !*ext) return std::string();           // (the database itself: still open somewhere - Windows moves no open file)
    }
    return kept;
}

bool log_db_aside_pending(const std::string& path) { return aside_wanted(path); }
void log_db_aside_pending(const std::string& path, bool on) { aside_want(path, on); }

LogDbStop::LogDbStop(const std::atomic<bool>* stop) : was_(t_query_stop) { t_query_stop = stop; }
LogDbStop::~LogDbStop() { t_query_stop = was_; }

bool log_export_leftover_name(const std::string& n)
{
    // "<what>-YYYYMMDD-HHMMSS.csv.part"
    static const char tail[] = "-dddddddd-dddddd.csv.part";
    const size_t len = sizeof tail - 1;
    if(n.size() <= len) return false;
    const std::string end = n.substr(n.size() - len);
    for(size_t i = 0; i < len; i++)
        if(tail[i] == 'd' ? !(end[i] >= '0' && end[i] <= '9') : end[i] != tail[i]) return false;
    const std::string what = n.substr(0, n.size() - len);
    for(const char* ours : { "alarm-log", "alarm-summary", "operation-log", "system-log" }) if(what == ours) return true;
    return what.rfind("data-", 0) == 0 && what.size() > 5;
}

size_t log_export_leftovers(const std::string& dir)
{
    {
        std::lock_guard<std::mutex> l(g_files_mu);
        if(!g_cleaned_dirs.insert(dir).second) return 0;
    }
    size_t n = 0;
    std::error_code ec;
    for(const auto& e : std::filesystem::directory_iterator(std::filesystem::u8path(dir), ec)) {
        std::error_code fec;
        if(!e.is_regular_file(fec) || !log_export_leftover_name(e.path().filename().u8string())) continue;
        if(std::filesystem::remove(e.path(), fec)) n++;
    }
    if(n) HML_INFO("%zu export file(s) that were not finished when the runtime stopped the last time (*.csv.part in '%s') are removed", n, dir.c_str());
    return n;
}

std::string log_db_check(const std::string& path, const std::atomic<bool>* stop)
{
    sqlite3* db = nullptr;
    {
        std::lock_guard<std::recursive_mutex> files(log_db_file_mutex());
        // (as a reader of the log: read-write without creating the file - a WAL database cannot always be opened read-only)
        if(sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
            sqlite3_close(db);
            db = nullptr;
            if(sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) { sqlite3_close(db); return std::string(); }
        }
        sqlite3_busy_timeout(db, 3000);
        sqlite3_exec(db, "SELECT COUNT(*) FROM sqlite_master", nullptr, nullptr, nullptr);
    }
    if(stop) sqlite3_progress_handler(db, 1000, stop_progress, const_cast<std::atomic<bool>*>(stop));
    std::string bad;
    sqlite3_stmt* st = nullptr;
    int rc = sqlite3_prepare_v2(db, "PRAGMA quick_check(1)", -1, &st, nullptr);
    if(rc == SQLITE_OK) {
        rc = sqlite3_step(st);
        if(rc == SQLITE_ROW) {
            const unsigned char* t = sqlite3_column_text(st, 0);
            const std::string said = t ? reinterpret_cast<const char*>(t) : "";
            if(said != "ok") bad = said.empty() ? "quick_check failed" : said;
        }
    }
    // (the check itself cannot read the file: that is the damage. Busy, interrupted, out of memory ... say nothing about it)
    if(const int code = rc & 0xff; bad.empty() && (code == SQLITE_CORRUPT || code == SQLITE_NOTADB)) bad = sqlite3_errmsg(db);
    sqlite3_finalize(st);
    sqlite3_close(db);
    if(bad.size() > 200) bad = bad.substr(0, 200) + "...";
    return bad;
}

// ---------------------------------------------------------------- LogDb

struct LogDb::Impl {
    std::string label, table, index_columns;
    std::vector<Column> columns;

    std::mutex qmu;
    std::deque<std::pair<int64_t, LogRow>> queue;

    std::mutex    dbmu;                 // lock order: dbmu, then qmu
    std::atomic<int> waiters{ 0 };      // threads that wait for dbmu: the trimming lets them in between its rounds
    sqlite3*      db = nullptr;
    sqlite3_stmt* ins = nullptr;
    bool          ro = false;
    bool          wal = false;          // (else a reader stops the writer: scan())
    bool          write_failed = false;
    LogDbConfig   cfg;
    std::atomic<bool> opened{ false };
    std::atomic<bool> read_failed{ false };     // said once until a read works again
    std::atomic<bool> damaged{ false };         // broken inside: the writer thread sets the file aside and starts a new one
    std::atomic<bool> stopping{ false };        // close(): a long job of the writer thread ends at its next round
    std::atomic<bool> maintained{ true };       // what the writer thread does after open() is done
    std::atomic<int>  scans{ 0 };
    int64_t       last_prune = 0;
    int64_t       last_size_check = 0;
    int64_t       last_write = 0;
    uint64_t      aside_seen = 0;       // aside_count() of the file when it was opened
    bool          counted = false;      // file_opened() was called

    std::thread             writer;
    std::mutex              wmu;
    std::condition_variable cv;
    bool                    stop = false;

    // dbmu, saying that somebody waits for it
    struct Lock {
        std::unique_lock<std::mutex> l;
        explicit Lock(Impl& m) { m.waiters++; l = std::unique_lock<std::mutex>(m.dbmu); m.waiters--; }
    };

    bool exec(const std::string& sql)
    {
        char* err = nullptr;
        if(sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &err) == SQLITE_OK) return true;
        HML_ERROR("%s: %s (%s)", label.c_str(), err ? err : "sqlite error", sql.c_str());
        sqlite3_free(err);
        return false;
    }

    // A read that ended in an error is not the end of the rows (review 5 FR8: an export of a file damaged inside said
    // "0 rows exported"). Said once until a read works again; a file that is broken is set aside by the writer thread.
    void read_error(sqlite3* from, const char* what)
    {
        const int code = sqlite3_errcode(from) & 0xff;
        if(!read_failed.exchange(true)) HML_ERROR("%s: '%s' cannot be read (%s): %s", label.c_str(), cfg.path.c_str(), what, sqlite3_errmsg(from));
        if(code == SQLITE_CORRUPT || code == SQLITE_NOTADB) damaged = true;
    }

    // a table made by an older version: add the columns it does not have (they read as NULL)
    bool add_missing_columns()
    {
        std::vector<std::string> have;
        sqlite3_stmt* st = nullptr;
        if(sqlite3_prepare_v2(db, ("PRAGMA table_info(" + table + ")").c_str(), -1, &st, nullptr) != SQLITE_OK) { sqlite3_finalize(st); return false; }
        while(sqlite3_step(st) == SQLITE_ROW) {
            const unsigned char* n = sqlite3_column_text(st, 1);
            have.emplace_back(n ? reinterpret_cast<const char*>(n) : "");
        }
        sqlite3_finalize(st);
        for(const Column& c : columns) {
            if(std::find(have.begin(), have.end(), c.name) != have.end()) continue;
            // (NOT NULL needs a default for the rows that are there already)
            std::string type = c.type;
            if(type.find("NOT NULL") != std::string::npos) type += c.type.find("TEXT") != std::string::npos ? " DEFAULT ''" : " DEFAULT 0";
            if(!exec("ALTER TABLE " + table + " ADD COLUMN " + c.name + " " + type)) return false;
            HML_INFO("%s: column '%s' added to '%s'", label.c_str(), c.name.c_str(), cfg.path.c_str());
        }
        return true;
    }

    // the first column of the first row as a number (dflt: no row, NULL, an error)
    int64_t one(const std::string& sql, const LogRow& binds = {}, int64_t dflt = 0)
    {
        int64_t v = dflt;
        sqlite3_stmt* st = nullptr;
        if(sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
            for(size_t i = 0; i < binds.size(); i++) bind_cell(st, static_cast<int>(i) + 1, binds[i]);
            if(sqlite3_step(st) == SQLITE_ROW && sqlite3_column_type(st, 0) != SQLITE_NULL) v = sqlite3_column_int64(st, 0);
        }
        sqlite3_finalize(st);
        return v;
    }
    int64_t pragma(const char* name) { return one(std::string("PRAGMA ") + name); }

    // Bytes the data occupies. Pages freed by a delete are reused before the file grows, so
    // this (not the file size, which never shrinks) is what has to stay below the limit.
    int64_t used_bytes() { return (pragma("page_count") - pragma("freelist_count")) * pragma("page_size"); }

    // the values of the column each of which keeps rows of its own (the groups of the data log)
    std::vector<std::string> row_owners()
    {
        std::vector<std::string> values;
        if(cfg.rows_per.empty()) return values;
        sqlite3_stmt* st = nullptr;
        if(sqlite3_prepare_v2(db, ("SELECT DISTINCT " + cfg.rows_per + " FROM " + table).c_str(), -1, &st, nullptr) == SQLITE_OK)
            while(sqlite3_step(st) == SQLITE_ROW) { const unsigned char* t = sqlite3_column_text(st, 0); values.emplace_back(t ? reinterpret_cast<const char*>(t) : ""); }
        sqlite3_finalize(st);
        return values;
    }

    // ---- trimming. Old rows went in one DELETE, with the database held all the while: 11 million rows to remove kept
    // the HMI from starting for 37 s (review 5 P7), and every hour and every minute the writer thread did the same while
    // a screen waited for its rows. They go a few thousand at a time now; between two rounds the writer thread (`l`
    // given) lets go of the database for who waits for it and writes what was queued.
    static constexpr int kChunk = 2000;

    bool breathe(std::unique_lock<std::mutex>& l)
    {
        if(LogDb::now_ms() - last_write >= static_cast<int64_t>(std::max(1, cfg.commit_s)) * 1000) write_queue();
        l.unlock();
        while(waiters > 0 && !stopping) std::this_thread::yield();
        l.lock();
        return db && !stopping;
    }

    // removes the rows that "<which>" names (SQL after WHERE, values in binds); false: it was stopped on the way
    bool remove(const std::string& which, const LogRow& binds, std::unique_lock<std::mutex>* l, int64_t* removed = nullptr)
    {
        const std::string sql = "DELETE FROM " + table + " WHERE id IN (SELECT id FROM " + table + " WHERE " + which + " LIMIT " + std::to_string(kChunk) + ")";
        for(;;) {
            sqlite3_stmt* st = nullptr;
            int n = 0;
            if(sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
                for(size_t i = 0; i < binds.size(); i++) bind_cell(st, static_cast<int>(i) + 1, binds[i]);
                if(sqlite3_step(st) == SQLITE_DONE) n = sqlite3_changes(db);
                else read_error(db, "removing old rows");
            }
            sqlite3_finalize(st);
            if(removed) *removed += n;
            if(n < kChunk) return true;
            if(l && !breathe(*l)) return false;
        }
    }

    // max_size_mb: drop the oldest tenth of the rows until the data fits again.
    void limit_size(std::unique_lock<std::mutex>* l)
    {
        last_size_check = LogDb::now_ms();
        if(cfg.max_size_mb <= 0) return;
        const int64_t limit = static_cast<int64_t>(cfg.max_size_mb) * 1024 * 1024;
        int64_t before = used_bytes(), used = before;
        // (with rows_per - the data log - each group gives up its oldest tenth: one busy group took the whole history of
        // a quiet one, as max_rows did before 0.3.0)
        const std::vector<std::string> groups = row_owners();
        for(int round = 0; round < 60 && used > limit; round++) {
            int64_t removed = 0;
            bool go_on = true;
            if(groups.empty()) {
                const int64_t cut = one("SELECT MIN(id) + (MAX(id) - MIN(id)) / 10 FROM " + table, {}, -1);
                if(cut < 0) break;
                go_on = remove("id <= ?1", { cut }, l, &removed);
            }
            else {
                // the group with the most rows gives up its oldest tenth (a tenth of every group each round wore a small
                // group away while a big one still filled the file)
                std::string g;
                int64_t most = -1;
                for(const std::string& o : groups)
                    if(const int64_t n = one("SELECT COUNT(*) FROM " + table + " WHERE " + cfg.rows_per + " = ?1", { o }); n > most) { most = n; g = o; }
                const int64_t cut = one("SELECT MIN(id) + (MAX(id) - MIN(id)) / 10 FROM " + table + " WHERE " + cfg.rows_per + " = ?1", { g }, -1);
                if(cut < 0) break;
                go_on = remove(cfg.rows_per + " = ?1 AND id <= ?2", { g, cut }, l, &removed);
            }
            if(!go_on || removed == 0) break;
            used = used_bytes();
        }
        if(used < before) HML_INFO("%s: larger than %d MB, the oldest rows were removed (%.1f MB -> %.1f MB)", label.c_str(), cfg.max_size_mb,
                                   before / 1048576.0, used / 1048576.0);
    }

    void prune(std::unique_lock<std::mutex>* l)
    {
        last_prune = LogDb::now_ms();
        if(cfg.retention_days > 0 && !remove("ts < ?1", { last_prune - static_cast<int64_t>(cfg.retention_days) * 86400 * 1000 }, l)) return;
        if(cfg.max_rows > 0 && !cfg.rows_per.empty()) {
            // each value of the column (each data log group) keeps its own newest max_rows
            // (finding the row to cut at sorts the whole group in a temporary file - on a Raspberry Pi 1.2 s and 13 MB at
            // every start and every hour, also when nothing was to go: only for a group that has more rows than it keeps)
            for(const std::string& v : row_owners()) {
                if(one("SELECT COUNT(*) FROM " + table + " WHERE " + cfg.rows_per + " = ?1", { v }) <= cfg.max_rows) continue;
                const int64_t cut = one("SELECT id FROM " + table + " WHERE " + cfg.rows_per + " = ?1 ORDER BY id DESC LIMIT 1 OFFSET ?2", { v, cfg.max_rows }, -1);
                if(cut >= 0 && !remove(cfg.rows_per + " = ?1 AND id <= ?2", { v, cut }, l)) return;
            }
        }
        else if(cfg.max_rows > 0) {
            const int64_t cut = one("SELECT id FROM " + table + " ORDER BY id DESC LIMIT 1 OFFSET ?1", { cfg.max_rows }, -1);
            if(cut >= 0 && !remove("id <= ?1", { cut }, l)) return;
        }
        limit_size(l);
    }

    // ---- the file

    // dbmu held. The connection, the table and its indexes; false with why and SQLite's code.
    bool open_db(std::string& err, int& code)
    {
        std::lock_guard<std::recursive_mutex> files(log_db_file_mutex());
        // (a reader opens read-write too, without creating the file: see system_log.cpp)
        int rc = sqlite3_open_v2(cfg.path.c_str(), &db, ro ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
        if(rc != SQLITE_OK && ro) {
            sqlite3_close(db);
            rc = sqlite3_open_v2(cfg.path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr);
        }
        bool ok = rc == SQLITE_OK;
        err = ok ? "" : sqlite3_errmsg(db);
        if(ok) log_db_limit_cache(db);
        if(ok && !ro) {
            sqlite3_busy_timeout(db, 3000);
            sqlite3_exec(db, "PRAGMA journal_mode=WAL", nullptr, nullptr, nullptr);
            sqlite3_exec(db, "PRAGMA synchronous=NORMAL", nullptr, nullptr, nullptr);
            std::string create = "CREATE TABLE IF NOT EXISTS " + table + "(id INTEGER PRIMARY KEY AUTOINCREMENT, ts INTEGER NOT NULL";
            std::string insert = "INSERT INTO " + table + "(ts", marks = "?1";
            for(size_t i = 0; i < columns.size(); i++) {
                create += ", " + columns[i].name + " " + columns[i].type;
                insert += ", " + columns[i].name;
                marks += ", ?" + std::to_string(i + 2);
            }
            insert += ") VALUES(" + marks + ")";
            ok = exec(create + ")") && add_missing_columns()
              && exec("CREATE INDEX IF NOT EXISTS " + table + "_ts ON " + table + "(ts)")
              && (index_columns.empty() || exec("CREATE INDEX IF NOT EXISTS " + table + "_key ON " + table + "(" + index_columns + ")"))
              && sqlite3_prepare_v2(db, insert.c_str(), -1, &ins, nullptr) == SQLITE_OK;
            if(!ok) err = sqlite3_errmsg(db);
        }
        else if(ok) { sqlite3_busy_timeout(db, 3000); sqlite3_exec(db, "SELECT COUNT(*) FROM sqlite_master", nullptr, nullptr, nullptr); }
        if(ok) {
            wal = false;
            sqlite3_stmt* st = nullptr;
            if(sqlite3_prepare_v2(db, "PRAGMA journal_mode", -1, &st, nullptr) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW) {
                const unsigned char* t = sqlite3_column_text(st, 0);
                wal = t && std::string(reinterpret_cast<const char*>(t)) == "wal";
            }
            sqlite3_finalize(st);
            return true;
        }
        code = db ? (sqlite3_errcode(db) & 0xff) : SQLITE_ERROR;
        sqlite3_finalize(ins);
        ins = nullptr;
        sqlite3_close(db);
        db = nullptr;
        return false;
    }

    // ---- a file found broken while it is in use (the check after open(), a read or a write that SQLite refused as
    // corrupt): it is kept under another name and a new one is started, as open() does for a file that is no database
    // at all. What waits in the queue goes into the new file.
    //
    // Several logs can have the file open (the tables of the data log), and Windows moves no file that is open: the
    // one that found the damage lets go of the file and says so (aside_wanted); the others let go of it at their next
    // look; then the file is moved, and each opens the new one (aside_count). Until then the rows wait in the queue.
    bool waiting_aside = false;         // this log is the one that moves the file, when the others have let go
    std::atomic<bool> aside_soon{ false };      // (the same, for the writer thread's wait)

    void let_go()
    {
        sqlite3_finalize(ins);
        ins = nullptr;
        if(db) sqlite3_close(db);
        db = nullptr;
    }

    // dbmu held, the writer thread
    void restart_damaged()
    {
        damaged = false;
        if(!db || ro) return;
        let_go();
        aside_want(cfg.path, true);
        waiting_aside = true;
        aside_soon = true;
        try_aside();
    }

    // dbmu held, the writer thread: move the file, if nobody holds it any more
    void try_aside()
    {
        if(aside_seen != aside_count(cfg.path)) {   // (another log of the file has moved it meanwhile: the one there now is new)
            waiting_aside = false;
            aside_soon = false;
            aside_want(cfg.path, false);
            aside_seen = aside_count(cfg.path);
            reopen();
            return;
        }
        const std::string kept = log_db_set_aside(cfg.path);
        if(kept.empty()) return;                    // (still open somewhere: at the next look)
        waiting_aside = false;
        aside_soon = false;
        aside_want(cfg.path, false);
        aside_seen = aside_note(cfg.path);
        HML_ERROR("%s: '%s' is damaged: kept as %s, a new one is started", label.c_str(), cfg.path.c_str(), kept.c_str());
        reopen();
    }

    // dbmu held, any thread: what another log of the same file asks for
    void follow_aside()
    {
        if(ro || waiting_aside) return;
        if(aside_wanted(cfg.path)) {                // it will be moved: let go of it
            if(db) { let_go(); damaged = false; }
            return;
        }
        const uint64_t moved = aside_count(cfg.path);
        if(aside_seen == moved && db) return;       // (nothing happened)
        aside_seen = moved;
        if(!opened) return;
        let_go();                                   // it was moved (or the move was given up): the file that is there now
        damaged = false;
        reopen();
    }

    void reopen()
    {
        std::string err;
        int code = 0;
        if(open_db(err, code)) { read_failed = false; return; }
        opened = false;
        HML_ERROR("%s: cannot open '%s': %s", label.c_str(), cfg.path.c_str(), err.c_str());
        note_problem(this, cfg.path, err);
    }

    // dbmu held: what add() queued, in one transaction
    void write_queue()
    {
        last_write = LogDb::now_ms();
        if(!db || ro) return;
        // (without WAL a reader and a writer exclude each other: an export would make every write wait 3 s and fail.
        // The rows stay in the queue until the export is through)
        if(scans > 0 && !wal) return;
        std::deque<std::pair<int64_t, LogRow>> batch;
        {
            std::lock_guard<std::mutex> ql(qmu);
            batch.swap(queue);
        }
        if(batch.empty()) return;
        bool ok = sqlite3_exec(db, "BEGIN", nullptr, nullptr, nullptr) == SQLITE_OK;
        for(const auto& r : batch) {
            if(!ok) break;
            sqlite3_reset(ins);
            sqlite3_bind_int64(ins, 1, r.first);
            for(size_t i = 0; i < columns.size(); i++) bind_cell(ins, static_cast<int>(i) + 2, i < r.second.size() ? r.second[i] : LogCell());
            ok = sqlite3_step(ins) == SQLITE_DONE;
        }
        std::string why = ok ? std::string() : sqlite3_errmsg(db);     // (read before ROLLBACK: after it, it said "not an error")
        const int code = ok ? 0 : (sqlite3_errcode(db) & 0xff);
        if(ok) { ok = sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) == SQLITE_OK; if(!ok) why = sqlite3_errmsg(db); }
        if(!ok) sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
        if(!ok) {
            // the rows are not lost: they go back before what came meanwhile, and are written when it works again
            // (the disk busy, full, or the SD card read-only for a while); the queue keeps its limit
            std::lock_guard<std::mutex> ql(qmu);
            for(auto it = batch.rbegin(); it != batch.rend(); ++it) queue.push_front(std::move(*it));
            while(queue.size() > kMaxQueue) queue.pop_front();
        }
        if(code == SQLITE_CORRUPT || code == SQLITE_NOTADB) damaged = true;
        if(!ok && !write_failed) HML_ERROR("%s: cannot write to '%s': %s - the rows are kept in memory and written when it works again",
                                           label.c_str(), cfg.path.c_str(), why.c_str());
        if(ok && write_failed) HML_INFO("%s: writing to '%s' works again", label.c_str(), cfg.path.c_str());
        if(ok != !write_failed) note_problem(this, ok ? std::string() : cfg.path, why);   // (this: the Impl)
        write_failed = !ok;
    }

    // by_writer: the writer thread - it alone trims and puts a damaged file away (never the thread of the screens,
    // which calls this through flush() before it reads)
    void write_pending(bool by_writer = false)
    {
        Lock lk(*this);
        if(waiting_aside) { if(by_writer) try_aside(); }
        else follow_aside();
        if(by_writer && damaged && !waiting_aside) restart_damaged();
        if(!db || ro) return;
        write_queue();
        if(!by_writer || stopping) return;
        if(LogDb::now_ms() - last_prune > kPruneEveryMs) prune(&lk.l);
        else if(LogDb::now_ms() - last_size_check > kSizeCheckEveryMs) limit_size(&lk.l);
    }

    // the writer thread, once after open(): the trimming a large log was not kept waiting for, and a look at whether the
    // file is sound inside - a header that is fine says nothing about the pages after it
    void maintain(bool trim)
    {
        if(trim) {
            Lock lk(*this);
            if(db) prune(&lk.l);
        }
        if(!stopping && claim_check(cfg.path)) {
            const uint64_t asides = aside_count(cfg.path);
            const std::string bad = log_db_check(cfg.path, &stopping);
            // (set aside meanwhile by another log of the file: what was looked at is not the file that records now)
            if(!bad.empty() && !stopping && asides == aside_count(cfg.path)) {
                HML_ERROR("%s: '%s' is damaged inside: %s", label.c_str(), cfg.path.c_str(), bad.c_str());
                damaged = true;
            }
        }
        if(!stopping) write_pending(true);
        maintained = true;
    }
};

LogDb::LogDb(std::string label, std::string table, std::vector<Column> columns, std::string index_columns) : impl_(std::make_unique<Impl>())
{
    impl_->label = std::move(label);
    impl_->table = std::move(table);
    impl_->columns = std::move(columns);
    impl_->index_columns = std::move(index_columns);
}

LogDb::~LogDb() { close(); }

bool LogDb::open(const LogDbConfig& cfg, bool read_only)
{
    Impl& m = *impl_;
    close();
    if((!cfg.enabled && !read_only) || cfg.path.empty()) return false;

    std::unique_lock<std::mutex> dl(m.dbmu);
    m.cfg = cfg;
    m.ro = read_only;
    m.write_failed = false;
    m.read_failed = false;
    m.damaged = false;
    std::error_code ec;
    if(!read_only) {
        std::filesystem::create_directories(std::filesystem::u8path(parent_dir(cfg.path)), ec);
        log_export_leftovers(parent_dir(cfg.path));
    }

    std::string err;
    int code = 0;
    if(!m.open_db(err, code)) {
        dl.unlock();
        HML_ERROR("%s: cannot open '%s': %s", m.label.c_str(), cfg.path.c_str(), err.c_str());
        // A damaged file (not a database any more, or broken inside) would stop the recording for good - and, for the
        // alarm log, used to stop the alarms. It is set aside (kept for a look) and a new one is started, once.
        if(!read_only && !damaged_retry_ && (code == SQLITE_NOTADB || code == SQLITE_CORRUPT)) {
            const std::string kept = log_db_set_aside(cfg.path);
            if(!kept.empty()) {
                aside_note(cfg.path);
                HML_ERROR("%s: '%s' is damaged: kept as %s, a new one is started", m.label.c_str(), cfg.path.c_str(), kept.c_str());
                damaged_retry_ = true;
                const bool again = open(cfg, read_only);
                damaged_retry_ = false;
                return again;
            }
        }
        // (a folder that cannot be written - an install folder that is read-only - said so only in the console)
        if(!read_only) note_problem(impl_.get(), cfg.path, err);
        return false;
    }
    m.opened = true;
    m.aside_seen = aside_count(cfg.path);
    if(!read_only) note_problem(impl_.get(), "", "");
    if(read_only) return true;
    file_opened(cfg.path);
    m.counted = true;

    // Old rows go before the first screen only when that takes no time: a log with much to remove (a "max_rows" made
    // smaller, a device that was off for longer than "retention_days") is trimmed by the writer thread while the HMI runs.
    const bool large = m.one("SELECT MAX(id) - MIN(id) FROM " + m.table) > kTrimAtOpenRows || m.used_bytes() > kTrimAtOpenBytes;
    if(large) m.last_prune = m.last_size_check = now_ms();
    else m.prune(nullptr);
    dl.unlock();
    m.maintained = false;
    m.writer = std::thread([&m, large] {
        m.maintain(large);
        std::unique_lock<std::mutex> l(m.wmu);
        while(!m.stop) {
            // (while the file waits to be set aside: looked at more often - the others let go of it at their own turn)
            m.cv.wait_for(l, m.aside_soon ? std::chrono::milliseconds(100) : std::chrono::milliseconds(std::max(1, m.cfg.commit_s) * 1000), [&m] { return m.stop; });
            l.unlock();
            m.write_pending(true);
            l.lock();
        }
    });
    return true;
}

void LogDb::close(bool keep_problem)
{
    if(!keep_problem) note_problem(impl_.get(), "", "");
    Impl& m = *impl_;
    if(m.writer.joinable()) {
        m.stopping = true;
        {
            std::lock_guard<std::mutex> l(m.wmu);
            m.stop = true;
        }
        m.cv.notify_all();
        m.writer.join();
        m.stop = false;
        m.stopping = false;
    }
    m.maintained = true;
    if(m.waiting_aside) { m.waiting_aside = false; m.aside_soon = false; aside_want(m.cfg.path, false); }     // (given up: the next start looks again)
    m.write_pending();
    if(m.counted) { file_closed(m.cfg.path); m.counted = false; }
    std::lock_guard<std::mutex> dl(m.dbmu);
    sqlite3_finalize(m.ins);
    m.ins = nullptr;
    if(m.db) sqlite3_close(m.db);
    m.db = nullptr;
    m.opened = false;
    std::lock_guard<std::mutex> ql(m.qmu);
    // (the disk could not be written until the end: the last message said the rows were kept - say they are lost)
    if(!m.queue.empty()) HML_ERROR("%s: %zu row(s) that could not be written to '%s' are lost at the stop", m.label.c_str(), m.queue.size(), m.cfg.path.c_str());
    m.queue.clear();
}

bool LogDb::is_open() const { return impl_->opened; }
bool LogDb::read_only() const { return impl_->ro; }
const std::string& LogDb::path() const { return impl_->cfg.path; }

bool LogDb::maintained() const { return impl_->maintained; }

void LogDb::wait_maintained()
{
    while(!impl_->maintained) sleep_ms(2);
}

void LogDb::add(LogRow row) { add(now_ms(), std::move(row)); }

void LogDb::add(int64_t ts_ms, LogRow row)
{
    Impl& m = *impl_;
    if(!m.opened || m.ro) return;
    std::lock_guard<std::mutex> l(m.qmu);
    m.queue.emplace_back(ts_ms, std::move(row));
    if(m.queue.size() > kMaxQueue) m.queue.pop_front();
}

void LogDb::flush() { impl_->write_pending(); }

namespace {
// the row a statement stands on
void read_row(sqlite3_stmt* st, int ncol, LogRow& row)
{
    row.clear();
    row.reserve(static_cast<size_t>(ncol));
    for(int c = 0; c < ncol; c++) {
        switch(sqlite3_column_type(st, c)) {
            case SQLITE_INTEGER: row.emplace_back(static_cast<int64_t>(sqlite3_column_int64(st, c))); break;
            case SQLITE_FLOAT:   row.emplace_back(sqlite3_column_double(st, c)); break;
            case SQLITE_NULL:    row.emplace_back(); break;
            default: {
                const unsigned char* s = sqlite3_column_text(st, c);
                row.emplace_back(std::string(s ? reinterpret_cast<const char*>(s) : ""));
            }
        }
    }
}
} // namespace

std::vector<LogRow> LogDb::select(const std::string& columns, const std::string& where, const LogRow& binds, const std::string& tail,
                                  const std::string& from)
{
    Impl& m = *impl_;
    flush();
    std::vector<LogRow> out;
    Impl::Lock lk(m);
    if(!m.db) return out;
    std::string sql = "SELECT " + columns + " FROM " + (from.empty() ? m.table : from) + (where.empty() ? "" : " WHERE " + where) + (tail.empty() ? "" : " " + tail);
    sqlite3_stmt* st = nullptr;
    if(sqlite3_prepare_v2(m.db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) {
        if(!m.ro) HML_ERROR("%s: query failed: %s", m.label.c_str(), sqlite3_errmsg(m.db));
        sqlite3_finalize(st);
        return out;
    }
    for(size_t i = 0; i < binds.size(); i++) bind_cell(st, static_cast<int>(i) + 1, binds[i]);
    const int ncol = sqlite3_column_count(st);
    int rc;
    LogRow row;
    while((rc = sqlite3_step(st)) == SQLITE_ROW) {
        read_row(st, ncol, row);
        out.push_back(std::move(row));
    }
    if(rc != SQLITE_DONE) m.read_error(m.db, "a query"); else m.read_failed = false;
    sqlite3_finalize(st);
    return out;
}

int64_t LogDb::count(const std::string& where, const LogRow& binds)
{
    Impl& m = *impl_;
    flush();
    Impl::Lock lk(m);
    if(!m.db) return 0;
    std::string sql = "SELECT COUNT(*) FROM " + m.table + (where.empty() ? "" : " WHERE " + where);
    sqlite3_stmt* st = nullptr;
    int64_t n = 0;
    if(sqlite3_prepare_v2(m.db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
        for(size_t i = 0; i < binds.size(); i++) bind_cell(st, static_cast<int>(i) + 1, binds[i]);
        const int rc = sqlite3_step(st);
        if(rc == SQLITE_ROW) n = sqlite3_column_int64(st, 0);
        else if(rc != SQLITE_DONE) m.read_error(m.db, "counting the rows");
    }
    sqlite3_finalize(st);
    return n;
}

std::vector<LogRow> LogDb::query(const std::string& where, const LogRow& binds, int limit, bool newest_first, int offset)
{
    Impl& m = *impl_;
    flush();
    std::vector<LogRow> out;
    Impl::Lock lk(m);
    if(!m.db) return out;
    std::string sql = "SELECT id, ts";
    for(const Column& c : m.columns) sql += ", " + c.name;
    sql += " FROM " + m.table;
    if(!where.empty()) sql += " WHERE " + where;
    sql += newest_first ? " ORDER BY id DESC" : " ORDER BY id ASC";
    if(limit > 0) sql += " LIMIT " + std::to_string(limit);
    if(limit > 0 && offset > 0) sql += " OFFSET " + std::to_string(offset);
    sqlite3_stmt* st = nullptr;
    if(sqlite3_prepare_v2(m.db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) {
        // (a database written by nobody yet has no table: that is an empty log, not an error)
        if(!m.ro) HML_ERROR("%s: query failed: %s", m.label.c_str(), sqlite3_errmsg(m.db));
        sqlite3_finalize(st);
        return out;
    }
    for(size_t i = 0; i < binds.size(); i++) bind_cell(st, static_cast<int>(i) + 1, binds[i]);
    const int ncol = static_cast<int>(m.columns.size()) + 2;
    int rc;
    LogRow row;
    // (a job beside the UI that is told to stop: LogDbStop)
    const std::atomic<bool>* stop = t_query_stop;
    if(stop) sqlite3_progress_handler(m.db, 1000, stop_progress, const_cast<std::atomic<bool>*>(stop));
    while((rc = sqlite3_step(st)) == SQLITE_ROW) {
        if(stop && *stop) break;
        read_row(st, ncol, row);
        out.push_back(std::move(row));
    }
    if(stop) sqlite3_progress_handler(m.db, 0, nullptr, nullptr);
    if(stop && *stop) { sqlite3_finalize(st); return out; }
    if(rc != SQLITE_DONE) m.read_error(m.db, "a query"); else m.read_failed = false;
    sqlite3_finalize(st);
    return out;
}

bool LogDb::scan(const std::string& where, const LogRow& binds, int passes, const RowFn& on_row, std::string* err, const std::atomic<bool>* stop)
{
    Impl& m = *impl_;
    auto fail = [err](const std::string& why) { if(err) *err = why; return false; };
    if(!m.opened) return fail("the log is not open");
    flush();
    sqlite3* db = nullptr;
    {
        std::lock_guard<std::recursive_mutex> files(log_db_file_mutex());
        // the file is damaged and waits to be moved away: no new connection to it (the export yields - it kept the
        // file in use, and on Windows the damaged file was never set aside while exports kept coming)
        if(!m.ro && aside_wanted(m.cfg.path)) return fail("the log file is damaged and is being replaced by a new one: try again");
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
        m.scans++;
        if(stop) sqlite3_progress_handler(db, 1000, stop_progress, const_cast<std::atomic<bool>*>(stop));
        // one read transaction around every pass: they see the same rows, whatever is written or trimmed meanwhile
        sqlite3_exec(db, "BEGIN", nullptr, nullptr, nullptr);
        sqlite3_exec(db, "SELECT COUNT(*) FROM sqlite_master", nullptr, nullptr, nullptr);
    }
    // (NOT INDEXED: the rows in the order of their id straight from the table. With "grp = ?1" SQLite took the index
    // and sorted a million rows in a temporary file first)
    std::string sql = "SELECT id, ts";
    for(const Column& c : m.columns) sql += ", " + c.name;
    sql += " FROM " + m.table + " NOT INDEXED" + (where.empty() ? "" : " WHERE " + where) + " ORDER BY id ASC";
    const int ncol = static_cast<int>(m.columns.size()) + 2;
    bool ok = true, stopped = false;
    std::string why;
    LogRow row;
    for(int pass = 0; pass < passes && ok && !stopped; pass++) {
        sqlite3_stmt* st = nullptr;
        if(sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) {
            why = sqlite3_errmsg(db);
            // (a database written by nobody yet has no table: that is an empty log, not an error)
            if((sqlite3_errcode(db) & 0xff) == SQLITE_ERROR && why.find("no such table") != std::string::npos) { sqlite3_finalize(st); why.clear(); break; }
            m.read_error(db, "an export");
            ok = false;
        }
        else {
            for(size_t i = 0; i < binds.size(); i++) bind_cell(st, static_cast<int>(i) + 1, binds[i]);
            int rc;
            while((rc = sqlite3_step(st)) == SQLITE_ROW) {
                read_row(st, ncol, row);
                if(!on_row(pass, row)) { stopped = true; break; }
            }
            if(stop && *stop) stopped = true;                   // (SQLITE_INTERRUPT of the progress handler: not an error of the file)
            if(!stopped && rc != SQLITE_DONE) { why = sqlite3_errmsg(db); m.read_error(db, "an export"); ok = false; }
        }
        sqlite3_finalize(st);
    }
    sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr);
    sqlite3_close(db);
    m.scans--;
    if(stop && *stop) return fail("stopped");
    return ok ? true : fail(why);
}

std::string LogDb::export_path(const std::string& stem) const
{
    std::tm tm = local_tm(now_ms());
    char buf[80];
    std::snprintf(buf, sizeof buf, "-%04d%02d%02d-%02d%02d%02d.csv", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return parent_dir(impl_->cfg.path) + "/" + stem + buf;
}

int64_t LogDb::now_ms()
{
    using namespace std::chrono;
    if(const int64_t v = virtual_wall_ms()) return v;      // (--check --time: the same records at every run - #800)
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

std::string LogDb::write_problem()
{
    std::lock_guard<std::mutex> l(g_problem_mu);
    if(g_problems.empty()) return std::string();
    const auto& p = g_problems.begin()->second;
    return p.first + ": " + p.second + (g_problems.size() > 1 ? " (+" + std::to_string(g_problems.size() - 1) + ")" : "");
}

std::vector<std::pair<std::string, std::string>> LogDb::write_problems()
{
    std::lock_guard<std::mutex> l(g_problem_mu);
    std::vector<std::pair<std::string, std::string>> out;
    for(const auto& [who, p] : g_problems) out.push_back(p);
    return out;
}

std::string LogDb::format_time(int64_t ms)
{
    std::tm tm = local_tm(ms);
    char buf[80];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d:%02d.%03d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec, static_cast<int>(ms % 1000));
    return buf;
}

void log_db_limit_cache(sqlite3* db)
{
    sqlite3_exec(db, ("PRAGMA cache_size=-" + std::to_string(kLogDbCacheKiB)).c_str(), nullptr, nullptr, nullptr);
}

std::string LogDb::utc_offset(int64_t ms)
{
    const std::time_t t = static_cast<std::time_t>(ms / 1000);
    std::tm tm = local_tm(ms);
#if defined(_WIN32)
    const long off = static_cast<long>(_mkgmtime(&tm) - t);       // (the local fields read as UTC, less the moment)
#else
    const long off = tm.tm_gmtoff;
#endif
    const long a = off < 0 ? -off : off;
    // ("UTC" first: a cell that starts with "+" or "-" is a formula to a spreadsheet - csv_field would quote it)
    char buf[16];
    std::snprintf(buf, sizeof buf, "UTC%c%02ld:%02ld", off < 0 ? '-' : '+', a / 3600, a / 60 % 60);
    return buf;
}

LogExport LogDb::export_job(std::string path, std::vector<std::string> header, CellsFn cells, std::string where, LogRow binds)
{
    return [this, path = std::move(path), header = std::move(header), cells = std::move(cells), where = std::move(where), binds = std::move(binds)]
           (const std::atomic<bool>* stop, std::string* err) -> int64_t {
        auto fail = [err](const std::string& why) { if(err) *err = why; return -1; };
        if(!is_open()) return fail("the log is not open");
        CsvFile f(path);
        if(!f.ok()) return fail("cannot write '" + path + "'");
        f.line(header);
        int64_t rows = 0;
        std::vector<std::string> line;
        std::string why;
        const bool read = scan(where, binds, 1, [&](int, const LogRow& r) {
            if((stop && *stop) || !f.ok()) return false;
            line.clear();
            cells(r, line);
            f.line(line);
            rows++;
            return true;
        }, &why, stop);
        if(stop && *stop) return fail("stopped");
        if(!read) return fail(why);
        if(!f.finish()) return fail("cannot write '" + path + "'");
        return rows;
    };
}

int64_t LogDb::write_csv(const std::string& path, const std::vector<std::string>& header, const std::vector<std::vector<std::string>>& rows)
{
    CsvFile f(path);
    f.line(header);
    for(const auto& r : rows) f.line(r);
    return f.finish() ? static_cast<int64_t>(rows.size()) : -1;
}

// ---------------------------------------------------------------- CsvFile

CsvFile::CsvFile(std::string path) : path_(std::move(path))
{
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(parent_dir(path_)), ec);
    f_.open(std::filesystem::u8path(path_ + ".part"), std::ios::binary | std::ios::trunc);
    ok_ = static_cast<bool>(f_);
    if(ok_) f_ << "\xEF\xBB\xBF";       // BOM: Excel reads the file as UTF-8
}

CsvFile::~CsvFile()
{
    if(done_) return;
    f_.close();
    std::error_code ec;
    std::filesystem::remove(std::filesystem::u8path(path_ + ".part"), ec);
}

void CsvFile::line(const std::vector<std::string>& cells)
{
    if(!ok_) return;
    std::string s;
    for(size_t i = 0; i < cells.size(); i++) { if(i) s += ','; s += csv_field(cells[i]); }
    s += "\r\n";
    text(s);
}

void CsvFile::text(const std::string& raw)
{
    if(!ok_) return;
    f_.write(raw.data(), static_cast<std::streamsize>(raw.size()));
    ok_ = static_cast<bool>(f_);
}

bool CsvFile::finish()
{
    if(done_) return ok_;
    done_ = true;
    if(ok_) { f_.flush(); ok_ = static_cast<bool>(f_); }
    f_.close();
    std::error_code ec;
    const auto part = std::filesystem::u8path(path_ + ".part");
    if(ok_) { std::filesystem::rename(part, std::filesystem::u8path(path_), ec); ok_ = !ec; }
    if(!ok_) {
        HML_ERROR("cannot write '%s'", path_.c_str());
        std::filesystem::remove(part, ec);
    }
    return ok_;
}

} // namespace hml
