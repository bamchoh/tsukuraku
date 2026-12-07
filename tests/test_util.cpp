#include <doctest.h>
#include "util.hpp"

#include <filesystem>
#include <fstream>
#include <string>

using namespace hml;

TEST_CASE("iequals compares ASCII case-insensitively")
{
    CHECK(iequals("abc", "ABC"));
    CHECK(iequals("Modbus_TCP", "modbus_tcp"));
    CHECK(iequals("", ""));
    CHECK_FALSE(iequals("abc", "abd"));
    CHECK_FALSE(iequals("abc", "ab"));        // different length
    CHECK_FALSE(iequals("", "a"));
    CHECK_FALSE(iequals("a b", "a_b"));

    SUBCASE("works with std::string and string_view") {
        std::string a = "Hello";
        std::string_view b = "hELLO";
        CHECK(iequals(a, b));
    }
    SUBCASE("bytes above 0x7F are compared as-is") {
        CHECK(iequals("\xC3\xA9", "\xC3\xA9"));
        CHECK_FALSE(iequals("\xC3\xA9", "\xC3\x89"));
    }
}

TEST_CASE("vformat formats like printf into a std::string")
{
    CHECK(vformat("%d-%s", 42, "x") == "42-x");
    CHECK(vformat("plain") == "plain");
    CHECK(vformat("%%") == "%");
    CHECK(vformat("%5.2f|%-4d|%04x", 3.14159, 7, 255) == " 3.14|7   |00ff");
    CHECK(vformat("%lld", 1234567890123LL) == "1234567890123");
    CHECK(vformat("%s", "") == "");

    SUBCASE("output longer than any internal buffer is not truncated") {
        std::string big(5000, 'z');
        std::string out = vformat("[%s]", big.c_str());
        CHECK(out.size() == 5002);
        CHECK(out.front() == '[');
        CHECK(out.back() == ']');
    }
    SUBCASE("embedded multibyte text passes through") {
        CHECK(vformat("%s!", "\xE6\xB8\xA9\xE5\xBA\xA6") == "\xE6\xB8\xA9\xE5\xBA\xA6!");
    }
}

TEST_CASE("millis is monotonic and sleep_ms waits at least roughly that long")
{
    uint32_t a = millis();
    uint32_t b = millis();
    CHECK(b >= a);

    uint32_t t0 = millis();
    sleep_ms(30);
    uint32_t dt = millis() - t0;
    CHECK(dt >= 20);       // generous lower bound: timer granularity differs per OS
    CHECK(dt < 5000);
}

TEST_CASE("log macros format their arguments without crashing")
{
    HML_INFO("info %d", 1);
    HML_WARN("warn %s", "x");
    HML_ERROR("error %.1f", 2.5);
    log(LogLevel::Info, std::string("plain message"));
    CHECK(true);
}

// #452: "startup scripts seem to run twice" - a startup script's warning was followed by
// "[hml WARN ] (the line above came 1 more time(s))": the count of an INFO line (a script that logs every second) that
// had repeated, printed at the level of the warning that came next. The count has the level of the line it counts.
TEST_CASE("log: a repeated line is counted, and the count is said at the level of that line, not of the line that comes next")
{
    LogRepeats r;
    using V = std::vector<std::string>;
    CHECK(r.feed(LogLevel::Warn, "script: 'p_start' is not written", 0) == V{ "[hml WARN ] script: 'p_start' is not written" });
    CHECK(r.feed(LogLevel::Info, "[script] V 1", 1000) == V{ "[hml INFO ] [script] V 1" });
    CHECK(r.feed(LogLevel::Info, "[script] V 1", 2000).empty());                  // (counted)
    CHECK(r.feed(LogLevel::Warn, "script: 'p_hi' is not written", 2500)
          == V{ "[hml INFO ] (the line above came 1 more time(s))", "[hml WARN ] script: 'p_hi' is not written" });
    CHECK(r.feed(LogLevel::Error, "x", 3000) == V{ "[hml ERROR] x" });            // (no count: nothing repeated)
    CHECK(r.feed(LogLevel::Warn, "x", 3001) == V{ "[hml WARN ] x" });             // (another level: another line)
    CHECK(r.feed(LogLevel::Warn, "x", 3002).empty());
    CHECK(r.feed(LogLevel::Warn, "x", 3002 + 600000)                            // after 10 minutes: said, and the line again
          == V{ "[hml WARN ] (the line above came 1 more time(s))", "[hml WARN ] x" });
}

#if defined(__linux__)
#include <fcntl.h>
#include <unistd.h>

TEST_CASE("the log file of a device has an upper bound: at its limit what is in it goes to <file>.1 and it starts again (review 5 FR7)")
{
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("hml_logcap_" + std::to_string(getpid()));
    fs::remove_all(dir);
    fs::create_directories(dir);
    const std::string log = (dir / "hml.log").string();
    // as the service opens it: for appending (tools/rpi/hml.service)
    const int fd = open(log.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    REQUIRE(fd >= 0);
    const std::string line = "[hml WARN ] modbus_tcp: unit 1: exception fc=0x03 code=2\n";
    for(int i = 0; i < 100; i++) REQUIRE(write(fd, line.data(), line.size()) == static_cast<ssize_t>(line.size()));
    // below the limit: nothing happens
    CHECK_FALSE(hml::cap_log_file(fd, 1 << 20));
    CHECK(fs::file_size(log) == 100 * line.size());
    CHECK_FALSE(fs::exists(log + ".1"));
    // at the limit: the file is emptied, what was in it is kept once
    CHECK(hml::cap_log_file(fd, 1024));
    CHECK(fs::file_size(log) == 0);
    CHECK(fs::file_size(log + ".1") == 100 * line.size());
    // what is written next starts the file again (it is appended to: no hole before it)
    REQUIRE(write(fd, line.data(), line.size()) == static_cast<ssize_t>(line.size()));
    CHECK(fs::file_size(log) == line.size());
    // the one before is replaced, not added to: two files at most
    for(int i = 0; i < 30; i++) REQUIRE(write(fd, line.data(), line.size()) == static_cast<ssize_t>(line.size()));
    CHECK(hml::cap_log_file(fd, 1024));
    CHECK(fs::file_size(log + ".1") == 31 * line.size());
    // a link in the place of the copy is not followed (nothing is written through it)
    fs::remove(log + ".1");
    std::ofstream(dir / "other") << "keep";
    fs::create_symlink(dir / "other", log + ".1");
    for(int i = 0; i < 30; i++) REQUIRE(write(fd, line.data(), line.size()) == static_cast<ssize_t>(line.size()));
    CHECK(hml::cap_log_file(fd, 1024));
    CHECK(fs::file_size(dir / "other") == 4);
    CHECK(fs::file_size(log) == 0);
    close(fd);
    // a file that is not appended to, a pipe, a terminal: left alone
    const int plain = open(log.c_str(), O_WRONLY | O_TRUNC);
    REQUIRE(plain >= 0);
    for(int i = 0; i < 100; i++) REQUIRE(write(plain, line.data(), line.size()) == static_cast<ssize_t>(line.size()));
    CHECK_FALSE(hml::cap_log_file(plain, 1024));
    CHECK(fs::file_size(log) == 100 * line.size());
    close(plain);
    fs::remove_all(dir);
}
#endif
