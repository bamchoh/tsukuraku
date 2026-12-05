// Logging in with a card read by a reader that types (users.hpp, scanner.hpp).
#include <doctest.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "scanner.hpp"
#include "tag.hpp"
#include "users.hpp"

using namespace hml;
namespace fs = std::filesystem;

namespace {
struct Dir {
    fs::path dir = fs::temp_directory_path() / "hml_test_card_login";
    Dir() { fs::remove_all(dir); fs::create_directories(dir); }
    ~Dir() { std::error_code ec; fs::remove_all(dir, ec); }
    std::string write(const char* text) const
    {
        std::ofstream f(dir / "project.json", std::ios::binary);
        f << text;
        return (dir / "project.json").generic_string();
    }
    std::string local() const
    {
        std::ifstream f(dir / "project.local.json", std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }
};
const char* kProject = R"({
  "tags": [ { "name": "x" } ],
  "scanner": {},
  "users": { "levels": [ "Operator", "Maintenance", "Admin" ], "system_level": 3,
             "list": [ { "name": "op", "level": 1, "pin": "1111", "card": "04A1B2C3" },
                       { "name": "boss", "level": 3, "pin": "9999", "card": "04FFEE00" },
                       { "name": "tech", "level": 2, "pin": "2222" } ] },
  "screens": [ { "name": "main", "children": [] } ]
})";
std::string code() { return tags().find("sys.scan.code")->get().str; }
} // namespace

