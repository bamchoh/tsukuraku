// One-table SQLite log shared by the data log, the alarm log and the operation log.
//
// The table is  <table>(id INTEGER PRIMARY KEY, ts INTEGER, <columns...>)  with ts = Unix time in
// milliseconds. add() may be called from any thread: rows are queued and written by a background
// thread about once a second in one transaction (the UI thread never waits for the disk, and an
// SD card sees few writes). Old rows are removed by age and by number.
//
// The system log (system_log.hpp) has its own store because it folds repeated messages.
#pragma once
#include <atomic>
#include <cstdint>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "jsonutil.hpp"

struct sqlite3;

namespace hml {

struct LogCell {
    enum Type { Null, Int, Real, Text };
    Type        type = Null;
    int64_t     i = 0;
    double      d = 0;
    std::string s;

    LogCell() = default;
    LogCell(int64_t v) : type(Int), i(v) {}
    LogCell(int v) : type(Int), i(v) {}
    LogCell(double v) : type(Real), d(v) {}
    LogCell(std::string v) : type(Text), s(std::move(v)) {}
    LogCell(const char* v) : type(Text), s(v) {}

    std::string str() const;            // for CSV / display
};
using LogRow = std::vector<LogCell>;

// The fewest rows a log keeps when "max_rows" limits it (0 = no limit): a project that asks for less - "max_rows": 1
// for the operation log - would forget who did what at once. `--check` says so; the runtime keeps this many.
constexpr int kMinLogRows = 1000;

// The page cache of each connection to a log, in KiB (#727). SQLite's default, 2000 KiB a connection, was filled bit by
// bit as a log grew (a Raspberry Pi's runtime with a data log every second: about 0.9 MB more a day); a log is written at
// its end and read in ranges, which a small cache serves as well. Set on every connection the logs open.
constexpr int kLogDbCacheKiB = 512;
void log_db_limit_cache(sqlite3* db);
// "max_rows" as the runtime uses it; *problem: what --check says when it was raised.
int log_max_rows(const json& section, int dflt, std::string* problem = nullptr);

struct LogDbConfig {
    bool        enabled = false;
    std::string path;                   // resolved against the project directory
    int         retention_days = 30;    // 0 = keep forever
    int         max_rows = 100000;      // 0 = unlimited
    // Size of the database in MB (0 = unlimited). Rows can be of any size (a data log group
    // with many tags), so a number of rows alone does not bound the disk space. When the data
    // grows beyond this, the oldest rows are removed until it fits again.
    int         max_size_mb = 1000;
    // A column whose every value keeps max_rows of its own (the data log: each group its rows - a group
    // sampled every second pushed the history of a group sampled once a day out). Empty: max_rows is for all.
    std::string rows_per;
    // Seconds between writes to the file (1..60, default 5). Every write rewrites whole pages of the table and its indexes:
    // once a second, a data log of 5 tags wrote about 1.4 GB a day to a Raspberry Pi's SD card. A power cut loses what
    // was not written yet (up to this many seconds).
    int         commit_s = 5;
};

// { "enabled": true, "path": "...", "retention_days": 30, "max_rows": 100000, "max_size_mb": 1000 } - enabled unless
// the section is missing or says "enabled": false.
LogDbConfig parse_log_config(const json* section, const std::string& base_dir, const std::string& default_path, int default_max_rows);

// A CSV file written line by line: UTF-8 with BOM, CRLF, each cell through csv_field. It is written under another
// name ("<path>.part") and gets its own only when finish() says all of it is there: a stop of the runtime, a full
// disk or a USB memory pulled out leaves no half file that looks like a whole one.
class CsvFile {
public:
    explicit CsvFile(std::string path);
    ~CsvFile();                         // not finished: the part is removed
    bool ok() const { return ok_; }
    void line(const std::vector<std::string>& cells);
    void text(const std::string& raw);  // a line the caller has put together (with its CRLF)
    bool finish();                      // false: it could not be written (logged), nothing is left
    const std::string& path() const { return path_; }
private:
    std::string   path_;
    std::ofstream f_;
    bool          ok_ = false, done_ = false;
};

// An export that runs beside the UI (log_jobs.hpp): the rows written, -1 and *err when it could not be done.
// *stop set while it runs: it ends at once, with -1 and nothing written.
using LogExport = std::function<int64_t(const std::atomic<bool>* stop, std::string* err)>;

// "PRAGMA quick_check" of a database file, through a connection of its own (the log goes on being written).
// "" when the file is sound (or could not be looked at, or *stop came), else what is wrong with it.
std::string log_db_check(const std::string& path, const std::atomic<bool>* stop = nullptr);
// Held while a connection to a log database is opened and reads for the first time (it has the file, its -wal and its
// -shm then), and while a damaged file is moved away: a connection that came in between the moves had the new file
// with the write-ahead log of the old one - and that was a damaged database again.
std::recursive_mutex& log_db_file_mutex();
// A damaged database file is kept as <path>.damaged-YYYYMMDD-HHMMSS (with its -wal and -shm); returns that name,
// "" when the file could not be moved (it is open somewhere).
std::string log_db_set_aside(const std::string& path);
// A log's file is damaged and one of its logs waits to move it away (LogDb, the system log): who would open another
// connection to it now - an export - does not: on Windows no file that is open is moved, and exports that came one
// after the other kept the damaged file in use for good (review 5, Q8).
bool log_db_aside_pending(const std::string& path);
void log_db_aside_pending(const std::string& path, bool on);
// The files an export left behind when the runtime was killed or the power went while it wrote: "<name>.csv.part" in
// the folder of a log, for the names the exports themselves make ("<what>-YYYYMMDD-HHMMSS.csv": LogDb::export_path,
// the system log's). Removed once for each folder, when the first log of it is opened - no export runs there yet.
// Nothing else is touched: a file an export was told to write under another name, another program's files.
// Returns how many were removed.
size_t log_export_leftovers(const std::string& dir);
bool   log_export_leftover_name(const std::string& file_name);
// While one lives (in this thread), query() / select() of this thread end at once when *stop becomes true (their rows
// are not complete then: the caller looks at *stop): for a job beside the UI that reads a whole log through them
// (the alarm summary) - a stop of the runtime waited for it.
struct LogDbStop {
    explicit LogDbStop(const std::atomic<bool>* stop);
    ~LogDbStop();
    LogDbStop(const LogDbStop&) = delete;
    LogDbStop& operator=(const LogDbStop&) = delete;
private:
    const std::atomic<bool>* was_;
};

class LogDb {
public:
    struct Column { std::string name, type; };     // type: "INTEGER" | "REAL" | "TEXT"

