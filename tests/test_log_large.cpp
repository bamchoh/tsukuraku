// Logs of tens of thousands of rows, in SQLite files on the disk: a medium test (tests/CMakeLists.txt). Each is under
// a second on a desktop, and took up to 13 s now and then on a Windows runner (writing the file and the reads after it),
// more than a small test may - they were in test_log_jobs.cpp and test_log_view.cpp.
#include <doctest.h>
#include <sqlite3.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "log_query.hpp"
#include "log_view.hpp"
#include "logdb.hpp"
#include "lvgl_fixture.hpp"
#include "operation_log.hpp"
#include "ui.hpp"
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
        dir = fs::temp_directory_path() / ("hml_log_large_test_" + std::to_string(counter++) + "_" + std::to_string(static_cast<long long>(reinterpret_cast<std::uintptr_t>(this) & 0xFFFF)));
        fs::remove_all(dir);
        fs::create_directories(dir);
    }
    ~TempDir()
    {
        log_view_wait_idle();
        operation_log().clear();            // close the databases before deleting them
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    std::string file(const std::string& rel) const { return (dir / rel).generic_string(); }
};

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
void fill(const std::string& path, int rows)
{
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(path.c_str(), &db) == SQLITE_OK);
    sqlite3_exec(db, "BEGIN", nullptr, nullptr, nullptr);
    sqlite3_stmt* st = nullptr;
    REQUIRE(sqlite3_prepare_v2(db, "INSERT INTO t(ts, name, v) VALUES(?1, ?2, ?3)", -1, &st, nullptr) == SQLITE_OK);
    for(int i = 0; i < rows; i++) {
        sqlite3_reset(st);
        sqlite3_bind_int64(st, 1, 1700000000000LL + i);
        const std::string name = "row" + std::to_string(i);
        sqlite3_bind_text(st, 2, name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(st, 3, i);
        REQUIRE(sqlite3_step(st) == SQLITE_DONE);
    }
    sqlite3_finalize(st);
    sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr);
    sqlite3_close(db);
}

LogViewQuery op_q(const char* text = "", int limit = 10, int offset = 0)
{
    LogViewQuery q;
    q.source = "operation"; q.text = text; q.limit = limit; q.offset = offset;
    return q;
}

// the log_view widget's page label (log_view.cpp builds the bar first, the label third from its end)
std::string page_text(lv_obj_t* view)
{
    lv_obj_t* bar = lv_obj_get_child(view, 0);
    return lv_label_get_text(lv_obj_get_child(bar, static_cast<int32_t>(lv_obj_get_child_count(bar)) - 3));
}

lv_obj_t* show_view(const char* screen, const std::string& widget_json)
{
    lv_obj_t* s = ui().build_screen(json::parse(std::string("{ \"name\": \"") + screen + "\", \"children\": [ " + widget_json + " ] }"), "");
    REQUIRE(s);
    REQUIRE(ui().show_screen(screen, "none"));
    return lv_obj_get_child(s, 0);
}

} // namespace

// ================================================================ performance efficiency

TEST_CASE("log_view: a page of a log of 100 000 rows comes quickly, also a late page and a filter")
{
    Runtime rt;
    TempDir t;
    const json cfg = json::parse(R"({ "path": "operation.db", "max_rows": 0, "retention_days": 0 })");
    REQUIRE(operation_log().load(&cfg, t.dir.generic_string()));
    const int64_t now = LogDb::now_ms();
    const int n = 100000;
    for(int i = 0; i < n; i++) {
        operation_log().db().add(now - (n - i) * 1000LL, { std::string(i % 3 ? "op" : "maint"), std::string("main"), std::string("write"), "tag" + std::to_string(i % 500), std::string("1"), std::string("2") });
        if(i % 5000 == 4999) operation_log().db().flush();        // (the queue of the writer is not endless)
    }
    operation_log().db().flush();

    auto timed = [](const LogViewQuery& q, LogViewPage& p) { const uint32_t t0 = millis(); p = log_view_fetch(q); return millis() - t0; };
    LogViewPage p;
    const uint32_t first = timed(op_q("", 20, 0), p);
    CHECK(p.total == n);
    CHECK(p.rows.size() == 20);
    const uint32_t late = timed(op_q("", 20, 90000), p);
    CHECK(p.rows.size() == 20);
    const uint32_t filtered = timed(op_q("tag499", 20, 0), p);
    CHECK(p.total == n / 500);
    LogViewQuery q = op_q("", 20, 0);
    q.days = 1;
    const uint32_t recent = timed(q, p);
    CHECK(p.total > 80000);
    MESSAGE("100 000 rows: first page " << first << " ms, page 4500 " << late << " ms, filter " << filtered << " ms, last day " << recent << " ms (worker thread)");
    // (loose: a debug build on a busy CI machine; the UI thread does not wait for any of them)
    CHECK(first < 2000);
    CHECK(late < 2000);
    CHECK(filtered < 3000);
    CHECK(recent < 2000);

    // the UI thread stays free while the widget asks: a frame is never held up by the log
    lv_obj_t* v = show_view("big", R"({ "type": "log_view", "w": 760, "h": 400, "source": "operation", "rows": 20, "refresh_ms": 0 })");
    uint32_t worst = 0;
    for(int i = 0; i < 20; i++) { const uint32_t t0 = millis(); rt.advance(100); worst = std::max(worst, millis() - t0); }
    log_view_wait_idle();
    rt.advance(300);
    CHECK(page_text(v) == "1 - 20 / 100000");
    MESSAGE("the longest step of the UI thread while the page was read: " << worst << " ms");
    CHECK(worst < 500);
    ui().unload_all();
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
