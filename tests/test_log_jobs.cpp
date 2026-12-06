// Review 5 (issue 434): the long jobs on the logs run beside the UI (log_jobs.hpp), an export reads its rows one by
// one from a snapshot and writes a file that has its name only when it is whole (P1); a large log is trimmed after
// open(), not in it (P7); a database damaged inside is an error and is set aside (FR8).
#include <doctest.h>
#include "system_i18n.hpp"
#include <sqlite3.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

#include "data_log.hpp"
#include "log_jobs.hpp"
#include "logdb.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "sys_tags.hpp"
#include "system_log.hpp"
#include "tag.hpp"
#include "transfer.hpp"
#include "ui.hpp"
#include "upload.hpp"
#include "util.hpp"

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path dir;
    TempDir()
    {
        static std::atomic<int> counter{ 0 };
        dir = fs::temp_directory_path() / ("hml_log_jobs_test_" + std::to_string(counter++) + "_" + std::to_string(static_cast<long long>(reinterpret_cast<std::uintptr_t>(this) & 0xFFFF)));
        fs::remove_all(dir);
        fs::create_directories(dir);
    }
    ~TempDir()
    {
        log_jobs().stop();
        project().stop_logs();              // close the databases before deleting them
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    std::string file(const std::string& rel) const { return (dir / rel).generic_string(); }
};

std::string read_all(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

size_t lines_of(const std::string& text) { return static_cast<size_t>(std::count(text.begin(), text.end(), '\n')); }

template <typename Pred>
bool wait_for(Pred pred, uint32_t timeout_ms = 3000)
{
    for(uint32_t waited = 0; waited < timeout_ms; waited += 2) {
        if(pred()) return true;
        sleep_ms(2);
    }
    return pred();
}

double num(const char* tag) { return tags().find(tag) ? tags().find(tag)->get_number() : -1; }
std::string text(const char* tag) { return tags().find(tag) ? tags().find(tag)->get().str : "?"; }

LogDbConfig config(const std::string& path, int max_rows = 0)
{
    LogDbConfig c;
    c.enabled = true;
    c.path = path;
    c.retention_days = 0;
    c.max_rows = max_rows;
    c.commit_s = 1;
    return c;
}

std::vector<LogDb::Column> columns() { return { { "name", "TEXT NOT NULL" }, { "v", "REAL" } }; }

// rows straight into the file (a log that grew over months, in a moment)
void fill(const std::string& path, int rows, const std::string& pad = "")
{
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(path.c_str(), &db) == SQLITE_OK);
    sqlite3_exec(db, "BEGIN", nullptr, nullptr, nullptr);
    sqlite3_stmt* st = nullptr;
    REQUIRE(sqlite3_prepare_v2(db, "INSERT INTO t(ts, name, v) VALUES(?1, ?2, ?3)", -1, &st, nullptr) == SQLITE_OK);
    for(int i = 0; i < rows; i++) {
        sqlite3_reset(st);
        sqlite3_bind_int64(st, 1, 1700000000000LL + i);
        const std::string name = "row" + std::to_string(i) + pad;
        sqlite3_bind_text(st, 2, name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(st, 3, i);
        REQUIRE(sqlite3_step(st) == SQLITE_DONE);
    }
    sqlite3_finalize(st);
    sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr);
    sqlite3_close(db);
}

// the pages after the first two are overwritten: the header and the schema are fine, the rows are not
void damage(const std::string& path)
{
    const auto size = fs::file_size(fs::u8path(path));
    REQUIRE(size > 64 * 1024);
    std::fstream f(fs::u8path(path), std::ios::binary | std::ios::in | std::ios::out);
    f.seekp(8192);
    const std::string junk(static_cast<size_t>(size) - 8192 - 4096, '\xA5');
    f.write(junk.data(), static_cast<std::streamsize>(junk.size()));
}

bool has_damaged_copy(const fs::path& dir, const std::string& name)
{
    std::error_code ec;
    for(const auto& e : fs::directory_iterator(dir, ec))
        if(e.path().filename().generic_string().rfind(name + ".damaged-", 0) == 0) return true;
    return false;
}

} // namespace