    // label is used in messages ("data log"); index_columns, if not empty, gets an index ("grp, ts").
    // A column that a database written by an older version does not have yet is added on open.
    LogDb(std::string label, std::string table, std::vector<Column> columns, std::string index_columns = "");
    ~LogDb();

    // With read_only the database is neither created nor written (export from a second process).
    bool open(const LogDbConfig& cfg, bool read_only = false);
    // Writes what is pending first. keep_problem: what open() noted stays (write_problem) - a log that could not be
    // opened and is put away at once must still be said on System > About
    void close(bool keep_problem = false);
    bool is_open() const;
    bool read_only() const;
    const std::string& path() const;

    void add(LogRow row);               // one cell per column, ts = now
    void add(int64_t ts_ms, LogRow row);
    void flush();

    // Rows as [id, ts, columns...]. where is SQL after WHERE with ?1, ?2 ... placeholders ("grp = ?1");
    // values always go through binds, never into the SQL text. offset skips rows (paging).
    std::vector<LogRow> query(const std::string& where = "", const LogRow& binds = {}, int limit = 0, bool newest_first = false, int offset = 0);
    int64_t count(const std::string& where = "", const LogRow& binds = {});
    // "SELECT <columns> FROM <table> [WHERE <where>] <tail>": for aggregates. columns / where /
    // tail are written by the program; every value goes through binds.
    // from: what to select from instead of the table (a sub query; the program writes it too).
    std::vector<LogRow> select(const std::string& columns, const std::string& where, const LogRow& binds, const std::string& tail = "",
                               const std::string& from = "");

    // The rows of a query one after the other ([id, ts, columns...], oldest first), `passes` times, for what walks a
    // whole table (an export): through a connection of its own inside one read transaction - every pass sees the same
    // rows, the writer does not wait, and the memory used does not grow with the table. row() returns false to stop.
    // False and *err when the database could not be read to the end (a file damaged inside: review 5 FR8).
    using RowFn = std::function<bool(int pass, const LogRow& row)>;
    // stop: the scan ends at once when it becomes true, also inside one long step of SQLite (a WHERE that passes over a
    // million rows without giving one: row() was not asked meanwhile) - false, as for a row() that said stop.
    bool scan(const std::string& where, const LogRow& binds, int passes, const RowFn& row, std::string* err = nullptr, const std::atomic<bool>* stop = nullptr);
    // The table as a CSV file (CsvFile), row by row with scan(): cells() makes the line of a row. Nothing is read or
    // written until the job is run - on any thread, while this LogDb stays open (log_jobs.hpp sees to that).
    using CellsFn = std::function<void(const LogRow& row, std::vector<std::string>& cells)>;
    LogExport export_job(std::string path, std::vector<std::string> header, CellsFn cells, std::string where = "", LogRow binds = {});
    // (tests) the trimming and the check of the file that the writer thread does after open() are done
    void wait_maintained();
    bool maintained() const;

    // "<database dir>/<stem>-YYYYMMDD-HHMMSS.csv"
    std::string export_path(const std::string& stem) const;

    static int64_t     now_ms();
    static std::string format_time(int64_t ts_ms);
    // The difference of the local time at that moment from UTC: "UTC+09:00", "UTC-05:00". The last column of every CSV of the
    // logs (#723): the hour that comes twice when summer time ends is told apart by it.
    static std::string utc_offset(int64_t ts_ms);
    // A log that cannot be written now (a full disk, an SD card gone read-only ...): "<file>: <why>", "" when all are
    // written. Said on System > About and in the tag sys.log.error (1 while it lasts) - one ERROR in the console was all.
    static std::string write_problem();
    // the same, one (file, why) for each log that cannot be written (System > About says them in short)
    static std::vector<std::pair<std::string, std::string>> write_problems();          // local time, "YYYY-MM-DD HH:MM:SS.mmm"
    // UTF-8 with BOM, CRLF. Returns the number of rows written, -1 on failure (logged).
    static int64_t     write_csv(const std::string& path, const std::vector<std::string>& header, const std::vector<std::vector<std::string>>& rows);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool damaged_retry_ = false;          // (open(): a damaged file was set aside, trying once more)
};

} // namespace hml
