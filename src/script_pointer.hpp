#pragma once
// Scripted pointer clicks (hml_runtime --click x,y,ms[,hold_ms]): a pointer input device that presses at (x,y) <ms>
// after start and releases again - UI test automation (tools/compare, the smoke tests).
//
// LVGL reads an input device once per pass of the main loop, and a pass can come late (a stall: a big screen drawn,
// the machine busy). Every click is therefore pressed until LVGL has read it pressed at least twice and for its hold
// time, then released for at least one read, and only after that does the next click begin - however late the reads
// come. Without the read of the release, two clicks of one stall were one press that moved from the first button to
// the second: LVGL kept the first one pressed (press lock) and the second click was lost.
#include <cstdint>
#include <vector>
#include "lvgl.h"

namespace hml {

struct ScriptClick {
    int32_t  x = 0, y = 0;
    uint32_t at_ms = 0;        // after start
    uint32_t hold_ms = 80;     // pressed at least that long
};

class ScriptPointer {
public:
    void add(const ScriptClick& c) { clicks_.push_back(Entry{ c }); }
    bool empty() const { return clicks_.empty(); }
    // The pointer device, read on LVGL's clock (lv_tick_get); the times of the clicks count from set_start
    lv_indev_t* create();
    void set_start(uint32_t start_ms) { start_ = start_ms; }
    // What the device reports at <now> (LVGL's clock)
    void read(uint32_t now, lv_indev_data_t* data);

private:
    struct Entry {
        ScriptClick c;
        int  reads = 0;        // how often LVGL saw it pressed
        bool done = false;     // released, LVGL has read the release
    };
    std::vector<Entry> clicks_;
    Entry*   active_ = nullptr;  // pressed now (no other click begins before it is released)
    uint32_t start_ = 0;
};

} // namespace hml