TEST_CASE("log jobs: a job runs beside the UI; sys.export.* say how far it is; a second one waits, the same one twice is refused")
{
    Runtime rt;
    TempDir t;
    log_jobs().create_tags();
    log_jobs().start();
    std::atomic<bool> go{ false }, started{ false };
    std::vector<std::string> ended;
    auto slow = [&](const std::atomic<bool>& stop, std::string& note) {
        started = true;
        while(!go && !stop) sleep_ms(1);
        note = "7 rows written";
        return true;
    };
    REQUIRE(log_jobs().post("a.csv", "Data log", "g", slow, [&](bool ok, const std::string& note) { ended.push_back(std::string(ok ? "a ok " : "a failed ") + note); }));
    // post() is back while the job runs: the screens go on
    CHECK(log_jobs().busy());
    CHECK(num("sys.export.busy") == 1);
    REQUIRE(wait_for([&] { return started.load(); }));
    log_jobs().poll();
    CHECK(text("sys.export.status") == "Data log g: writing ...");
    // the same file again: not a second time. Another one: it waits for its turn
    CHECK_FALSE(log_jobs().post("a.csv", "Data log", "g", slow));
    // ... and a job that is not taken is an error, where a failed one is said (review 5, Q4: it was a line of the log)
    CHECK(num("sys.export.error") == 1);
    CHECK(text("sys.export.status") == "Data log g: failed - it is being written already");
    CHECK(log_jobs().post("b.csv", "Alarm log", "", [](const std::atomic<bool>&, std::string& note) { note = "the disk is full"; return false; },
                          [&](bool ok, const std::string& note) { ended.push_back(std::string(ok ? "b ok " : "b failed ") + note); }));
    log_jobs().poll();
    CHECK(ended.empty());
    CHECK(num("sys.export.busy") == 1);
    go = true;
    log_jobs().wait_idle();
    CHECK(ended == std::vector<std::string>{ "a ok 7 rows written", "b failed the disk is full" });
    CHECK(num("sys.export.busy") == 0);
    CHECK(num("sys.export.error") == 1);                         // the job that ended last failed
    CHECK(text("sys.export.status") == "Alarm log: failed - the disk is full");
    // the tags are the runtime's own: a script or a button cannot write them
    for(const char* name : { "sys.export.busy", "sys.export.status", "sys.export.error" }) CHECK(hml_runtime_owned_tag(name));

    // a stop of the runtime: the running job is told to end, the waiting one never runs, no Done is called
    go = false;
    started = false;
    ended.clear();
    std::atomic<int> second{ 0 };
    REQUIRE(log_jobs().post("c.csv", "Data log", "g", slow, [&](bool, const std::string&) { ended.push_back("c"); }));
    REQUIRE(log_jobs().post("d.csv", "Data log", "h", [&](const std::atomic<bool>&, std::string&) { second++; return true; }, [&](bool, const std::string&) { ended.push_back("d"); }));
    REQUIRE(wait_for([&] { return started.load(); }));
    log_jobs().stop();
    log_jobs().poll();
    CHECK(ended.empty());
    CHECK(second == 0);
    CHECK_FALSE(log_jobs().busy());
    CHECK(num("sys.export.busy") == 0);
    CHECK(num("sys.export.error") == 1);                         // (jobs that were dropped are not a success)
    CHECK(text("sys.export.status") == "stopped");
}

TEST_CASE("log jobs: more waiting jobs than the limit are refused as an error - sys.export.error, the status, the log (review 5, Q4)")
{
    Runtime rt;
    log_jobs().create_tags();
    log_jobs().start();
    std::atomic<bool> go{ false }, started{ false };
    std::atomic<int> ran{ 0 };
    auto slow = [&](const std::atomic<bool>& stop, std::string&) { started = true; while(!go && !stop) sleep_ms(1); ran++; return true; };
    REQUIRE(log_jobs().post("first", "Data log", "g", slow));
    REQUIRE(wait_for([&] { return started.load(); }));
    for(size_t i = 0; i < LogJobs::kMaxWaiting; i++) REQUIRE(log_jobs().post("w" + std::to_string(i), "Data log", "g", slow));
    CHECK(num("sys.export.error") == 0);
    CHECK_FALSE(log_jobs().post("one too many", "Alarm log", "", slow));
    CHECK(num("sys.export.error") == 1);
    CHECK(text("sys.export.status") == "Alarm log: failed - too many jobs are waiting");
    go = true;
    log_jobs().wait_idle();
    CHECK(ran == static_cast<int>(LogJobs::kMaxWaiting) + 1);
    // (the jobs that were taken ended well - but none of the kind that was refused: that stands, review 5 Z2; the
    // status says how the last one went and names the one that stands, review 5 Y8)
    CHECK(num("sys.export.error") == 1);
    CHECK(text("sys.export.status").find("(not written before: Alarm log)") != std::string::npos);
    REQUIRE(log_jobs().post("alarms again", "Alarm log", "", [](const std::atomic<bool>&, std::string& note) { note = "3 rows written"; return true; }));
    log_jobs().wait_idle();
    CHECK(num("sys.export.error") == 0);
    CHECK(text("sys.export.status") == "Alarm log: 3 rows written");
    log_jobs().stop();
    for(const char* lang : { "ja", "de", "zh" })
        for(const char* en : { "it is being written already", "too many jobs are waiting", "%d files written", "could not be written" }) { CAPTURE(en); CHECK(sys_text_known(en, lang)); }
}

