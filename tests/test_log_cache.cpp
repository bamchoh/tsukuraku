// The page cache of every log connection has a size of its own (#727): SQLite's default (2000 KiB per connection) was
// filled bit by bit as a data log grew - the runtime on a Raspberry Pi grew about 0.9 MB a day.
#include <doctest.h>

#include "logdb.hpp"
#include "temp_dir.hpp"

using hmltest::TempDir;

using namespace hml;

TEST_CASE("logs: each connection keeps a page cache of its own known size (#727)")
{
    TempDir t;
    LogDbConfig c;
    c.enabled = true;
    c.path = (t / "t.db").string();
    c.retention_days = 0;
    c.max_rows = 0;
    for(const bool ro : { false, true }) {
        LogDb db("test log", "t", { { "v", "REAL" } });
        REQUIRE(db.open(c, ro));
        const auto rows = db.select("cache_size", "", {}, "", "pragma_cache_size()");
        REQUIRE(rows.size() == 1);
        CHECK(rows[0][0].i == -kLogDbCacheKiB);                 // (negative: KiB, not pages)
        db.close();
    }
}
