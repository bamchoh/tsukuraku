// os/time.hpp on Windows.
#include "os/time.hpp"

namespace hml::os {

bool local_time(std::time_t t, std::tm& out) { return localtime_s(&out, &t) == 0; }

bool utc_time(std::time_t t, std::tm& out) { return gmtime_s(&out, &t) == 0; }

long utc_offset_s(const std::tm& local, std::time_t t)
{
    std::tm tm = local;                                           // (_mkgmtime normalizes the fields it is given)
    return static_cast<long>(_mkgmtime(&tm) - t);
}

} // namespace hml::os