TEST_CASE("log export: rows one by one from a snapshot, into a file that has its name only when it is whole; a stop leaves nothing")
{
    Runtime rt;
    TempDir t;
    log_jobs().create_tags();
    LogDb db("test log", "t", columns(), "name, ts");
    REQUIRE(db.open(config(t.file("t.db"))));
    for(int i = 0; i < 3000; i++) db.add(1700000000000LL + i, { "row" + std::to_string(i), static_cast<double>(i) });
    db.flush();

    std::atomic<bool> go{ false }, reached{ false };
    std::atomic<int> seen{ 0 };
    auto cells = [&](const LogRow& r, std::vector<std::string>& line) {
        if(++seen == 100) { reached = true; while(!go) sleep_ms(1); }
        line = { LogDb::format_time(r[1].i), r[2].s, r[3].str() };
    };
    const std::string out = t.file("exports/out.csv");
    log_jobs().start();
    int64_t rows = -2;
    REQUIRE(start_export("Test log", "", out, db.export_job(out, { "time", "name", "v" }, cells), [&](int64_t n) { rows = n; }));
    REQUIRE(wait_for([&] { return reached.load(); }));
    // while it is written: under another name - nobody takes the half for the whole
    CHECK(fs::exists(fs::u8path(out + ".part")));
    CHECK_FALSE(fs::exists(fs::u8path(out)));
    // the log goes on being written meanwhile (the export does not hold the database), and what comes now is not
    // in the file: it holds the rows of the moment it started
    for(int i = 0; i < 50; i++) db.add({ "late" + std::to_string(i), 0.5 });
    db.flush();
    CHECK(db.count() == 3050);
    go = true;
    log_jobs().wait_idle();
    CHECK(rows == 3000);
    CHECK(fs::exists(fs::u8path(out)));
    CHECK_FALSE(fs::exists(fs::u8path(out + ".part")));
    const std::string csv = read_all(out);
    CHECK(csv.rfind("\xEF\xBB\xBFtime,name,v\r\n", 0) == 0);
    CHECK(lines_of(csv) == 3001);
    CHECK(csv.find("late") == std::string::npos);
    CHECK(csv.find(",row2999,2999\r\n") != std::string::npos);
    CHECK(text("sys.export.status") == "Test log: 3000 rows written");
    CHECK(num("sys.export.error") == 0);

    // the runtime stops while an export runs: it ends at its next row, and neither the file nor its part is left
    go = false;
    reached = false;
    seen = 0;
    rows = -2;
    const std::string out2 = t.file("exports/stopped.csv");
    REQUIRE(start_export("Test log", "", out2, db.export_job(out2, { "time", "name", "v" }, cells), [&](int64_t n) { rows = n; }));
    REQUIRE(wait_for([&] { return reached.load(); }));
    std::thread stopper([] { log_jobs().stop(); });
    sleep_ms(20);
    go = true;
    stopper.join();
    CHECK(rows == -2);                                           // (no Done for a job that was stopped)
    CHECK_FALSE(fs::exists(fs::u8path(out2)));
    CHECK_FALSE(fs::exists(fs::u8path(out2 + ".part")));
    db.close();
}

