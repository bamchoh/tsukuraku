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
}
