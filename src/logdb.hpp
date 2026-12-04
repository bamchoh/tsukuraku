// One-table SQLite log shared by the data log, the alarm log and the operation log.
//
// The table is  <table>(id INTEGER PRIMARY KEY, ts INTEGER, <columns...>)  with ts = Unix time in
// milliseconds. add() may be called from any thread: rows are queued and written by a background
// thread about once a second in one transaction (the UI thread never waits for the disk, and an
// SD card sees few writes). Old rows are removed by age and by number.
//
// The system log (system_log.hpp) has its own store because it folds repeated messages.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "jsonutil.hpp"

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

    // "<database dir>/<stem>-YYYYMMDD-HHMMSS.csv"
    std::string export_path(const std::string& stem) const;

    static int64_t     now_ms();
    static std::string format_time(int64_t ts_ms);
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