TEST_CASE("log export: two passes of a scan see the same rows, whatever is written between them")
{
    Runtime rt;
    TempDir t;
    LogDb db("test log", "t", columns(), "name, ts");
    REQUIRE(db.open(config(t.file("t.db"))));
    for(int i = 0; i < 500; i++) db.add({ i % 2 ? "a" : "b", static_cast<double>(i) });
    int first = 0, second = 0;
    std::string err;
    CHECK(db.scan("name = ?1", { "a" }, 2, [&](int pass, const LogRow& r) {
        CHECK(r[2].s == "a");
        if(pass == 0 && first++ == 0) { for(int i = 0; i < 100; i++) db.add({ "a", 1.0 }); db.flush(); }
        if(pass == 1) second++;
        return true;
    }, &err));
    CHECK(first == 250);
    CHECK(second == 250);
    CHECK(db.count("name = ?1", { "a" }) == 350);
    db.close();
}

TEST_CASE("data log export through the action: beside the UI when the job thread runs; a tag of old rows gets its column")
{
    Runtime rt;
    TempDir t;
    std::ofstream(t.file("project.json"), std::ios::binary) << R"~({
      "tags": [ { "name": "temp", "type": "float", "init": 20 }, { "name": "name", "type": "string", "init": "=1+1" } ],
      "data_log": { "groups": [ { "name": "g", "trigger": "manual", "tags": ["temp", "name"] } ] }
    })~";
    REQUIRE(project().load(t.file("project.json")));
    project().start_logs();
    // a row of an earlier version of the project: a tag the group does not have any more
    data_log().db().add({ "g", R"({"old":7,"temp":1.5})" });
    for(int i = 0; i < 20; i++) { tags().find("temp")->set_number(20 + i, nullptr); rt.pump(); CHECK(ui().call_action("data_log.sample", "g")); }
    log_jobs().start();
    CHECK(ui().call_action("data_log.export", "g," + t.file("d.csv")));
    log_jobs().wait_idle();
    const std::string csv = read_all(t.file("d.csv"));
    CHECK(csv.find("time,temp,name,old\r\n") == 3);
    CHECK(csv.find(",1.5,,7\r\n") != std::string::npos);
    CHECK(csv.find(",39,'=1+1,\r\n") != std::string::npos);     // (a formula is made harmless, as before)
    CHECK(lines_of(csv) == 22);
    CHECK(text("sys.export.status") == "Data log g: 21 rows written");
    // a group nobody knows: said, and no file
    CHECK(ui().call_action("data_log.export", "nope," + t.file("n.csv")));
    log_jobs().wait_idle();
    CHECK_FALSE(fs::exists(t.dir / "n.csv"));
    CHECK_FALSE(fs::exists(t.dir / "n.csv.part"));
    CHECK(num("sys.export.error") == 1);
    log_jobs().stop();
    project().stop_logs();
    project().unload();
}

TEST_CASE("log database: a large log is trimmed after open(), a few thousand rows at a time, while rows are written (review 5 P7)")
{
    TempDir t;
    const std::string path = t.file("t.db");
    {
        LogDb make("test log", "t", columns(), "name, ts");
        REQUIRE(make.open(config(path)));
        make.close();
    }
    fill(path, 60000);
    LogDb db("test log", "t", columns(), "name, ts");
    REQUIRE(db.open(config(path, 1000)));
    // open() did not wait for 59 000 rows to go (11 million kept the first screen away for 37 s)
    CHECK_FALSE(db.maintained());
    db.add({ "new", 1.0 });                                      // written between two rounds, and kept
    // a stop in the middle of the trimming does not wait for it; the next start goes on
    db.close();
    REQUIRE(db.open(config(path, 1000)));
    db.wait_maintained();
    CHECK(db.count() == 1000);
    CHECK(db.count("name = ?1", { "new" }) == 1);                // the newest stay
    CHECK(db.count("name = ?1", { "row59999" }) == 1);
    CHECK(db.count("name = ?1", { "row59000" }) == 0);
    db.close();
}

