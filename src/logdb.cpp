#include "logdb.hpp"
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
        case Real: return vformat("%.10g", d);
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

struct LogDb::Impl {
    std::string label, table, index_columns;
    std::vector<Column> columns;

    std::mutex qmu;
    std::deque<std::pair<int64_t, LogRow>> queue;

    std::mutex    dbmu;                 // lock order: dbmu, then qmu
    sqlite3*      db = nullptr;
    sqlite3_stmt* ins = nullptr;
    bool          ro = false;
    bool          write_failed = false;
    LogDbConfig   cfg;
    std::atomic<bool> opened{ false };
    int64_t       last_prune = 0;
    int64_t       last_size_check = 0;

    std::thread             writer;
    std::mutex              wmu;
    std::condition_variable cv;
    bool                    stop = false;

    bool exec(const std::string& sql)
    {
        char* err = nullptr;
        if(sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &err) == SQLITE_OK) return true;
        HML_ERROR("%s: %s (%s)", label.c_str(), err ? err : "sqlite error", sql.c_str());
        sqlite3_free(err);
        return false;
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

    int64_t pragma(const char* name)
    {
        int64_t v = 0;
        sqlite3_stmt* st = nullptr;
        if(sqlite3_prepare_v2(db, (std::string("PRAGMA ") + name).c_str(), -1, &st, nullptr) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW)
            v = sqlite3_column_int64(st, 0);
        sqlite3_finalize(st);
        return v;
    }

    // Bytes the data occupies. Pages freed by a delete are reused before the file grows, so
    // this (not the file size, which never shrinks) is what has to stay below the limit.
    int64_t used_bytes() { return (pragma("page_count") - pragma("freelist_count")) * pragma("page_size"); }

    // max_size_mb: drop the oldest tenth of the rows until the data fits again.
    void limit_size()
    {
        last_size_check = LogDb::now_ms();
        if(cfg.max_size_mb <= 0) return;
        const int64_t limit = static_cast<int64_t>(cfg.max_size_mb) * 1024 * 1024;
        int64_t before = used_bytes(), used = before;
        // (with rows_per - the data log - each group gives up its oldest tenth: one busy group took the whole history of
        // a quiet one, as max_rows did before 0.3.0)
        std::vector<std::string> groups;
        if(!cfg.rows_per.empty()) {
            sqlite3_stmt* st = nullptr;
            if(sqlite3_prepare_v2(db, ("SELECT DISTINCT " + cfg.rows_per + " FROM " + table).c_str(), -1, &st, nullptr) == SQLITE_OK)
                while(sqlite3_step(st) == SQLITE_ROW) { const unsigned char* t = sqlite3_column_text(st, 0); groups.emplace_back(t ? reinterpret_cast<const char*>(t) : ""); }
            sqlite3_finalize(st);
        }
        for(int round = 0; round < 60 && used > limit; round++) {
            int removed = 0;
            if(groups.empty()) {
                if(!exec("DELETE FROM " + table + " WHERE id <= (SELECT MIN(id) + (MAX(id) - MIN(id)) / 10 FROM " + table + ")")) break;
                removed = sqlite3_changes(db);
            }
            else {
                // the group with the most rows gives up its oldest tenth (a tenth of every group each round wore a small
                // group away while a big one still filled the file)
                std::string g;
                int64_t most = -1;
                for(const std::string& one : groups) {
                    sqlite3_stmt* cs = nullptr;
                    if(sqlite3_prepare_v2(db, ("SELECT COUNT(*) FROM " + table + " WHERE " + cfg.rows_per + " = ?1").c_str(), -1, &cs, nullptr) == SQLITE_OK) {
                        sqlite3_bind_text(cs, 1, one.c_str(), -1, SQLITE_TRANSIENT);
                        if(sqlite3_step(cs) == SQLITE_ROW && sqlite3_column_int64(cs, 0) > most) { most = sqlite3_column_int64(cs, 0); g = one; }
                    }
                    sqlite3_finalize(cs);
                }
                sqlite3_stmt* st = nullptr;
                const std::string sql = "DELETE FROM " + table + " WHERE " + cfg.rows_per + " = ?1 AND id <= (SELECT MIN(id) + (MAX(id) - MIN(id)) / 10 FROM "
                                      + table + " WHERE " + cfg.rows_per + " = ?1)";
                if(sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
                    sqlite3_bind_text(st, 1, g.c_str(), -1, SQLITE_TRANSIENT);
                    if(sqlite3_step(st) == SQLITE_DONE) removed += sqlite3_changes(db);
                }
                sqlite3_finalize(st);
            }
            if(removed == 0) break;
            used = used_bytes();
        }
        if(used < before) HML_INFO("%s: larger than %d MB, the oldest rows were removed (%.1f MB -> %.1f MB)", label.c_str(), cfg.max_size_mb,
                                   before / 1048576.0, used / 1048576.0);
    }

