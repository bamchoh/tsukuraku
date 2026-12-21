// os/sys.hpp on Linux and macOS (the backlight: os/sys_linux.cpp, os/sys_none.cpp).
#include "os/sys.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

#include <unistd.h>

namespace hml::os {

bool local_time(std::time_t t, std::tm& out) { return localtime_r(&t, &out) != nullptr; }

bool system_settings_settable() { return true; }

std::uint64_t process_cpu_us()
{
    std::ifstream f("/proc/self/stat");
    std::string line;
    if(!std::getline(f, line)) return 0;
    const size_t p = line.rfind(')');                       // (the name may hold spaces)
    if(p == std::string::npos) return 0;
    std::istringstream in(line.substr(p + 2));
    std::string field;
    uint64_t utime = 0, stime = 0;
    for(int i = 3; i <= 15 && in >> field; i++) {          // fields 14 and 15: utime, stime (clock ticks)
        if(i == 14) utime = std::strtoull(field.c_str(), nullptr, 10);
        if(i == 15) stime = std::strtoull(field.c_str(), nullptr, 10);
    }
    const long hz = sysconf(_SC_CLK_TCK);
    return hz > 0 ? (utime + stime) * 1000000ull / static_cast<uint64_t>(hz) : 0;
}

double process_memory_mb()
{
    std::ifstream f("/proc/self/statm");
    unsigned long size = 0, resident = 0;
    if(!(f >> size >> resident)) return 0;
    return static_cast<double>(resident) * static_cast<double>(sysconf(_SC_PAGESIZE)) / (1024.0 * 1024.0);
}

} // namespace hml::os
