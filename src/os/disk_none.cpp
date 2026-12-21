// os/disk.hpp: what only Linux has, on a POSIX system that is not Linux (macOS ...).
#include "os/disk.hpp"

namespace hml::os {

bool flush_to_disk(const std::filesystem::path& what, bool folder)
{
    (void)what; (void)folder;
    return true;
}

bool cap_log_file(int fd, long long max_bytes)
{
    (void)fd; (void)max_bytes;
    return false;
}

} // namespace hml::os
