// The date and time of the device as tags, for a clock on the screens without a script:
//   sys.date      "2026-11-22"
//   sys.time      "13:05:07"
//   sys.datetime  "2026-11-22 13:05:07"
// (local time, strings). They are created when the project is loaded and follow the clock while
// the runtime runs. Other layouts: a script with os.date writes its own string tag.
//   sys.idle_s    seconds since the screen was last touched (or a key pressed); back to 0 at a touch (#643)
#pragma once
#include <cstdint>
#include <ctime>
#include <string>

namespace hml {

// Create the tags if needed and give them the time `now` (only the tags whose text changed are set).
void update_clock_tags(std::time_t now);
// The same with the present time: called a few times a second.
void poll_clock_tags();
// sys.idle_s from the time without input, in ms (created if needed; set only when the whole seconds change).
void update_idle_tag(uint32_t inactive_ms);
// A fixed time for the tags instead of the clock (--check --time: two renders that show the same clock); 0 = the clock.
void pin_clock(std::time_t t);
// "2026-12-03 08:00:00" / "2026-12-03T08:00" (local time) -> seconds, or -1
std::time_t parse_local_time(const std::string& text);

} // namespace hml
