// A barcode or card reader that types like a keyboard (src/scanner.hpp).
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "pcsc_reader.hpp"
#include "scanner.hpp"
#include "tag.hpp"

using namespace hml;

namespace {
std::optional<std::string> type(ScanDetector& d, const std::string& s, uint32_t& t, uint32_t step)
{
    for(char c : s) { d.character(static_cast<unsigned char>(c), t); t += step; }
    return d.enter(t);
}
} // namespace

TEST_SUITE("functional suitability") {
TEST_CASE("scanner: a reader's code (fast, ended by Enter) is a scan; a person typing is not")
{
    ScanDetector d;
    uint32_t t = 1000;
    CHECK(type(d, "LOT-2026-0042", t, 3) == std::optional<std::string>("LOT-2026-0042"));   // 3 ms a character
    CHECK_FALSE(type(d, "12345", t, 120).has_value());                                       // a person: 120 ms
    CHECK_FALSE(type(d, "AB", t, 3).has_value());                                            // shorter than 3
    // a person typed one key, then a reader: the reader's code alone
    d.character('x', t);
    t += 500;
    CHECK(type(d, "4901234567894", t, 2) == std::optional<std::string>("4901234567894"));
    // Enter long after the last character: not a scan
    for(char c : std::string("ABCDEF")) d.character(static_cast<unsigned char>(c), t), t += 2;
    CHECK_FALSE(d.enter(t + 400).has_value());
}

TEST_CASE("scanner: a code ended by a pause (\"end\": \"timeout\")")
{
    ScanDetector d;
    d.end_enter = false;
    uint32_t t = 0;
    for(char c : std::string("CARD0042")) d.character(static_cast<unsigned char>(c), t), t += 4;
    CHECK_FALSE(d.idle(t + 10).has_value());                     // (not yet: still within the gap)
    CHECK(d.idle(t + 200) == std::optional<std::string>("CARD0042"));
    CHECK_FALSE(d.idle(t + 400).has_value());                    // (once)
}

TEST_CASE("scanner: Linux key codes to the characters of a US layout, with shift")
{
    CHECK(evdev_char(30, false) == 'a');                        // KEY_A
    CHECK(evdev_char(30, true) == 'A');
    CHECK(evdev_char(2, false) == '1');                         // KEY_1
    CHECK(evdev_char(11, false) == '0');                        // KEY_0
    CHECK(evdev_char(12, false) == '-');                        // KEY_MINUS
    CHECK(evdev_char(52, false) == '.');                        // KEY_DOT
    CHECK(evdev_char(57, false) == ' ');                        // KEY_SPACE
    CHECK(evdev_char(79, false) == '1');                        // KEY_KP1
    CHECK(evdev_char(28, false) == 0);                          // KEY_ENTER: not a character
    CHECK(evdev_is_shift(42));
    CHECK(evdev_is_shift(54));
}

TEST_CASE("scanner: from the keys of a Linux keyboard to the tags - shift held for capitals")
{
    hmltest::Runtime rt;
    rt.tag("lot", TagType::String, 0);
    const nlohmann::json cfg = nlohmann::json::parse(R"({ "tag": "lot", "on_scan": [ { "action": "set", "tag": "lot", "value": "seen" } ] })");
    scanner().configure(&cfg);
    REQUIRE(scanner().enabled());
    auto press = [](int code, uint32_t t) { scanner().key(static_cast<uint32_t>(code) + 0xFFFF, true, t); scanner().key(static_cast<uint32_t>(code) + 0xFFFF, false, t); };
    uint32_t t = 5000;
    scanner().key(42 + 0xFFFF, true, t);                        // shift down
    press(38, t++); press(24, t++); press(20, t++);              // L O T
    scanner().key(42 + 0xFFFF, false, t);                       // shift up
    press(12, t++); press(5, t++); press(3, t++);                // - 4 2
    scanner().key(10 /* LV_KEY_ENTER */, true, t);
    scanner().key(10, false, t);
    scanner().poll(t);
    CHECK(tags().find("sys.scan.code")->get().str == "LOT-42");
    CHECK(tags().find("sys.scan.count")->get_number() == 1);
    CHECK(tags().find("lot")->get().str == "seen");          // the tag got the code, then on_scan ran
    // the same code again: counted again
    for(int code : { 38, 24, 20 }) press(code, t++);
    scanner().key(10, true, t);
    scanner().key(10, false, t);
    scanner().poll(t);
    CHECK(tags().find("sys.scan.count")->get_number() == 2);
    scanner().clear();
    CHECK_FALSE(scanner().enabled());
}
}

TEST_SUITE("functional suitability") {
TEST_CASE("pcsc: the number in the answer to Get Data (UID, then 90 00) - upper-case hex; an error is no number")
{
    const uint8_t felica[] = { 0x01, 0x2E, 0x4C, 0xD3, 0x2A, 0x1B, 0x09, 0x7F, 0x90, 0x00 };
    CHECK(pcsc_uid_hex(felica, sizeof(felica)) == "012E4CD32A1B097F");
    const uint8_t mifare[] = { 0x04, 0xA1, 0xB2, 0xC3, 0x90, 0x00 };
    CHECK(pcsc_uid_hex(mifare, sizeof(mifare)) == "04A1B2C3");
    const uint8_t error[] = { 0x6A, 0x81 };
    CHECK(pcsc_uid_hex(error, sizeof(error)).empty());
    const uint8_t only_ok[] = { 0x90, 0x00 };
    CHECK(pcsc_uid_hex(only_ok, sizeof(only_ok)).empty());
}

TEST_CASE("pcsc: a number from an IC card reader takes the scanner's way - a user's card logs in, another number is a scan")
{
    hmltest::Runtime rt;
    const nlohmann::json cfg = nlohmann::json::parse(R"({ "pcsc": true })");
    scanner().configure(&cfg);
    scanner().deliver("012E4CD32A1B097F");                       // (from the reader's thread)
    scanner().poll(0);
    CHECK(tags().find("sys.scan.code")->get().str == "012E4CD32A1B097F");
    scanner().clear();
}
}
