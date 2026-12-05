// A barcode reader or a card reader that types like a keyboard (USB HID "keyboard wedge" - most barcode readers and many
// card readers): what it reads, wherever the focus is.
//
//   "scanner": { "tag": "lot", "on_scan": [ { "action": "call", "fn": "data_log.sample", "arg": "lots" } ],
//                "gap_ms": 50, "min_length": 3, "end": "enter" }
//
// A reader types a code in a few milliseconds and ends it with Enter; a person types much slower. Characters that come
// within gap_ms of each other, at least min_length of them, ended by Enter ("end": "timeout": by a pause) are a scan.
// It goes to sys.scan.code (and "tag"), sys.scan.count counts the scans (the same code twice is seen), "on_scan" runs.
// The keys still reach a focused text field as before.
#pragma once

#include <cstdint>
#include <deque>
#include <optional>
#include <mutex>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

struct _lv_indev_t;

namespace hml {

// What makes a scan of key presses (no LVGL, no clock of its own: tested alone).
class ScanDetector {
public:
    uint32_t gap_ms = 50;
    size_t   min_length = 3;
    bool     end_enter = true;                    // false: a pause ends the code

    // A character typed at now (ms). Enter: the code, when it is one.
    std::optional<std::string> character(char32_t c, uint32_t now);
    std::optional<std::string> enter(uint32_t now);
    // "end": "timeout": the code, once the pause after it is long enough.
    std::optional<std::string> idle(uint32_t now);

private:
    std::string buf_;
    uint32_t    last_ = 0;
};

// A Linux evdev key code (as the LVGL evdev driver hands it on: code + 0xFFFF) to the character of a US layout - the layout
// readers send in. 0: not a character.
char evdev_char(int code, bool shift);
bool evdev_is_shift(int code);

class Scanner {
public:
    void configure(const nlohmann::json* cfg);    // (Project::load; null: off)
    void clear();
    bool enabled() const { return enabled_; }
    void start();                                 // (main, after lv_init) the timer that hands scans on
    void watch(_lv_indev_t* keypad);              // a Linux keyboard (evdev): its key codes are read here
    // what an evdev keypad read gave (an evdev code + 0xFFFF, or LV_KEY_ENTER)
    void key(uint32_t key, bool pressed, uint32_t now);
    // characters and Enter as the platform has them (SDL: the time the key was typed; any thread)
    void character(char32_t c, uint32_t now);
    void enter(uint32_t now);
    void poll(uint32_t now);                      // (the timer) a pause that ends a code; the scans waiting
    void deliver(const std::string& code);        // a code read whole (an IC card reader, pcsc_reader.hpp; any thread)
    void start_devices();                         // (main) the readers that are not keyboards: PC/SC
    void scanned(const std::string& code);        // the code is a scan: tags, actions

private:
    bool             enabled_ = false;
    ScanDetector     det_;
    std::string      tag_;
    nlohmann::json   on_scan_;
    bool             shift_ = false;
    uint32_t         last_key_ = 0;
    bool             last_pressed_ = false;
    void*            timer_ = nullptr;
    std::mutex       mutex_;                      // (SDL may give its events on another thread)
    std::vector<std::string> pending_;
    static constexpr size_t kMaxWaiting = 32;
    std::deque<std::string> waiting_;             // read, not looked at yet: codes that are no card are braked (users.hpp)
    int              dropped_ = 0;                // read while kMaxWaiting waited
    bool             pcsc_ = false;               // "pcsc": true - IC card readers
    bool             devices_ = false;            // the runtime runs (not --check): a project loaded again starts them too
};

Scanner& scanner();

} // namespace hml