TEST_SUITE("security") {
TEST_CASE("card login: a card logs its user in and is never shown as a scan; a level above card_max_level needs the PIN")
{
    hmltest::Runtime rt;
    Dir d;
    Project p;
    REQUIRE(p.load(d.write(kProject)));
    REQUIRE(scanner().enabled());
    CHECK(users().card_max_level() == 2);                       // (one below the system settings)
    scanner().scanned("04A1B2C3");
    CHECK(users().level() == 1);
    CHECK(users().name() == "op");
    CHECK(code().empty());                                      // the card's number is not a scan
    // the admin's card: not enough (the PIN is needed)
    scanner().scanned("04FFEE00");
    CHECK(users().name() == "op");
    CHECK(code().empty());
    // a code that is nobody's card: an ordinary scan
    scanner().scanned("LOT-42");
    CHECK(code() == "LOT-42");
    p.unload();
}

TEST_CASE("card login: a card registered on the device is kept as a salted hash, not its number")
{
    hmltest::Runtime rt;
    Dir d;
    Project p;
    REQUIRE(p.load(d.write(kProject)));
    users().await_card("tech");
    CHECK(users().awaiting_card() == "tech");
    scanner().scanned("0412345678");                            // the card held to the reader
    CHECK(users().awaiting_card().empty());
    CHECK(code().empty());
    const std::string local = d.local();
    CHECK(local.find("card_hash") != std::string::npos);
    CHECK(local.find("0412345678") == std::string::npos);       // (never the number)
    users().logout();
    scanner().scanned("0412345678");
    CHECK(users().name() == "tech");
    // a card that is someone's already is refused for another; removing a card
    CHECK(users().set_card("op", "0412345678").find("already") != std::string::npos);
    CHECK(users().set_card("tech", "").empty());
    users().logout();
    scanner().scanned("0412345678");
    CHECK(users().level() == 0);
    CHECK(code() == "0412345678");                              // nobody's card now: a scan
    p.unload();
}

// (review 5 SEC4: any number of codes could be tried as cards, as fast as the reader types, without a trace -
// while five wrong PINs lock a user)
TEST_CASE("card login: codes that are nobody's card are braked - looked at one every two seconds after the first twenty; nobody is locked out")
{
    hmltest::Runtime rt;
    Dir d;
    uint32_t now = 100000;
    users().set_clock([&] { return now; }, [] { return 0u; });
    static std::vector<std::string> lines;
    lines.clear();
    Project p;
    REQUIRE(p.load(d.write(kProject)));
    set_log_sink([](LogLevel, const std::string& m) { lines.push_back(m); });
    auto count = [] { return static_cast<int>(tags().find("sys.scan.count")->get_number()); };
    auto feed = [&](int n, int from) { for(int i = 0; i < n; i++) scanner().deliver("GUESS-" + std::to_string(from + i)); scanner().poll(0); };
    // twenty at once: each is an ordinary scan, as before
    feed(Users::kCardFree, 0);
    CHECK(count() == Users::kCardFree);
    CHECK(code() == "GUESS-" + std::to_string(Users::kCardFree - 1));
    // the next ones wait - a card among them too: it is not shown as a scan, and it does not log in before its turn
    feed(5, 100);
    scanner().deliver("04A1B2C3");                              // op's card
    scanner().poll(0);
    CHECK(count() == Users::kCardFree);
    CHECK(users().level() == 0);
    // ... one every two seconds
    now += Users::kCardEveryMs;
    scanner().poll(0);
    CHECK(count() == Users::kCardFree + 1);
    now += Users::kCardEveryMs - 1;
    scanner().poll(0);
    CHECK(count() == Users::kCardFree + 1);
    // the PIN logs in meanwhile: nobody is locked out by somebody else's codes
    CHECK(users().login("tech", "2222") == Users::LoginResult::Ok);
    users().logout("test");
    // in their order: the four other codes, then the card logs its user in (and gives no tries back)
    for(int i = 0; i < 4; i++) { now += Users::kCardEveryMs; scanner().poll(0); }
    CHECK(count() == Users::kCardFree + 5);
    CHECK(users().level() == 0);
    scanner().poll(0);
    CHECK(users().level() == 0);                                // (not before its turn)
    now += Users::kCardEveryMs;
    scanner().poll(0);
    CHECK(users().name() == "op");
    CHECK(code() == "GUESS-104");                               // the card's number was never a scan
    // a card that logs in gives no tries back: the place it did not use is all there is
    feed(1, 200);
    CHECK(count() == Users::kCardFree + 6);
    feed(1, 201);
    CHECK(count() == Users::kCardFree + 6);
    // said once, without a code
    int said = 0;
    for(const std::string& l : lines) {
        if(l.find("nobody's card") != std::string::npos) said++;
        CHECK(l.find("GUESS-") == std::string::npos);
        CHECK(l.find("04A1B2C3") == std::string::npos);
    }
    CHECK(said == 1);
    // a flood: what does not fit waits no longer - dropped, and said
    for(int i = 0; i < 100; i++) scanner().deliver("FLOOD-" + std::to_string(i));
    scanner().poll(0);
    now += 400 * Users::kCardEveryMs;                           // (long after: everything that waited is looked at)
    for(int i = 0; i < 40; i++) { scanner().poll(0); now += Users::kCardEveryMs; }
    CHECK(count() <= Users::kCardFree + 5 + 1 + 32);
    set_log_sink(nullptr);
    bool dropped = false;
    for(const std::string& l : lines) dropped = dropped || l.find("code(s) were dropped") != std::string::npos;
    CHECK(dropped);
    // a reader of barcodes at its own pace is never braked: one scan every three seconds, for an hour
    users().logout("test");
    const int before = count();
    for(int i = 0; i < 1200; i++) { now += 3000; scanner().deliver("LOT-" + std::to_string(i)); scanner().poll(0); }
    CHECK(count() == before + 1200);
    p.unload();
    users().set_clock(nullptr, nullptr);
}

TEST_CASE("card login: a project without cards has nothing to guess - its scans are never braked")
{
    hmltest::Runtime rt;
    Dir d;
    Project p;
    REQUIRE(p.load(d.write(R"({ "tags": [ { "name": "x" } ], "scanner": {},
        "users": { "list": [ { "name": "op", "level": 1, "pin": "1111" } ] }, "screens": [ { "name": "main", "children": [] } ] })")));
    for(int i = 0; i < 200; i++) scanner().deliver("LOT-" + std::to_string(i));
    scanner().poll(0);
    CHECK(static_cast<int>(tags().find("sys.scan.count")->get_number()) == 200);
    p.unload();
}
}
