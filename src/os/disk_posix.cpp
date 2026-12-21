// os/disk.hpp on Linux and macOS.
#include "os/disk.hpp"

#include <unistd.h>

namespace hml::os {

void sync_all() { ::sync(); }

bool removable_drive_roots(std::vector<std::string>& out)
{
    (void)out;
    return false;
}

const bool mounts_usb_itself = true;

} // namespace hml::os
