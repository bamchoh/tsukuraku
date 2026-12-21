// os/sys.hpp on Windows.
#include "os/sys.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>

namespace hml::os {

bool local_time(std::time_t t, std::tm& out) { return localtime_s(&out, &t) == 0; }

bool system_settings_settable() { return false; }          // information only on the PC

std::uint64_t process_cpu_us()
{
    FILETIME c, e, k, u;
    if(!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) return 0;
    auto us = [](const FILETIME& f) { return ((static_cast<uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10; };
    return us(k) + us(u);
}

double process_memory_mb()
{
    PROCESS_MEMORY_COUNTERS pmc{};
    if(!K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) return 0;
    return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
}

bool backlight_switchable() { return false; }
bool set_backlight(bool on) { (void)on; return false; }

} // namespace hml::os