TEST_SUITE("safety") {

TEST_CASE("log database: a file damaged inside is an error for an export, and is set aside when the log is opened (review 5 FR8)")
{
    TempDir t;
    const std::string path = t.file("t.db");
    {
        LogDb make("test log", "t", columns(), "name, ts");
        REQUIRE(make.open(config(path)));
        make.close();
    }
    fill(path, 3000, std::string(100, 'x'));
    damage(path);
    fs::copy_file(fs::u8path(path), fs::u8path(t.file("copy.db")));

    // an export from a second process (--export-*): it said "0 rows exported" and ended with 0
    {
        LogDb reader("test log", "t", columns(), "name, ts");
        REQUIRE(reader.open(config(t.file("copy.db")), true));
        std::string err;
        const std::string out = t.file("out.csv");
        auto cells = [](const LogRow& r, std::vector<std::string>& line) { line = { r[2].s }; };
        CHECK(reader.export_job(out, { "name" }, cells)(nullptr, &err) == -1);
        CHECK_FALSE(err.empty());
        CHECK_FALSE(fs::exists(fs::u8path(out)));
        CHECK_FALSE(fs::exists(fs::u8path(out + ".part")));
        err.clear();
        CHECK_FALSE(reader.scan("", {}, 1, [](int, const LogRow&) { return true; }, &err));
        CHECK_FALSE(err.empty());
        reader.close();
        CHECK_FALSE(has_damaged_copy(t.dir, "copy.db"));         // (a reader moves nothing)
    }

    // the runtime: the file is looked at after open() (beside the HMI), kept under another name, and a new one records
    // (a second log in the same file, as the tables of the data log: it records in the new file too)
    LogDb db("test log", "t", columns(), "name, ts"), other("second log", "u", columns(), "name, ts");
    REQUIRE(db.open(config(path)));
    REQUIRE(other.open(config(path)));
    db.add({ "after", 1.0 });
    db.wait_maintained();
    other.wait_maintained();
    // (Windows moves no file that is open: the log that found the damage waits until the other has let go of the file)
    CHECK(wait_for([&] { other.flush(); return has_damaged_copy(t.dir, "t.db"); }));
    CHECK(db.is_open());
    db.flush();
    CHECK(db.count() == 1);
    CHECK(db.query().at(0).at(2).s == "after");
    other.add({ "too", 2.0 });
    other.flush();
    CHECK(other.count() == 1);
    CHECK(LogDb::write_problem().empty());
    db.close();
    other.close();
    size_t copies = 0;
    for(const auto& e : fs::directory_iterator(t.dir)) {
        const std::string n = e.path().filename().generic_string();
        const std::string end = n.size() > 4 ? n.substr(n.size() - 4) : "";
        if(n.rfind("t.db.damaged-", 0) == 0 && end != "-wal" && end != "-shm") copies++;
    }
    CHECK(copies == 1);                                          // (set aside once, not once by each log)
    {
        sqlite3* raw = nullptr;
        REQUIRE(sqlite3_open(path.c_str(), &raw) == SQLITE_OK);
        sqlite3_stmt* st = nullptr;
        REQUIRE(sqlite3_prepare_v2(raw, "SELECT (SELECT COUNT(*) FROM t) + (SELECT COUNT(*) FROM u)", -1, &st, nullptr) == SQLITE_OK);
        REQUIRE(sqlite3_step(st) == SQLITE_ROW);
        CHECK(sqlite3_column_int(st, 0) == 2);                   // both in the file that records now
        sqlite3_finalize(st);
        sqlite3_close(raw);
    }
}

TEST_CASE("system log: a file damaged inside is an error for an export, and is set aside when it is opened (review 5 FR8)")
{
    TempDir t;
    SystemLogConfig cfg;
    cfg.enabled = true;
    cfg.path = t.file("system.db");
    {
        SystemLog log;
        REQUIRE(log.open(cfg));
        for(int i = 0; i < 3000; i++) {
            log.add(LogLevel::Warn, "system", "line " + std::to_string(i) + " " + std::string(100, 'x'));
            if(i % 500 == 499) log.flush();
        }
        log.flush();
        CHECK(log.export_csv(t.file("good.csv")) >= 3000);
        CHECK(lines_of(read_all(t.file("good.csv"))) >= 3001);
        CHECK_FALSE(fs::exists(t.dir / "good.csv.part"));
        log.close();
    }
    damage(cfg.path);
    fs::copy_file(fs::u8path(cfg.path), fs::u8path(t.file("copy.db")));
    {
        SystemLog reader;
        SystemLogConfig ro = cfg;
        ro.path = t.file("copy.db");
        REQUIRE(reader.open(ro, true));
        CHECK(reader.export_csv(t.file("out.csv")) == -1);       // (it was "0 rows", exit code 0)
        CHECK_FALSE(fs::exists(t.dir / "out.csv"));
        CHECK_FALSE(fs::exists(t.dir / "out.csv.part"));
        reader.close();
    }
    SystemLog log;
    REQUIRE(log.open(cfg));
    CHECK(wait_for([&] { return has_damaged_copy(t.dir, "system.db"); }));
    log.add(LogLevel::Warn, "system", "after");
    log.flush();
    SystemLogQuery q;
    q.text = "after";
    CHECK(log.count(q) == 1);
    log.close();
}

} // TEST_SUITE

