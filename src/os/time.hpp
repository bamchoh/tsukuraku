#pragma once
// The calendar functions of the operating system (issue #1005, stage 2): what differs between Windows (localtime_s,
// gmtime_s, _mkgmtime) and POSIX (localtime_r, gmtime_r, tm_gmtoff) is here and in os/time_win.cpp /
// os/time_posix.cpp (CMake picks one).
#include <ctime>

namespace hml::os {

// t as local time / as UTC, thread-safe. False when the system cannot give it; out is then what the system left in it
// (Windows: every field -1; elsewhere: unchanged).
bool local_time(std::time_t t, std::tm& out);
bool utc_time(std::time_t t, std::tm& out);

// How far local time is ahead of UTC at the moment t, in seconds; local is local_time(t). Windows: the local fields
// read as UTC, less the moment; elsewhere: tm_gmtoff of local.
long utc_offset_s(const std::tm& local, std::time_t t);

} // namespace hml::os
