// The calendar functions of the OS layer (src/os/time.hpp, issue #1005 stage 2): UTC and local time of a moment, and
// the offset of local time from UTC.
#include <doctest.h>
#include "os/time.hpp"

#include <initializer_list>

using namespace hml;

namespace {

// The seconds since 1970 of the fields of tm read as UTC (the days from the civil date, H. Hinnant).
long long fields_as_utc(const std::tm& tm)
{
    long long y = tm.tm_year + 1900;
    const unsigned m = static_cast<unsigned>(tm.tm_mon + 1), d = static_cast<unsigned>(tm.tm_mday);
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    const long long days = era * 146097 + static_cast<long long>(doe) - 719468;
    return days * 86400 + tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec;
}

} // namespace

TEST_CASE("os time: utc_time of known moments")
{
    std::tm tm{};
    REQUIRE(os::utc_time(0, tm));
    CHECK(tm.tm_year == 70);
    CHECK(tm.tm_mon == 0);
    CHECK(tm.tm_mday == 1);
    CHECK(tm.tm_hour == 0);
    CHECK(tm.tm_wday == 4);                   // a Thursday

    REQUIRE(os::utc_time(1700000000, tm));    // 2023-11-14 22:13:20 UTC
    CHECK(tm.tm_year == 123);
    CHECK(tm.tm_mon == 10);
    CHECK(tm.tm_mday == 14);
    CHECK(tm.tm_hour == 22);
    CHECK(tm.tm_min == 13);
    CHECK(tm.tm_sec == 20);
    CHECK(tm.tm_yday == 317);
}

TEST_CASE("os time: local_time and utc_offset_s agree with each other")
{
    for(std::time_t t : { std::time_t(1700000000), std::time_t(1720000000), std::time(nullptr) }) {
        std::tm local{};
        REQUIRE(os::local_time(t, local));
        const long off = os::utc_offset_s(local, t);
        CHECK(off >= -14 * 3600);
        CHECK(off <= 14 * 3600);
        CHECK(fields_as_utc(local) - static_cast<long long>(t) == off);
        // (the fields it was given stay as they were)
        std::tm again{};
        REQUIRE(os::local_time(t, again));
        CHECK(fields_as_utc(again) == fields_as_utc(local));
    }
}