TEST_CASE("backup to a USB memory: stopped on the way, nothing is left that looks like a backup")
{
    TempDir t;
    fs::create_directories(t.dir / "proj" / "logs");
    fs::create_directories(t.dir / "usb");
    std::ofstream(t.dir / "proj" / "project.json") << "{}";
    std::ofstream(t.dir / "proj" / "logs" / "data.db") << std::string(3 << 20, 'd');
    TransferTarget target;
    target.name = "proj";
    target.dir = (t.dir / "proj").generic_string();
    const std::atomic<bool> stop{ true };
    CHECK(transfer_backup(target, (t.dir / "usb").generic_string(), nullptr, &stop) == "stopped");
    std::error_code ec;
    CHECK(fs::is_empty(t.dir / "usb" / "hml-backup", ec));
    // not stopped: the folder has its name, and no ".part" is left
    std::string where;
    CHECK(transfer_backup(target, (t.dir / "usb").generic_string(), &where) == "");
    CHECK(fs::file_size(fs::u8path(where) / "logs" / "data.db") == (3u << 20));
    CHECK(where.find(".part") == std::string::npos);
    size_t entries = 0;
    for(const auto& e : fs::directory_iterator(t.dir / "usb" / "hml-backup")) { (void)e; entries++; }
    CHECK(entries == 1);
}

// ================================================================ review 5, Q7 - Q9: what an export leaves, yields to, and how fast it stops

TEST_CASE("log export: a .part left by a kill or a power cut is removed when the log is opened - only the names the exports make (review 5, Q7)")
{
    TempDir t;
    auto touch = [&](const char* name) { std::ofstream(fs::u8path(t.file(name)), std::ios::binary) << "half"; };
    const std::vector<std::string> ours{ "data-fast-20261206-101500.csv.part", "alarm-log-20261206-101501.csv.part", "alarm-summary-20261206-101502.csv.part",
                                         "operation-log-20261206-101503.csv.part", "system-log-20261206-101504.csv.part", "data-a-b-20261206-101505.csv.part" };
    const std::vector<std::string> not_ours{ "mine.csv.part", "notes-20261206-101500.csv.part", "data-fast-20261206-101500.csv", "data-fast-2026120-101500.csv.part",
                                             "data-fast-20261206-101500.csv.part.bak", "data--20261206-101500.csv.partx", "download.part", "alarm-log-2026x206-101500.csv.part" };
    for(const std::string& n : ours) { CAPTURE(n); CHECK(log_export_leftover_name(n)); touch(n.c_str()); }
    for(const std::string& n : not_ours) { CAPTURE(n); CHECK_FALSE(log_export_leftover_name(n)); touch(n.c_str()); }
    LogDb db("test log", "t", columns(), "name, ts");
    // (what export_path makes is what is cleaned: the two cannot drift apart)
    REQUIRE(db.open(config(t.file("t.db"))));
    for(const char* stem : { "data-fast", "alarm-log", "alarm-summary", "operation-log" }) {
        const std::string made = db.export_path(stem);
        CHECK(log_export_leftover_name(made.substr(made.find_last_of('/') + 1) + ".part"));
    }
    for(const std::string& n : ours) { CAPTURE(n); CHECK_FALSE(fs::exists(fs::u8path(t.file(n.c_str())))); }
    for(const std::string& n : not_ours) { CAPTURE(n); CHECK(fs::exists(fs::u8path(t.file(n.c_str())))); }
    // once for a folder: an export that runs when a second log of the folder is opened keeps its file
    touch("data-fast-20261206-111500.csv.part");
    LogDb other("second log", "u", columns(), "name, ts");
    REQUIRE(other.open(config(t.file("u.db"))));
    CHECK(fs::exists(fs::u8path(t.file("data-fast-20261206-111500.csv.part"))));
    // a reader (--export-*) removes nothing
    TempDir r;
    std::ofstream(fs::u8path(r.file("alarm-log-20261206-101501.csv.part")), std::ios::binary) << "half";
    { LogDb make("test log", "t", columns(), "name, ts"); }
    fs::copy_file(fs::u8path(t.file("t.db")), fs::u8path(r.file("t.db")));
    LogDb reader("test log", "t", columns(), "name, ts");
    reader.open(config(r.file("t.db")), true);
    CHECK(fs::exists(fs::u8path(r.file("alarm-log-20261206-101501.csv.part"))));
}

