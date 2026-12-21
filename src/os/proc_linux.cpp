// os/proc.hpp: what only Linux has.
#include "os/proc.hpp"

#include <cstdlib>

namespace hml::os {

bool started_by_systemd() { return std::getenv("INVOCATION_ID") != nullptr; }

} // namespace hml::os
