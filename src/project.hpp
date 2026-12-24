// Project file: tags, drivers, display settings and the list of screens.
#pragma once
#include <set>
#include <string>
#include "touch_filter.hpp"
#include "lvgl.h"
#include "jsonutil.hpp"
#include "system_log.hpp"

namespace hml {

struct ProjectInfo {
    std::string path, dir, title;
    int    width = 800, height = 480;
    double zoom = 1.0;
    int    rotation = 0;            // 0, 90, 180, 270 (degrees)
    int    dpi = 130;               // theme scale (padding, radius, default sizes); 130 = LVGL default
    int    max_fps = 60;            // frames per second at most
    int    draw_share = 50;         // % of the time drawing may take at most (frame_pacer.hpp); 100 = no limit
    // Linux backends (fbdev / drm): device paths, empty = default
    std::string fbdev;              // "/dev/fb0"
    std::string drm;                // "/dev/dri/card0"
    std::string input;              // "/dev/input/eventN"; empty = auto-discover all
    std::string console;            // VT to put into graphics mode: "/dev/tty1" (default), "none" = leave alone
    // boot splash (hml_runtime --splash): image path resolved against the project dir, empty =
    // show the title; background colour (default black)
    std::string splash;
    lv_color_t  splash_bg{};
    bool touch_swap_axes = false;
    bool touch_has_calib = false;
    int  touch_calib[4] = { 0, 0, 0, 0 };   // min_x, min_y, max_x, max_y
    TouchFilterConfig touch_filter;         // steadying a panel whose readings wander (touch_filter.hpp)
    bool dark = true;
    lv_color_t  primary{}, secondary{};
    std::string start_screen;
    SystemLogConfig system_log;              // "system_log": system log database (opened by main, not by load())
};

class Project {
public:
    Project() = default;
    ~Project();
    Project(const Project&) = delete;
    Project& operator=(const Project&) = delete;
    // Parse project.json and create the tags. LVGL does not need to be initialised yet.
    bool load(const std::string& path);
    const ProjectInfo& info() const { return info_; }

    // After LVGL and the display exist: apply the theme, start the drivers.
    void apply_theme(lv_display_t* disp);
    int  start_drivers();
    // Stop every driver, re-read project.json + project.local.json and start them again
    // (system settings "Apply"). Returns the number of drivers running.
    int  restart_drivers();
    // Data log, alarms and operation log ("data_log" / "alarms" / "operation_log"): open the
    // databases and start recording; also registers their call actions (data_log.export ...).
    // With read_only nothing is recorded (export from a second process). Needs the tags, and
    // LVGL unless read_only. stop_logs() must run before the tags are cleared.
    // log_dir: where the databases go instead of the project folder (hml_runtime --check: a
    // temporary folder, so that alarms and trends work and the project is not written to).
    void start_logs(bool read_only = false, const std::string& log_dir = "");
    void stop_logs();

    // Driver configuration (overlay applied) by its overlay key, see driver_names(). nullptr if unknown.
    const json* driver_config(const std::string& key) const;
    // The same driver as project.json has it (before project.local.json is applied).
    const json* driver_base_config(const std::string& key) const;
    const json* drivers_config() const { return jget(root_, "drivers"); }
    const json* section(const char* name) const { return jget(root_, name); }   // any top-level object of project.json
    std::string local_overlay_path() const { return info_.dir + "/project.local.json"; }
    const json& root() const { return root_; }                                    // project.json as it was read
    // The folder the files of the project are named from, without a project being loaded (tests of one driver: its
    // certificates are files of that folder, as in a project).
    void set_dir(const std::string& dir) { info_.dir = dir; }
    const json* local_remote() const { return local_remote_.is_null() ? nullptr : &local_remote_; }   // "remote" of project.local.json
    const json* local_window() const { return local_window_.is_null() ? nullptr : &local_window_; }   // "window" of project.local.json (full screen)

    // Build (or rebuild) every screen from its JSON file and show the start screen
    // (or the previously shown one on a reload). Returns the number of screens built.
    int  build_screens();
    void rebuild_screens();         // after a language switch (texts.hpp)

    void unload();

private:
    std::string resolve_path(const std::string& rel, const char* what) const;
    void apply_local_overlay();        // merge project.local.json into root_ (drivers only, for now)

    ProjectInfo info_;
    json        root_;
    json        base_drivers_;         // "drivers" of project.json before the overlay
    std::set<std::string> overlay_unmatched_said_;   // keys of project.local.json that match no driver: said once a load
    json        local_users_;          // "users" of project.local.json (users edited on the device)
    json        local_screen_saver_;   // "screen_saver" of project.local.json (time changed on the device)
    json        local_sound_;          // "sound" of project.local.json (mute and volume set on the device)
    json        local_uploads_;        // "uploads" of project.local.json (the logins: set on the device)
    json        local_window_;         // "window" of project.local.json (full screen on a PC: window_mode.hpp)
    json        local_remote_;         // "remote" of project.local.json (who may connect with a VNC viewer: set on the device)
    json        local_mail_;           // "mail" of project.local.json (recipients, the password: set on the device)
    lv_timer_t* build_timer_ = nullptr; // builds the screens that are not shown yet, one at a time (build_screens)
    void        stop_build_timer();
    json        local_schedules_;      // "schedules" of project.local.json (times changed on the device)
    // the alarms of the held buttons' "held_feedback" (held_feedback.hpp) as the alarms were loaded with them, and the
    // folder they were loaded from: build_screens() loads the alarms again when the screens say otherwise now
    json        held_items_;
    std::string alarm_dir_;
    bool        alarms_live_ = false;  // start_logs() loaded them (not read only)
    void        reload_held_alarms();
};

Project& project();

// The "simulation" section: does it move anything (on, with items)? ... and as the list of drivers it runs as
bool simulation_on(const json* section);
json simulation_driver(const json& section);

// The timer that keeps sys.log.error current. Project::load starts it when LVGL runs already; main() after lv_init().
void start_log_watch();

// Every tag gets its one device from the project's "drivers" (Tag::device; data_transfer.hpp tag_devices). Each tag's
// device is replaced at once. UI thread (load, Driver Apply).
void mark_device_drivers(const json* drivers_cfg);

} // namespace hml