TEST_CASE("log export: while a damaged file waits to be set aside an export opens no connection to it - it yields, and works again after (review 5, Q8)")
{
    TempDir t;
    const std::string path = t.file("t.db");
    LogDb db("test log", "t", columns(), "name, ts");
    REQUIRE(db.open(config(path)));
    db.add({ "a", 1.0 });
    db.flush();
    auto cells = [](const LogRow& r, std::vector<std::string>& line) { line = { r[2].s }; };
    std::string err;
    log_db_aside_pending(path, true);                            // (a log of the file found it damaged and waits for the others to let go)
    CHECK(log_db_aside_pending(path));
    CHECK(db.export_job(t.file("out.csv"), { "name" }, cells)(nullptr, &err) == -1);
    CHECK(err.find("is being replaced by a new one") != std::string::npos);
    CHECK_FALSE(fs::exists(fs::u8path(t.file("out.csv"))));
    CHECK_FALSE(fs::exists(fs::u8path(t.file("out.csv.part"))));
    int rows = 0;
    CHECK_FALSE(db.scan("", {}, 1, [&](int, const LogRow&) { rows++; return true; }, &err));
    CHECK(rows == 0);
    log_db_aside_pending(path, false);
    CHECK(db.export_job(t.file("out.csv"), { "name" }, cells)(nullptr, &err) == 1);
}

TEST_CASE("log export: a stop ends a scan and a query inside one long step of the database, not at the next row (review 5, Q9)")
{
    TempDir t;
    const std::string path = t.file("t.db");
    LogDb db("test log", "t", columns(), "name, ts");
    REQUIRE(db.open(config(path)));
    db.add({ "first", 0.0 });
    db.flush();
    fill(path, 20000);
    // a WHERE that passes over every row and gives none: row() is never asked (the stop was looked at there only)
    std::atomic<bool> stop{ true };
    std::string err;
    int rows = 0;
    CHECK_FALSE(db.scan("name = 'nobody'", {}, 1, [&](int, const LogRow&) { rows++; return true; }, &err, &stop));
    CHECK(err == "stopped");
    CHECK(rows == 0);
    CHECK(LogDb::write_problem().empty());                       // (a stop is not a damaged file)
    auto cells = [](const LogRow& r, std::vector<std::string>& line) { line = { r[2].s }; };
    CHECK(db.export_job(t.file("out.csv"), { "name" }, cells, "name = 'nobody'")(&stop, &err) == -1);
    CHECK(err == "stopped");
    CHECK_FALSE(fs::exists(fs::u8path(t.file("out.csv.part"))));
    // without a stop: read to the end, as ever
    stop = false;
    CHECK(db.scan("name = 'nobody'", {}, 1, [&](int, const LogRow&) { rows++; return true; }, &err, &stop));
    CHECK(db.scan("", {}, 1, [&](int, const LogRow&) { rows++; return true; }, &err));
    CHECK(rows == 20001);
    // query() of a job that is told to stop (the alarm summary reads the whole alarm log through it)
    CHECK(db.query("", {}, 0, false).size() == 20001);
    {
        stop = true;
        LogDbStop prompt(&stop);
        CHECK(db.query("", {}, 0, false).size() < 20001);
        CHECK(db.query("name = 'nobody'", {}, 0, false).empty());
    }
    CHECK(db.query("", {}, 0, false).size() == 20001);            // (only while the LogDbStop lives)
    CHECK(LogDb::write_problem().empty());
}
