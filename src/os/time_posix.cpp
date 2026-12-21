// os/time.hpp on Linux and macOS.
#include "os/time.hpp"

namespace hml::os {

bool local_time(std::time_t t, std::tm& out) { return localtime_r(&t, &out) != nullptr; }

bool utc_time(std::time_t t, std::tm& out) { return gmtime_r(&t, &out) != nullptr; }

long utc_offset_s(const std::tm& local, std::time_t) { return local.tm_gmtoff; }

} // namespace hml::os