    void prune()
    {
        last_prune = LogDb::now_ms();
        if(cfg.retention_days > 0) {
            sqlite3_stmt* st = nullptr;
            if(sqlite3_prepare_v2(db, ("DELETE FROM " + table + " WHERE ts < ?1").c_str(), -1, &st, nullptr) == SQLITE_OK) {
                sqlite3_bind_int64(st, 1, last_prune - static_cast<int64_t>(cfg.retention_days) * 86400 * 1000);
                sqlite3_step(st);
            }
            sqlite3_finalize(st);
        }
        if(cfg.max_rows > 0 && !cfg.rows_per.empty()) {
            // each value of the column (each data log group) keeps its own newest max_rows
            std::vector<std::string> values;
            sqlite3_stmt* st = nullptr;
            if(sqlite3_prepare_v2(db, ("SELECT DISTINCT " + cfg.rows_per + " FROM " + table).c_str(), -1, &st, nullptr) == SQLITE_OK)
                while(sqlite3_step(st) == SQLITE_ROW) values.emplace_back(reinterpret_cast<const char*>(sqlite3_column_text(st, 0) ? sqlite3_column_text(st, 0) : reinterpret_cast<const unsigned char*>("")));
            sqlite3_finalize(st);
            const std::string sql = "DELETE FROM " + table + " WHERE " + cfg.rows_per + " = ?1 AND id <= (SELECT id FROM " + table + " WHERE " + cfg.rows_per
                                  + " = ?1 ORDER BY id DESC LIMIT 1 OFFSET ?2)";
            // (the delete sorts the whole group in a temporary file - on a Raspberry Pi 1.2 s and 13 MB at every start and
            // every hour, also when nothing was to go: it runs only for a group that has more rows than it keeps)
            const std::string count = "SELECT COUNT(*) FROM " + table + " WHERE " + cfg.rows_per + " = ?1";
            for(const std::string& v : values) {
                st = nullptr;
                sqlite3_int64 rows = 0;
                if(sqlite3_prepare_v2(db, count.c_str(), -1, &st, nullptr) == SQLITE_OK) {
                    sqlite3_bind_text(st, 1, v.c_str(), -1, SQLITE_TRANSIENT);
                    if(sqlite3_step(st) == SQLITE_ROW) rows = sqlite3_column_int64(st, 0);
                }
                sqlite3_finalize(st);
                if(rows <= cfg.max_rows) continue;
                st = nullptr;
                if(sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
                    sqlite3_bind_text(st, 1, v.c_str(), -1, SQLITE_TRANSIENT);
                    sqlite3_bind_int(st, 2, cfg.max_rows);
                    sqlite3_step(st);
                }
                sqlite3_finalize(st);
            }
        }
        else if(cfg.max_rows > 0) {
            sqlite3_stmt* st = nullptr;
            std::string sql = "DELETE FROM " + table + " WHERE id <= (SELECT id FROM " + table + " ORDER BY id DESC LIMIT 1 OFFSET ?1)";
            if(sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
                sqlite3_bind_int(st, 1, cfg.max_rows);
                sqlite3_step(st);
            }
            sqlite3_finalize(st);
        }
        limit_size();
    }

