// os/sys.hpp, the backlight, on Linux.
#include "os/sys.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include <fcntl.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace hml::os {

namespace {
// the first /sys/class/backlight/<x>/bl_power (0 = on, 4 = off) that can be written
bool sysfs_backlight(bool on)
{
    std::error_code ec;
    for(const auto& e : std::filesystem::directory_iterator("/sys/class/backlight", ec)) {
        std::ofstream f(e.path() / "bl_power");
        if(!f) continue;
        f << (on ? "0" : "4");
        if(f.good()) return true;
    }
    return false;
}
// blank the framebuffer (the display controller switches the output off)
bool fb_blank(bool on)
{
    const char* dev = std::getenv("HML_FBDEV");
    int fd = ::open(dev && *dev ? dev : "/dev/fb0", O_RDWR);
    if(fd < 0) return false;
    bool ok = ::ioctl(fd, FBIOBLANK, on ? FB_BLANK_UNBLANK : FB_BLANK_POWERDOWN) == 0;
    ::close(fd);
    return ok;
}
} // namespace

bool backlight_switchable() { return true; }
bool set_backlight(bool on) { return sysfs_backlight(on) || fb_blank(on); }

} // namespace hml::os
