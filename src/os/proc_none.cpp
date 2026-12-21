// os/proc.hpp: what only Linux has, on a POSIX system that is not Linux (macOS ...).
#include "os/proc.hpp"

namespace hml::os {

bool started_by_systemd() { return false; }

} // namespace hml::os
