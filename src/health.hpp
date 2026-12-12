// sys.health.*: how the device itself is doing, as tags - so that a screen shows it and the MQTT driver or the OPC UA
// server sends it on like any tag (no protocol of its own). Updated every 5 s.
//
//   sys.health.uptime       s since the runtime started
//   sys.health.cpu          % of one core the runtime used (all its threads)
//   sys.health.memory       MB of memory the runtime holds (resident)
//   sys.health.disk_free    MB free on the disk of the project (the logs grow there)
//   sys.health.temperature  degrees C of the CPU (Linux, when the kernel tells it; else the tag is not made)
//   sys.health.loop_busy    % of the time the main loop was busy (tags + drawing)
//   sys.health.fps          frames drawn per second (0 while nothing on the screen changes; at most max_fps)
#pragma once

#include <cstdint>
#include <string>
#include "lvgl.h"

namespace hml {

void health_create_tags();                 // (Project::load)
void health_start();                       // the timer (main, after lv_init)
void health_note_pass(double busy_us);     // main loop: the time one pass was busy
void health_attach_display(lv_display_t* d);    // its frames count for sys.health.fps (main, once)
void health_update();                      // a sample now (the timer; tests)

// (for the tests)
double health_cpu_percent(uint64_t cpu_us, uint64_t wall_us);
double health_read_temperature(const std::string& file);    // the kernel's millidegrees; NaN when there is none

} // namespace hml