    void write_pending()
    {
        std::lock_guard<std::mutex> dl(dbmu);
        if(!db || ro) return;
        std::deque<std::pair<int64_t, LogRow>> batch;
        {
            std::lock_guard<std::mutex> ql(qmu);
            batch.swap(queue);
        }
        if(!batch.empty()) {
            bool ok = sqlite3_exec(db, "BEGIN", nullptr, nullptr, nullptr) == SQLITE_OK;
            for(const auto& r : batch) {
                if(!ok) break;
                sqlite3_reset(ins);
                sqlite3_bind_int64(ins, 1, r.first);
                for(size_t i = 0; i < columns.size(); i++) bind_cell(ins, static_cast<int>(i) + 2, i < r.second.size() ? r.second[i] : LogCell());
                ok = sqlite3_step(ins) == SQLITE_DONE;
            }
            std::string why = ok ? std::string() : sqlite3_errmsg(db);     // (read before ROLLBACK: after it, it said "not an error")
            if(ok) { ok = sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) == SQLITE_OK; if(!ok) why = sqlite3_errmsg(db); }
            if(!ok) sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
            if(!ok) {
                // the rows are not lost: they go back before what came meanwhile, and are written when it works again
                // (the disk busy, full, or the SD card read-only for a while); the queue keeps its limit
                std::lock_guard<std::mutex> ql(qmu);
                for(auto it = batch.rbegin(); it != batch.rend(); ++it) queue.push_front(std::move(*it));
                while(queue.size() > kMaxQueue) queue.pop_front();
            }
            if(!ok && !write_failed) HML_ERROR("%s: cannot write to '%s': %s - the rows are kept in memory and written when it works again",
                                               label.c_str(), cfg.path.c_str(), why.c_str());
            if(ok && write_failed) HML_INFO("%s: writing to '%s' works again", label.c_str(), cfg.path.c_str());
            if(ok != !write_failed) note_problem(this, ok ? std::string() : cfg.path, why);   // (this: the Impl)
            write_failed = !ok;
        }
        if(LogDb::now_ms() - last_prune > kPruneEveryMs) prune();
        else if(LogDb::now_ms() - last_size_check > kSizeCheckEveryMs) limit_size();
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
    std::error_code ec;
    if(!read_only) std::filesystem::create_directories(std::filesystem::u8path(parent_dir(cfg.path)), ec);

