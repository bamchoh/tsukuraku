#pragma once
// The device the runtime runs on (issue #1005, stage 3): its clock in local time, the CPU time and memory of this
// process, the backlight of its screen, and whether its clock and IP settings are changed by the runtime.
// os/sys_win.cpp (Windows), os/sys_posix.cpp (Linux and macOS); the backlight: os/sys_linux.cpp (Linux),
// os/sys_win.cpp, os/sys_none.cpp (others: none).
#include <cstdint>
#include <ctime>

namespace hml::os {

// t in local time (localtime_s / localtime_r); false when it cannot be told.
bool local_time(std::time_t t, std::tm& out);

// Whether System > Date and time and System > Network can change the clock and the IP settings (through timedatectl
// and nmcli - which may still be missing). False on Windows: they are set in Windows, the pages only show them.
bool system_settings_settable();

// CPU time of the whole process (all threads), in microseconds (0 when not known)
std::uint64_t process_cpu_us();
// the memory of the process (its working set / resident size), in MB (0 when not known)
double process_memory_mb();

// Whether the backlight of the screen can be switched by the runtime here at all (Linux: yes - set_backlight may still
// fail; elsewhere no: the screen saver only makes the screen black).
bool backlight_switchable();
// Switches the backlight: the first writable /sys/class/backlight/<x>/bl_power, else the framebuffer is blanked
// (HML_FBDEV, else /dev/fb0). False when neither worked (or backlight_switchable() is false).
bool set_backlight(bool on);

} // namespace hml::os
