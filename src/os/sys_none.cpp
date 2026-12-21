// os/sys.hpp, the backlight, on a system that has no way known to the runtime (macOS ...).
#include "os/sys.hpp"

namespace hml::os {

bool backlight_switchable() { return false; }
bool set_backlight(bool on) { (void)on; return false; }

} // namespace hml::os