    // (a reader opens read-write too, without creating the file: see system_log.cpp)
    int rc = sqlite3_open_v2(cfg.path.c_str(), &m.db, read_only ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    if(rc != SQLITE_OK && read_only) {
        sqlite3_close(m.db);
        rc = sqlite3_open_v2(cfg.path.c_str(), &m.db, SQLITE_OPEN_READONLY, nullptr);
    }
    bool ok = rc == SQLITE_OK;
    std::string err = ok ? "" : sqlite3_errmsg(m.db);
    if(ok && !read_only) {
        sqlite3_busy_timeout(m.db, 3000);
        sqlite3_exec(m.db, "PRAGMA journal_mode=WAL", nullptr, nullptr, nullptr);
        sqlite3_exec(m.db, "PRAGMA synchronous=NORMAL", nullptr, nullptr, nullptr);
        std::string create = "CREATE TABLE IF NOT EXISTS " + m.table + "(id INTEGER PRIMARY KEY AUTOINCREMENT, ts INTEGER NOT NULL";
        std::string insert = "INSERT INTO " + m.table + "(ts", marks = "?1";
        for(size_t i = 0; i < m.columns.size(); i++) {
            create += ", " + m.columns[i].name + " " + m.columns[i].type;
            insert += ", " + m.columns[i].name;
            marks += ", ?" + std::to_string(i + 2);
        }
        insert += ") VALUES(" + marks + ")";
        ok = m.exec(create + ")") && m.add_missing_columns()
          && m.exec("CREATE INDEX IF NOT EXISTS " + m.table + "_ts ON " + m.table + "(ts)")
          && (m.index_columns.empty() || m.exec("CREATE INDEX IF NOT EXISTS " + m.table + "_key ON " + m.table + "(" + m.index_columns + ")"))
          && sqlite3_prepare_v2(m.db, insert.c_str(), -1, &m.ins, nullptr) == SQLITE_OK;
        if(!ok) err = sqlite3_errmsg(m.db);
    }
    else if(ok) sqlite3_busy_timeout(m.db, 3000);
    if(!ok) {
        const int code = m.db ? (sqlite3_errcode(m.db) & 0xff) : SQLITE_ERROR;
        sqlite3_finalize(m.ins);
        m.ins = nullptr;
        sqlite3_close(m.db);
        m.db = nullptr;
        dl.unlock();
        HML_ERROR("%s: cannot open '%s': %s", m.label.c_str(), cfg.path.c_str(), err.c_str());
        // A damaged file (not a database any more, or broken inside) would stop the recording for good - and, for the
        // alarm log, used to stop the alarms. It is set aside (kept for a look) and a new one is started, once.
        if(!read_only && !damaged_retry_ && (code == SQLITE_NOTADB || code == SQLITE_CORRUPT)) {
            std::time_t now = std::time(nullptr);
            char stamp[32];
            std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&now));
            std::error_code rec;
            for(const char* ext : { "", "-wal", "-shm" }) {
                const auto from = std::filesystem::u8path(cfg.path + ext);
                if(std::filesystem::exists(from, rec)) std::filesystem::rename(from, std::filesystem::u8path(cfg.path + ".damaged-" + stamp + ext), rec);
            }
            HML_ERROR("%s: '%s' is damaged: kept as %s.damaged-%s, a new one is started", m.label.c_str(), cfg.path.c_str(), cfg.path.c_str(), stamp);
            damaged_retry_ = true;
            const bool again = open(cfg, read_only);
            damaged_retry_ = false;
            return again;
        }
        // (a folder that cannot be written - an install folder that is read-only - said so only in the console)
        if(!read_only) note_problem(impl_.get(), cfg.path, err);
        return false;
    }
    m.opened = true;
    if(!read_only) note_problem(impl_.get(), "", "");
    if(read_only) return true;

    m.prune();
    dl.unlock();
    m.writer = std::thread([&m] {
        std::unique_lock<std::mutex> l(m.wmu);
        while(!m.stop) {
            m.cv.wait_for(l, std::chrono::seconds(std::max(1, m.cfg.commit_s)), [&m] { return m.stop; });
            l.unlock();
            m.write_pending();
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
        {
            std::lock_guard<std::mutex> l(m.wmu);
            m.stop = true;
        }
        m.cv.notify_all();
        m.writer.join();
        m.stop = false;
    }
    m.write_pending();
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

std::vector<LogRow> LogDb::select(const std::string& columns, const std::string& where, const LogRow& binds, const std::string& tail,
                                  const std::string& from)
{
    Impl& m = *impl_;
    flush();
    std::vector<LogRow> out;
    std::lock_guard<std::mutex> dl(m.dbmu);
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
    while(sqlite3_step(st) == SQLITE_ROW) {
        LogRow row;
        for(int c = 0; c < ncol; c++) {
            switch(sqlite3_column_type(st, c)) {
                case SQLITE_INTEGER: row.emplace_back(static_cast<int64_t>(sqlite3_column_int64(st, c))); break;
                case SQLITE_FLOAT:   row.emplace_back(sqlite3_column_double(st, c)); break;
                case SQLITE_TEXT:    row.emplace_back(std::string(reinterpret_cast<const char*>(sqlite3_column_text(st, c)))); break;
                default:             row.emplace_back(); break;
            }
        }
        out.push_back(std::move(row));
    }
    sqlite3_finalize(st);
    return out;
}

int64_t LogDb::count(const std::string& where, const LogRow& binds)
{
    Impl& m = *impl_;
    flush();
    std::lock_guard<std::mutex> dl(m.dbmu);
    if(!m.db) return 0;
    std::string sql = "SELECT COUNT(*) FROM " + m.table + (where.empty() ? "" : " WHERE " + where);
    sqlite3_stmt* st = nullptr;
    int64_t n = 0;
    if(sqlite3_prepare_v2(m.db, sql.c_str(), -1, &st, nullptr) == SQLITE_OK) {
        for(size_t i = 0; i < binds.size(); i++) bind_cell(st, static_cast<int>(i) + 1, binds[i]);
        if(sqlite3_step(st) == SQLITE_ROW) n = sqlite3_column_int64(st, 0);
    }
    sqlite3_finalize(st);
    return n;
}

std::vector<LogRow> LogDb::query(const std::string& where, const LogRow& binds, int limit, bool newest_first, int offset)
{
    Impl& m = *impl_;
    flush();
    std::vector<LogRow> out;
    std::lock_guard<std::mutex> dl(m.dbmu);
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
    while(sqlite3_step(st) == SQLITE_ROW) {
        LogRow row;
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
        out.push_back(std::move(row));
    }
    sqlite3_finalize(st);
    return out;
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

int64_t LogDb::write_csv(const std::string& path, const std::vector<std::string>& header, const std::vector<std::vector<std::string>>& rows)
{
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(parent_dir(path)), ec);
    std::ofstream f(std::filesystem::u8path(path), std::ios::binary | std::ios::trunc);
    if(!f) { HML_ERROR("cannot write '%s'", path.c_str()); return -1; }
    auto line = [&f](const std::vector<std::string>& cells) {
        for(size_t i = 0; i < cells.size(); i++) f << (i ? "," : "") << csv_field(cells[i]);
        f << "\r\n";
    };
    f << "\xEF\xBB\xBF";                // BOM: Excel reads the file as UTF-8
    line(header);
    for(const auto& r : rows) line(r);
    f.flush();
    if(!f) { HML_ERROR("cannot write '%s'", path.c_str()); return -1; }
    return static_cast<int64_t>(rows.size());
}

} // namespace hml
