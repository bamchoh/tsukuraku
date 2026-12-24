// HML runtime - declarative LVGL HMI runtime.
// The backend (SDL window / Linux fbdev / Linux DRM) is selected at build time, see platform.hpp.
//
//   hml_runtime [project.json] [--screen <name>] [--exit-after <ms>] [--screenshot <file.bmp>]
//               [--reload-after <ms>] [--click <x>,<y>,<ms>[,<hold ms>]]... [--shot-at <ms>,<file.bmp>]...
//   hml_runtime --splash [project.json] [--screenshot <file.bmp>] [--exit-after <ms>]
//   hml_runtime --export-system-log <file.csv> [project.json] [--log-level info|warn|error]
//   hml_runtime --export-data-log <file.csv> [project.json] [--group <name>]
//   hml_runtime --export-alarm-log <file.csv> [project.json]
//   hml_runtime --export-operation-log <file.csv> [project.json]
//
// --export-system-log writes the system log ("system_log" in project.json) as CSV and exits; it can be
// used while the HMI is running.
// --splash draws the boot splash (display.splash image, or the title) and exits at once, leaving
// the frame on the framebuffer and the console VT in graphics mode until the HMI starts
// (tools/rpi/hml-splash.service). On the SDL backend the window stays open for --exit-after ms.
// --click injects a pointer click at (x,y) <ms> after start (UI test automation);
// --shot-at saves a screenshot at the given time. Both may be repeated.
// --stats logs every <seconds> how busy the main loop is (passes per second, longest pass).
// --ignore-active: load the project from the command line even if an active_project file next
// to the executable names another one (see active_project.hpp).
//
// SDL: F5 = reload screens, Esc = quit.  Linux fbdev/drm: SIGHUP/SIGUSR1 = reload, SIGUSR2 = restart,
// SIGINT/SIGTERM = quit.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <random>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "retain.hpp"
#include "lvgl.h"
#include "alarm.hpp"
#include "data_log.hpp"
#include "driver.hpp"
#include "operation_log.hpp"
#include "system_log.hpp"
#include "platform.hpp"
#include "project.hpp"
#include "script.hpp"
#include "splash.hpp"
#include "system_settings.hpp"
#include "recipe.hpp"
#include "clock_tags.hpp"
#include "comm_watch.hpp"
#include "network_writes.hpp"
#include "write_tag.hpp"
#include "write_watch.hpp"
#include "window_mode.hpp"
#include "screen_saver.hpp"
#include "tag.hpp"
#include "active_project.hpp"
#include "runtime_config.hpp"
#include "health.hpp"
#include "render_stats.hpp"
#include "frame_pacer.hpp"
#include "scanner.hpp"
#include "script_pointer.hpp"
#include <nlohmann/json.hpp>
#include "check.hpp"
#include "usability.hpp"
#include "project_files.hpp"
#include <fstream>
#include "scenario.hpp"
#include "json_safe.hpp"
#include "screenshot.hpp"
#include "texts.hpp"
#include "project_archive.hpp"
#include "transfer.hpp"
#include "data_transfer.hpp"
#include "mail.hpp"
#include "upload.hpp"
#include "log_jobs.hpp"
#include "schedule.hpp"
#include "sound.hpp"
#include "vnc.hpp"
#include "deploy_service.hpp"
#include "device_state.hpp"
#include "system_access.hpp"
#include "capabilities.hpp"
#include "start_message.hpp"
#include "serial_ports.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "background_worker.hpp"
#include "util.hpp"
#include "os/proc.hpp"

namespace {

volatile bool s_quit = false;
volatile bool s_reload = false;
volatile int  s_restart = -1;      // -1 none, otherwise a hml::RestartTarget

// --check --set tag=value: the value as the tag takes it, or why it is not written ("abc" for a number; a number outside
// the limits of the tag - that was written as the nearest limit, without a word). --check draws a state and writes to
// no device, so a tag the runtime reports may be set too (sys.alarm.*, sys.datetime); a normal start's --set: write_tag
std::string set_value_problem(const hml::Tag& t, const std::string& value, hml::Value& out)
{
    // (and a fraction for an int tag - 12.7 was written as 13: Tag::from_text, the checks of every writer)
    std::string why;
    const auto v = t.from_text(value, nullptr, &why);
    if(!v) return t.name() + ": " + why + " - not written";
    out = *v;
    return "";
}

// ---- scripted pointer clicks (--click, script_pointer.hpp) and screenshots (--shot-at) ----
struct Shot { uint32_t at_ms; std::string path; bool done = false; };
constexpr int kRenderAfterStartMs = 3000;      // --render: the project's time before the first picture (run_check)
hml::ScriptPointer s_clicks;
std::vector<Shot>  s_shots;

bool file_exists(const std::string& p)
{
    return std::ifstream(p, std::ios::binary).good();
}

// The start failed: what the log said last, in a message box when started by a double click (start_message.hpp)
void fail_box(const char* what)
{
    std::string text = what;
    for(const std::string& e : hml::recent_log_errors()) text += "\n" + e;
    hml::start_message_fail("The runtime cannot start", text);
}

int usage(const char* argv0)
{
    std::fprintf(stderr, "usage: %s <project.json> [--screen <name>] [--exit-after <ms>] [--screenshot <file.png|bmp>]\n"
                         "       [--reload-after <ms>] [--click <x>,<y>,<ms>[,<hold ms>]]... [--shot-at <ms>,<file.png|bmp>]...\n"
                         "       [--stats <seconds>] [--ignore-active] [--print-config] [--lang <code>] [--set <tag>=<value>]...\n"
                         "       [--fullscreen | --window]   (a PC: full screen or a window; else as chosen at System > Display, F11 switches)\n"
                         "       [--data-dir <folder>]   (where this device keeps its keys for System > Deploy; default: keys/ next to the executable)\n"
                         "       %s <project.json> --check [--json] [--usability] [--render <screen>[+<popup>],<file.png>]... [--at <ms>] [--lang <code>] [--set <tag>=<value>]...\n"
                         "           [--time \"YYYY-MM-DD HH:MM:SS\"]   (sys.date / sys.time / sys.datetime and the times of alarms: this time, not the clock)\n"
                         "           (no window, no drivers, nothing recorded: lists what is wrong; exit code 1 if anything is. --json: as one JSON object;\n"
                         "            --user <name> / --no-user: the pictures of --render as that user of the project sees them, or nobody - no PIN;\n"
                         "            without it, as the highest level;\n"
                         "            --usability: also where the screens are hard to press or to read - advice, the exit code does not change)\n"
                         "       %s <project.json> --test <scenario.json>\n"
                         "           (no window, the PLCs' tags as memory: runs the steps - set, press, login, wait, expect - and says each; exit code 1 if one fails)\n"
                         "       %s <project.json> --capabilities | --capabilities-json\n"
                         "           (what the project can do beyond drawing screens: devices it writes to, where it sends data,\n"
                         "            ports it opens, what runs by itself. Read from its files, nothing is started)\n"
                         "       %s --list-serial-ports\n"
                         "       %s --splash <project.json> [--screenshot <file.bmp>] [--exit-after <ms>]\n"
                         "       %s --export-system-log <file.csv> <project.json> [--log-level info|warn|error]\n"
                         "       %s --export-data-log <file.csv> <project.json> [--group <name>]\n"
                         "       %s --export-alarm-log | --export-operation-log <file.csv> <project.json>\n", argv0, argv0, argv0, argv0, argv0, argv0, argv0, argv0, argv0);
    return 1;
}

// ---- --check / --render: look at a project without running it ----
// The files are checked (check.hpp), then the project is loaded and every screen is built on a
// display that exists in memory only, so that what the runtime itself complains about is seen
// too. No window, no drivers (no device is contacted), no logs, nothing written but the pictures.
struct Render { std::string screen, popup, path; };     // popup: opened over the screen ("screen+popup")
std::vector<std::string> s_check_log;
void check_log_sink(hml::LogLevel level, const std::string& msg)
{
    if(level == hml::LogLevel::Info) return;
    // (what check_project already reports, with the place)
    if(msg.rfind("bind: unknown tag", 0) == 0 || msg.rfind("unknown widget type", 0) == 0 || msg.rfind("action '", 0) == 0) return;
    if(msg.find("are for PNG only") != std::string::npos || msg.find("only files inside the project folder") != std::string::npos) return;
    // (a mistake in "write_ranges": said by check_project with the driver's place - check_drivers.cpp reads it with the
    // drivers' own function; a row it keeps from being written is said here)
    if(msg.find(": write_ranges") != std::string::npos && msg.find("is not written") == std::string::npos) return;
    // (a setting of a driver outside its range: said by check_project with the driver's place - a problem for an
    // address, advice for a time that is brought to the nearest allowed one as it always was)
    if(msg.find(" is used (a setting outside its range)") != std::string::npos) return;
    // (the driver's old "swap_words": advice of check_project, not a problem - the project runs as it always did)
    if(msg.find("\"swap_words\" among the settings of the driver is not used") != std::string::npos) return;
    // (settings this machine keeps for a driver that the project no longer has - project.local.json - are not the
    // project's problem: a Deploy does not send them)
    if(msg.rfind("project.local.json: settings for '", 0) == 0) return;
    for(const std::string& m : s_check_log) if(m == msg) return;
    s_check_log.push_back(msg);
}

static std::filesystem::path s_check_scratch;         // where this check records (alarms, trends, recipes): thrown away at the end

int run_check(const std::string& project_path, const std::vector<Render>& renders, const std::string& lang,
              const std::vector<std::pair<std::string, std::string>>& sets, uint32_t render_at_ms, bool as_json, bool usability,
              const std::optional<std::string>& user)
{
    std::optional<hml::UsabilityPass> upass;                 // --usability (#368): where the screens are hard to press or read
    std::vector<std::string> screen_names;
    std::vector<hml::SysTagUse> sys_uses;
    std::vector<hml::CheckProblem> advice;
    std::vector<hml::CheckProblem> problems = hml::check_project(project_path, &screen_names, &sys_uses, &advice);
    hml::set_log_quiet(true);
    hml::set_log_sink(check_log_sink);
    hml::use_virtual_clock();                                // (the pictures of --render the same at every run: #800)
    bool loaded = hml::project().load(project_path);
    int rendered = 0;
    std::vector<std::string> notes, glyphs;
    std::vector<bool> written(renders.size(), false);
    if(loaded) {
        const hml::ProjectInfo& info = hml::project().info();
        lv_init();
        lv_tick_set_cb([]() -> uint32_t { return hml::millis(); });
        static std::vector<uint32_t> buf;
        buf.resize(static_cast<size_t>(info.width) * 40);
        lv_display_t* disp = lv_display_create(info.width, info.height);
        lv_display_set_buffers(disp, buf.data(), nullptr, static_cast<uint32_t>(buf.size() * 4), LV_DISPLAY_RENDER_MODE_PARTIAL);
        lv_display_set_flush_cb(disp, [](lv_display_t* d, const lv_area_t*, uint8_t*) { lv_display_flush_ready(d); });
        hml::project().apply_theme(disp);
        hml::ui().init(nullptr, hml::AppCallbacks{ [] {}, [] {}, [](hml::RestartTarget) {} });
        hml::system_settings().register_actions();
        hml::register_user_actions();
        std::vector<std::pair<std::string, std::string>> late_sets;
        for(const auto& [name, value] : sets) {
            hml::Tag* t = hml::tags().find(name);
            hml::Value v;
            // (a tag of the runtime is given its value after the logs and recipes have started: they set sys.recipe.*.written
            // and the like from what they keep, and a value given before was put back - #644)
            if(!t || name.rfind("sys.", 0) == 0) late_sets.emplace_back(name, value);
            else if(const std::string why = set_value_problem(*t, value, v); !why.empty()) notes.push_back("--set: " + why);
            else t->set(v, nullptr);
        }
        if(!lang.empty() && !hml::texts().set_language(lang)) notes.push_back("--lang: \"" + lang + "\" is not a language of the project");
        // alarms, trends and recipes as on the device, recorded into a folder that is thrown away
        std::error_code ec;
        // (a folder of this run alone: two checks at the same time - the tests of a build, the designer and a person -
        // had the same name when they started in the same millisecond, and each took the other's away when it ended)
        s_check_scratch = std::filesystem::temp_directory_path(ec) / ("hml-check-" + std::to_string(hml::LogDb::now_ms()) + "-" + std::to_string(std::random_device{}()));
        const std::filesystem::path scratch = s_check_scratch;
        std::filesystem::create_directories(scratch, ec);
        hml::project().start_logs(false, scratch.generic_u8string());
        for(const auto& [name, value] : late_sets) {
            hml::Tag* t = hml::tags().find(name);
            hml::Value v;
            if(!t) notes.push_back("--set: unknown tag \"" + name + "\"");
            else if(const std::string why = set_value_problem(*t, value, v); !why.empty()) notes.push_back("--set: " + why);
            else t->set(v, nullptr);
        }
        {   // the settings of the drivers, read by the drivers themselves (addresses ...); nothing connects
            hml::DriverRegistry reg;
            reg.register_builtins();
            reg.check(hml::project().section("drivers"));
        }
        // (--usability: the widgets are remembered with their place in the JSON as they are built - from the first one: the
        // start screen is built here, before the loop below; started later, its widgets were never looked at)
        if(usability) hml::UsabilityPass::start();
        hml::project().build_screens();
        hml::users().preview_as_highest();
        // the runtime's tags of this project exist now: a "sys." name that is not one of them is a mistake
        for(hml::CheckProblem& p : hml::unknown_sys_tags(sys_uses, [](const std::string& t) { return hml::tags().find(t) != nullptr; }))
            problems.push_back(std::move(p));
        // ... and one of a system settings page is not the project's to write
        for(hml::CheckProblem& p : hml::guarded_sys_writes(sys_uses, [](const std::string& t) { const hml::Tag* g = hml::tags().find(t); return g && g->guarded(); }))
            problems.push_back(std::move(p));
        auto settle = [&](int passes) {
            // (what the widgets that read a log asked the worker for is in before the clock moves: the same at every run)
            for(int i = 0; i < passes; i++) { hml::tags().dispatch(false); lv_timer_handler(); hml::BackgroundWorker::get().wait_idle(); hml::advance_virtual_clock(5); }
        };
        // every screen once: screens are built when they are first shown
        // characters the font has no glyph for (drawn as empty boxes): every text of "texts" in every
        // language, then what each screen shows now (texts written into the screens, in their fonts)
        const lv_font_t* theme_font = lv_obj_get_style_text_font(lv_layer_top(), LV_PART_MAIN);
        std::vector<std::string> text_misses;
        if(const hml::json* tx = hml::project().section("texts"); tx && tx->is_object()) {
            for(auto id = tx->begin(); id != tx->end(); ++id) {
                if(!id.value().is_object()) continue;
                for(auto l = id.value().begin(); l != id.value().end(); ++l) {
                    if(!l.value().is_string()) continue;
                    const std::string miss = hml::missing_glyphs(theme_font, l.value().get<std::string>());
                    if(miss.empty()) continue;
                    glyphs.push_back("project.json: texts." + id.key() + "." + l.key() + ": no glyph in the font for: " + miss);
                    text_misses.push_back(l.value().get<std::string>());
                }
            }
        }
        for(const std::string& name : screen_names) {
            if(!hml::ui().show_screen(name, "none")) s_check_log.push_back("screen '" + name + "' cannot be shown");
            settle(3);
            for(lv_obj_t* root : { lv_screen_active(), lv_layer_top() }) {
                for(const std::string& m : hml::missing_glyphs_on(root)) {
                    // (a text of "texts" is reported there, once)
                    bool known = false;
                    for(const std::string& t : text_misses) if(m.rfind("\"" + t + "\"", 0) == 0) known = true;
                    const std::string line = "screen \"" + name + "\": text " + m;
                    if(!known && std::find(glyphs.begin(), glyphs.end(), line) == glyphs.end()) glyphs.push_back(line);
                }
            }
        }
        // The pictures show the project as it runs a moment after its start, as up to 0.17.0 (the check took seconds of
        // real time): an alarm raised by an initial value waits 1.5 s (alarm.cpp kSettleMs), a log view reads its rows -
        // with the virtual clock of #824 the picture was the first 200 ms (no alarm, the log "..."; 0.18.0 check).
        // (--user / --no-user: the pictures as that user sees them; what is checked is every screen, as the highest level)
        if(user && !hml::users().enabled()) notes.push_back("--user: the project has no users");
        else if(user && !hml::users().preview_as(*user)) notes.push_back("--user: \"" + *user + "\" is not a user of the project");
        if(!renders.empty()) settle(kRenderAfterStartMs / 5);
        for(size_t ri = 0; ri < renders.size(); ri++) {
            const Render& r = renders[ri];
            while(hml::ui().close_popup()) {}
            if(!hml::project().info().start_screen.empty()) hml::ui().show_screen(hml::project().info().start_screen, "none");
            if(!hml::ui().show_screen(r.screen, "none")) { notes.push_back("--render: unknown screen \"" + r.screen + "\""); continue; }
            if(!r.popup.empty() && !hml::ui().open_popup(r.popup)) { notes.push_back("--render: \"" + r.popup + "\" is not a popup"); continue; }
            settle(std::max(1, static_cast<int>(render_at_ms / 5)));     // (animations: the picture after that time)
            lv_refr_now(disp);
            if(hml::save_screenshot(disp, r.path)) { rendered++; written[ri] = true; }
            else notes.push_back("--render: cannot write " + r.path + " (a Windows path, D:/..., not /d/...)");
        }
        if(user) hml::users().preview_as_highest();
        if(usability) {
            // every screen and popup as laid out, in the language shown; then the texts in each other language
            hml::json proj = hml::json::object();
            for(const char* k : { "display", "usability" }) if(const hml::json* s = hml::project().section(k)) proj[k] = *s;
            upass.emplace(hml::UsabilityLimits::from(proj));
            std::map<std::string, std::string> file_of;          // screen name -> its file
            if(const hml::json* scr = hml::project().section("screens"); scr && scr->is_array())
                for(const hml::json& s : *scr) {
                    if(s.is_string()) {
                        std::ifstream in(std::filesystem::u8path(hml::project_file_path(s.get<std::string>(), hml::project().info().dir, "screens")), std::ios::binary);
                        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                        const hml::json def = hml::parse_json_bounded(text, 64u << 20, true, 1024);   // (only its "name")
                        if(def.is_object()) file_of[hml::jstr(def, "name", "")] = s.get<std::string>();
                    }
                    else if(s.is_object()) file_of[hml::jstr(s, "name", "")] = "project.json";
                }
            auto each_screen = [&](const std::string& lang, bool texts_only) {
                for(const std::string& name : screen_names) {
                    while(hml::ui().close_popup()) {}
                    bool popup = false;
                    if(!hml::ui().has_screen(name, &popup)) continue;
                    if(popup) {
                        if(!hml::project().info().start_screen.empty()) hml::ui().show_screen(hml::project().info().start_screen, "none");
                        if(!hml::ui().open_popup(name)) continue;
                    }
                    else if(!hml::ui().show_screen(name, "none")) continue;
                    settle(3);
                    upass->look(name, file_of.count(name) ? file_of[name] : "", lang, texts_only);
                }
                while(hml::ui().close_popup()) {}
            };
            const std::string shown_lang = hml::texts().language();
            each_screen(hml::texts().languages().size() > 1 ? shown_lang : "", false);
            for(const std::string& l : hml::texts().languages()) {
                if(l == shown_lang || !hml::texts().set_language(l)) continue;
                hml::project().rebuild_screens();
                settle(3);
                each_screen(l, true);
            }
            if(hml::texts().language() != shown_lang) { hml::texts().set_language(shown_lang); hml::project().rebuild_screens(); }
            hml::UsabilityPass::stop();
        }
    }
    hml::set_log_sink(nullptr);
    if(loaded) {
        hml::project().stop_logs();
        std::error_code ec;
        const std::filesystem::path tmp = std::filesystem::temp_directory_path(ec);
        // this run's folder, and what a check that was killed left behind - not the folder of a check that runs now
        // (every "hml-check-*" was removed: a second check at the same time lost its logs under it, "cannot open ... data.db")
        const auto old = std::filesystem::file_time_type::clock::now() - std::chrono::minutes(30);
        for(auto it = std::filesystem::directory_iterator(tmp, ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
            const std::string n = it->path().filename().generic_u8string();
            if(n.rfind("hml-check-", 0) != 0) continue;
            std::error_code rec;
            if(it->path() == s_check_scratch || std::filesystem::last_write_time(it->path(), rec) < old) std::filesystem::remove_all(it->path(), rec);
        }
    }
    const size_t n = problems.size() + s_check_log.size() + notes.size() + glyphs.size() + ((!loaded && problems.empty()) ? 1 : 0);
    if(as_json) {
        // (--json: the same findings for a program - an AI that fixes them - one object, each finding with its parts: #635)
        hml::json items = hml::json::array();
        auto item = [&](const char* level, const char* source, const std::string& file, const std::string& where, const std::string& text, const std::string& line) {
            items.push_back(hml::json{ { "level", level }, { "source", source }, { "file", file }, { "where", where }, { "text", text }, { "line", line } });
        };
        for(const hml::CheckProblem& p : problems) item("problem", "check", p.file, p.where, p.text, p.line());
        if(!loaded && problems.empty()) item("problem", "check", "project.json", "", "cannot be loaded", "project.json: cannot be loaded");
        for(const std::string& m : s_check_log) item("problem", "runtime", "", "", m, "runtime: " + m);
        for(const std::string& m : glyphs) item("problem", "glyph", "", "", m + " (drawn as an empty box)", m + " (drawn as an empty box)");
        for(const std::string& m : notes) item("problem", "option", "", "", m, m);
        for(const hml::CheckProblem& p : advice) item("advice", "check", p.file, p.where, p.text, "advice: " + p.line());
        hml::json pictures = hml::json::array();
        for(size_t ri = 0; ri < renders.size(); ri++)
            if(written[ri]) pictures.push_back(hml::json{ { "screen", renders[ri].screen }, { "popup", renders[ri].popup }, { "file", renders[ri].path } });
        hml::json out{ { "ok", n == 0 }, { "problems", n }, { "items", items }, { "rendered", pictures } };
        if(upass) out["usability"] = hml::usability_json(*upass);
        std::printf("%s\n", hml::json_text(out, 2).c_str());
        std::fflush(nullptr);
        std::_Exit(n ? 1 : 0);
    }
    for(const hml::CheckProblem& p : problems) std::printf("%s\n", p.line().c_str());
    if(!loaded && problems.empty()) std::printf("project.json: cannot be loaded\n");
    for(const std::string& m : s_check_log) std::printf("runtime: %s\n", m.c_str());
    for(const std::string& m : glyphs) std::printf("%s (drawn as an empty box)\n", m.c_str());
    for(const std::string& m : notes) std::printf("%s\n", m.c_str());
    for(size_t ri = 0; ri < renders.size(); ri++) {           // (only the pictures that were written)
        const Render& r = renders[ri];
        if(written[ri]) std::printf("rendered: %s%s%s -> %s\n", r.screen.c_str(), r.popup.empty() ? "" : "+", r.popup.c_str(), r.path.c_str());
    }
    // (not problems: the check passes with them)
    for(const hml::CheckProblem& p : advice) std::printf("advice: %s\n", p.line().c_str());
    if(upass) for(const std::string& l : hml::usability_lines(*upass)) std::printf("%s\n", l.c_str());
    if(n) std::printf("%d problem(s)\n", static_cast<int>(n));
    else std::printf("no problems\n");
    (void)rendered;
    std::fflush(nullptr);
    std::_Exit(n ? 1 : 0);      // (nothing to save; LVGL and the stores are not torn down)
}

// --test <scenario>: the project without a window, its PLCs as memory (scenario.hpp); one line a step, then the result.
// Exit 0 when every step passed, 1 otherwise (a file that cannot be read, a project that cannot be loaded too).
static std::vector<std::string> s_test_log;           // what the runtime warned of meanwhile (a write refused ...)
int run_test(const std::string& project_path, const std::string& scenario_path)
{
    std::string text, why;
    {
        std::ifstream in(std::filesystem::u8path(scenario_path), std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        if(!in) { std::printf("FAIL %s: cannot be read\n", scenario_path.c_str()); std::fflush(nullptr); std::_Exit(1); }
        text = ss.str();
    }
    const hml::json scenario = hml::parse_json_text(text, &why);
    if(scenario.is_discarded()) { std::printf("FAIL %s: not JSON: %s\n", scenario_path.c_str(), why.c_str()); std::fflush(nullptr); std::_Exit(1); }
    hml::set_log_quiet(true);
    hml::set_log_sink([](hml::LogLevel level, const std::string& msg) {
        if(level != hml::LogLevel::Info && std::find(s_test_log.begin(), s_test_log.end(), msg) == s_test_log.end()) s_test_log.push_back(msg);
    });
    if(!hml::project().load(project_path)) {
        std::printf("FAIL %s: the project cannot be loaded\n", project_path.c_str());
        for(const std::string& m : s_test_log) std::printf("runtime: %s\n", m.c_str());
        std::fflush(nullptr);
        std::_Exit(1);
    }
    const hml::ProjectInfo& info = hml::project().info();
    lv_init();
    lv_tick_set_cb([]() -> uint32_t { return hml::millis(); });
    static std::vector<uint32_t> buf;
    buf.resize(static_cast<size_t>(info.width) * 40);
    lv_display_t* disp = lv_display_create(info.width, info.height);
    lv_display_set_buffers(disp, buf.data(), nullptr, static_cast<uint32_t>(buf.size() * 4), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, [](lv_display_t* d, const lv_area_t*, uint8_t*) { lv_display_flush_ready(d); });
    hml::project().apply_theme(disp);
    hml::ui().init(nullptr, hml::AppCallbacks{ [] {}, [] {}, [](hml::RestartTarget) {} });
    hml::system_settings().register_actions();
    hml::register_user_actions();
    // alarms, logs and recipes as on the device, recorded into a folder that is thrown away (as --check)
    std::error_code ec;
    s_check_scratch = std::filesystem::temp_directory_path(ec) / ("hml-check-" + std::to_string(hml::LogDb::now_ms()) + "-" + std::to_string(std::random_device{}()));
    std::filesystem::create_directories(s_check_scratch, ec);
    hml::project().start_logs(false, s_check_scratch.generic_u8string());
    // the PLCs as memory; no driver starts, "simulation" neither (only for a scenario that asks for it: run_scenario)
    hml::ScenarioMemory memory(hml::project().section("drivers"));
    hml::DriverRegistry none;
    hml::transfers().load(hml::project().section("transfers"), nullptr, none);
    hml::transfers().start();
    hml::project().build_screens();
    auto advance = [](uint32_t ms) {
        const uint32_t end = hml::millis() + ms;
        do {
            hml::network_writes().run();
            hml::tags().dispatch(false);
            lv_timer_handler();
            hml::tags().dispatch(false);
            if(ms) hml::sleep_ms(2);
        } while(static_cast<int32_t>(end - hml::millis()) > 0);
    };
    advance(0);
    const hml::ScenarioResult r = hml::run_scenario(scenario, advance);
    hml::set_log_sink(nullptr);
    hml::project().stop_logs();
    std::filesystem::remove_all(s_check_scratch, ec);
    const std::string name = scenario.is_object() ? hml::jstr(scenario, "name", "") : "";
    std::printf("scenario: %s%s%s\n", scenario_path.c_str(), name.empty() ? "" : " - ", name.c_str());
    for(const std::string& l : r.lines) std::printf("%s\n", l.c_str());
    for(const std::string& m : s_test_log) std::printf("runtime: %s\n", m.c_str());
    if(r.failed) std::printf("%d failed\n", r.failed);
    else std::printf("passed\n");
    std::fflush(nullptr);
    std::_Exit(r.failed ? 1 : 0);      // (nothing to save; LVGL and the stores are not torn down)
}

// --splash: draw one frame, then exit
int run_splash(lv_display_t* disp, const hml::ProjectInfo& info, const std::string& screenshot, uint32_t exit_after)
{
    hml::build_splash(disp, info);
    lv_refr_now(disp);
    if(!screenshot.empty()) hml::platform::screenshot(disp, screenshot);
    HML_INFO("splash shown (%s)", info.splash.empty() ? "title" : info.splash.c_str());
#if defined(HML_BACKEND_SDL)
    const uint32_t t0 = hml::millis(), until = exit_after ? exit_after : 2000;
    while(!s_quit && hml::millis() - t0 < until) { hml::platform::poll(); lv_timer_handler(); hml::sleep_ms(10); }
    hml::platform::deinit();
#else
    (void)exit_after;
    // No platform::deinit(): it would switch the VT back to text mode and fbcon would clear the
    // picture. The frame stays on /dev/fb0 until the HMI draws over it.
#endif
    std::fflush(nullptr);
    std::_Exit(0);
}

} // namespace

int main(int argc, char** argv)
{
    // Every line out at once, also into a pipe (the designer shows the log of the runtime it started).
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // A viewer or a designer that goes away while something is being sent to it must not end
    // the runtime (the write fails instead).
    hml::os::ignore_sigpipe();
    // a double click on Windows: no black console beside the HMI; a start that fails says why in a message box
    hml::start_message_begin(hml::start_message_cli(argc, argv));
    // hml_runtime --list-serial-ports: the serial ports of this machine, one per line:
    //   <device> TAB <stable name (Linux USB adapters) or empty> TAB <description>
    if(argc >= 2 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) { usage(argv[0]); return 0; }
    if(argc >= 2 && std::string(argv[1]) == "--version") {
        std::printf("Tsukuraku runtime %s (LVGL %d.%d.%d)\n", HML_VERSION, LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
        return 0;
    }
    if(argc >= 2 && std::string(argv[1]) == "--list-serial-ports") {
        for(const hml::SerialPortInfo& p : hml::list_serial_ports())
            std::printf("%s\t%s\t%s\n", p.device.c_str(), p.stable.c_str(), p.description.c_str());
        return 0;
    }
    // hml_runtime.json (next to the executable, or $HML_CONFIG): its "env" always (never over what is set already); its
    // project and "args" when the runtime is started without arguments - "./hml_runtime" alone starts it.
    const int argc0 = argc;
    char** const argv0 = argv;                        // (a restart starts it again as it was started)
    const hml::RuntimeConfig rcfg = hml::load_runtime_config(hml::install_dir());
    std::vector<std::string> cfg_args;
    std::vector<char*> cfg_argv;
    if(!rcfg.path.empty()) {
        const std::vector<std::string> kept = hml::apply_runtime_env(rcfg);
        const bool use_all = argc == 1;
        // (with arguments the output may be read by a program - --capabilities-json, --check: only problems, to stderr)
        for(const std::string& p : rcfg.problems) std::fprintf(stderr, "[hml WARN ] %s: %s\n", rcfg.path.c_str(), p.c_str());
        if(use_all) {
            cfg_args = rcfg.args;
            if(!rcfg.project.empty()) cfg_args.push_back(rcfg.project);
            cfg_argv.push_back(argv[0]);
            for(std::string& a : cfg_args) cfg_argv.push_back(a.data());
            cfg_argv.push_back(nullptr);
            argc = static_cast<int>(cfg_argv.size()) - 1;
            argv = cfg_argv.data();
            std::string shown;
            for(const std::string& a : cfg_args) shown += " " + a;
            HML_INFO("started as set in %s:%s", rcfg.path.c_str(), shown.empty() ? " (no project, no options)" : shown.c_str());
            for(const std::string& k : kept) HML_INFO("  %s is set already: the value of %s is not used", k.c_str(), rcfg.path.c_str());
        }
    }
    std::vector<hml::EnvDefault> env_defaults;
#if defined(HML_BACKEND_SDL)
    env_defaults = hml::default_env();
    for(const hml::EnvDefault& d : env_defaults) hml::set_env(d.name, d.value);
#endif
    if(argc0 == 1) {
        if(rcfg.path.empty()) HML_INFO("no hml_runtime.json next to the runtime: the defaults (hml_runtime --print-config shows them)");
        for(const hml::EnvDefault& d : env_defaults) HML_INFO("  %s=%s (%s)", d.name.c_str(), d.value.c_str(), d.why.c_str());
    }
    bool print_config = false;
    std::string project_path, screenshot, screen, export_log, export_level = "info";
    std::string data_dir;             // --data-dir: where this device keeps its keys (deploy without SSH); "" = <exe>/keys
    std::string export_kind, export_file, export_group;      // --export-data-log / -alarm-log / -operation-log
    uint32_t exit_after = 0, reload_after = 0, stats_s = 0;
    bool ignore_active = false;
    int  window_cmdline = -1;         // --fullscreen 1 / --window 0 (window_mode.hpp)
    bool splash = false;
    bool check = false;
    bool check_json = false;          // --check --json
    bool check_usability = false;     // --check --usability (#368)
    std::string test_file;            // --test: a scenario to run (scenario.hpp)
    int  capabilities = 0;            // --capabilities (1: for a person) / --capabilities-json (2)
    std::vector<Render> renders;
    std::string check_lang;
    uint32_t render_at_ms = 1000;     // --at: how long a screen has been shown when --render takes its picture (a log view
                                      // reads its rows in that time: at 200 it showed "..." - 0.18.0 check)
    std::vector<std::pair<std::string, std::string>> check_sets;
    std::optional<std::string> check_user;                   // --user <name>, --no-user ("")

    for(int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        if(a == "--exit-after") { const char* v = next(); if(!v) return usage(argv[0]); exit_after = static_cast<uint32_t>(std::atoi(v)); }
        else if(a == "--ignore-active") ignore_active = true;
        else if(a == "--print-config") print_config = true;
        else if(a == "--fullscreen") window_cmdline = 1;
        else if(a == "--window") window_cmdline = 0;
        else if(a == "--stats") { const char* v = next(); if(!v) return usage(argv[0]); stats_s = static_cast<uint32_t>(std::atoi(v)); }
        else if(a == "--reload-after") { const char* v = next(); if(!v) return usage(argv[0]); reload_after = static_cast<uint32_t>(std::atoi(v)); }
        else if(a == "--screenshot") { const char* v = next(); if(!v) return usage(argv[0]); screenshot = v; }
        else if(a == "--splash") splash = true;
        else if(a == "--check") check = true;
        else if(a == "--json") check_json = true;
        else if(a == "--usability") check_usability = true;
        else if(a == "--test") { const char* v = next(); if(!v) return usage(argv[0]); test_file = v; }
        else if(a == "--capabilities") capabilities = 1;
        else if(a == "--capabilities-json") capabilities = 2;
        else if(a == "--render") {
            const char* v = next();
            const std::string s = v ? v : "";
            const size_t comma = s.find(',');
            if(comma == std::string::npos || comma == 0 || comma + 1 >= s.size()) return usage(argv[0]);
            const std::string what = s.substr(0, comma);
            const size_t plus = what.find('+');
            renders.push_back({ what.substr(0, plus), plus == std::string::npos ? "" : what.substr(plus + 1), s.substr(comma + 1) });
            check = true;
        }
        else if(a == "--at") { const char* v = next(); if(!v) return usage(argv[0]); render_at_ms = static_cast<uint32_t>(std::clamp(std::atoi(v), 5, 60000)); }
        else if(a == "--lang") { const char* v = next(); if(!v) return usage(argv[0]); check_lang = v; }
        else if(a == "--user") { const char* v = next(); if(!v || !*v) return usage(argv[0]); check_user = v; }
        else if(a == "--no-user") check_user = "";
        else if(a == "--time") {
            const char* v = next();
            const std::time_t t = v ? hml::parse_local_time(v) : -1;
            if(t <= 0) { std::fprintf(stderr, "--time: \"%s\" is not YYYY-MM-DD HH:MM:SS\n", v ? v : ""); return 1; }
            hml::pin_clock(t);
            hml::set_virtual_wall_clock(static_cast<int64_t>(t) * 1000);     // (the logs: only with the virtual clock of --check)
            // the alarms at that time too: a banner or a list showed the real time of the render (#560)
            hml::alarms().set_clock([t] { return static_cast<int64_t>(t) * 1000; });
        }
        else if(a == "--set") {
            const char* v = next();
            const std::string s = v ? v : "";
            const size_t eq = s.find('=');
            if(eq == std::string::npos || eq == 0) return usage(argv[0]);
            check_sets.emplace_back(s.substr(0, eq), s.substr(eq + 1));
        }
        else if(a == "--export-system-log") { const char* v = next(); if(!v) return usage(argv[0]); export_log = v; }
        else if(a == "--export-data-log" || a == "--export-alarm-log" || a == "--export-operation-log") {
            const char* v = next();
            if(!v) return usage(argv[0]);
            export_kind = a.substr(9);
            export_file = v;
        }
        else if(a == "--group") { const char* v = next(); if(!v) return usage(argv[0]); export_group = v; }
        else if(a == "--log-level") { const char* v = next(); if(!v) return usage(argv[0]); export_level = v; }
        else if(a == "--screen") { const char* v = next(); if(!v) return usage(argv[0]); screen = v; }
        else if(a == "--data-dir") { const char* v = next(); if(!v) return usage(argv[0]); data_dir = v; }
        else if(a == "--click") {
            const char* v = next();
            hml::ScriptClick c{};
            if(!v || std::sscanf(v, "%d,%d,%u,%u", &c.x, &c.y, &c.at_ms, &c.hold_ms) < 3) { std::fprintf(stderr, "bad --click (want x,y,ms or x,y,ms,hold_ms): %s\n", v ? v : ""); return 1; }
            s_clicks.add(c);
        }
        else if(a == "--shot-at") {
            const char* v = next();
            std::string s = v ? v : "";
            size_t comma = s.find(',');
            if(comma == std::string::npos) { std::fprintf(stderr, "bad --shot-at (want ms,file): %s\n", s.c_str()); return 1; }
            s_shots.push_back({ static_cast<uint32_t>(std::atoi(s.c_str())), s.substr(comma + 1) });
        }
        else if(!a.empty() && a[0] == '-') { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return usage(argv[0]); }
        else project_path = a;
    }
    // No project named (production: "hml_runtime" alone): what the designer deployed, the only project in projects/ (both
    // in the runtime's folder, whatever the current one is), then - for development - the current folder.
    // What this device keeps about itself over a restart (device_state.hpp): in its data folder, never in a project.
    hml::device_state_set_dir(hml::device_data_dir(data_dir));
    std::string project_from = project_path.empty() ? "" : (argc0 == 1 ? rcfg.path : std::string("the command line"));
    std::vector<std::string> looked;
    if(project_path.empty()) project_path = hml::find_default_project(hml::install_dir(), &project_from, &looked);
    if(project_path.empty()) {
        for(const char* c : { "project.json", "projects/demo/project.json", "../projects/demo/project.json", "../../projects/demo/project.json" }) {
            if(file_exists(c)) { project_path = c; project_from = "the current folder"; break; }
        }
        looked.push_back("project.json, projects/demo/project.json in the current folder");
    }
    if(project_path.empty()) {
        std::fprintf(stderr, "hml_runtime: no project. Name one (hml_runtime <project.json>), deploy one from the designer, or put it "
                             "in projects/<name>/ next to the runtime. Looked at:\n");
        for(const std::string& l : looked) std::fprintf(stderr, "  %s\n", l.c_str());
        std::string text = "No project to run.\nName one (hml_runtime <project.json>), deploy one from the designer, or put it in projects/<name>/ next to the runtime.\nLooked at:";
        for(const std::string& l : looked) text += "\n  " + l;
        hml::start_message_fail("The runtime cannot start", text);
        return 2;
    }
    // What the project can do beyond drawing screens (capabilities.hpp): read from its files, nothing is started -
    // no script runs, no driver connects, no log is opened, nothing is written into the project. It is asked about a
    // project somebody else made BEFORE it is run (the designer asks when a project is opened): a project file is
    // looked at in a copy that is thrown away, not unpacked into its working folder (that replaced what Run uses).
    if(capabilities) {
        hml::ProjectCapabilities caps;
        std::string err;
        bool ok = false;
        if(hml::is_project_archive(project_path)) {
            std::error_code ec;
            const std::filesystem::path peek = std::filesystem::temp_directory_path(ec) /
                ("hml_capabilities_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" + std::to_string(std::random_device{}()));
            ok = hml::unpack_project(std::filesystem::u8path(project_path), peek, &err) && hml::project_capabilities_of((peek / "project.json").generic_u8string(), caps, &err);
            std::filesystem::remove_all(peek, ec);
        }
        else ok = hml::project_capabilities_of(project_path, caps, &err);
        if(!ok) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
        std::fputs(capabilities == 2 ? (hml::json_text(caps.to_json(), 2) + "\n").c_str() : caps.text().c_str(), stdout);
        return 0;
    }
    // A project file (<name>.hmlproj) is unpacked into its working folder and run from there
    // (project_archive.hpp). Logs and this machine's settings live in that folder.
    std::string archive_note;
    if(hml::is_project_archive(project_path)) {
        const std::filesystem::path archive = std::filesystem::u8path(project_path), work = hml::archive_work_dir(archive);
        std::string err;
        if(!hml::unpack_project(archive, work, &err)) {
            std::fprintf(stderr, "hml_runtime: %s\n", err.c_str());
            hml::start_message_fail("The runtime cannot start", "The project file cannot be opened:\n" + err);
            return 2;
        }
        archive_note = "project file '" + project_path + "' unpacked into " + work.generic_u8string();
        hml::transfer_set_archive(archive.generic_u8string());
        project_path = (work / "project.json").generic_u8string();
    }
    if((check_json || check_usability || check_user) && !check) return usage(argv[0]);          // (--json is the form of what --check prints)
    if(check) {
        if(!screen.empty() || !screenshot.empty() || !s_clicks.empty() || !s_shots.empty())
            std::fprintf(stderr, "hml_runtime: --screen, --screenshot, --click and --shot-at do nothing with --check (use --render <screen>,<file>)\n");
        hml::drivers().register_builtins();
        return run_check(project_path, renders, check_lang, check_sets, render_at_ms, check_json, check_usability, check_user);
    }
    if(!test_file.empty()) {
        hml::drivers().register_builtins();
        return run_test(project_path, test_file);
    }
    // A deployed runtime runs the project named by active_project next to it, whatever the
    // service's command line says (active_project.hpp). Not for the exports: they are asked
    // about one project by name.
    const std::string home = hml::install_dir();
    std::string active_note;
    if(!ignore_active && export_log.empty() && export_kind.empty()) {
        const std::string before = project_path;
        project_path = hml::resolve_active_project(home, project_path, &active_note);
        if(project_path != before) project_from = "active_project";
    }
    if(print_config) {
        // (in the form of hml_runtime.json: save it there and change it)
        nlohmann::ordered_json out = nlohmann::ordered_json::object(), env = nlohmann::ordered_json::object();
        out["project"] = project_path;
        for(const char* n : { "SDL_VIDEODRIVER", "DISPLAY", "WAYLAND_DISPLAY", "XDG_RUNTIME_DIR", "HML_INPUT_LOG", "HML_FBDEV", "HML_DRM", "HML_INPUT", "HML_CONSOLE" })
            if(const char* v = std::getenv(n)) env[n] = v;
        for(const auto& [n, v] : rcfg.env) if(const char* now = std::getenv(n.c_str())) env[n] = now;
        out["env"] = env;
        out["args"] = rcfg.args;
        std::printf("// what \"hml_runtime\" without arguments starts with (save as %s/hml_runtime.json to change it)\n", home.c_str());
        std::printf("// settings from: %s; the project from: %s\n", rcfg.path.empty() ? "none (defaults)" : rcfg.path.c_str(), project_from.c_str());
        for(const hml::EnvDefault& d : env_defaults) std::printf("// %s set by the runtime: %s\n", d.name.c_str(), d.why.c_str());
        std::printf("%s\n", out.dump(2, ' ', false, nlohmann::ordered_json::error_handler_t::replace).c_str());   // (a path that is not UTF-8)
        return 0;
    }

    // Capture the log from the first line on; it is written once the database is open.
    if(!splash && export_log.empty() && export_kind.empty()) hml::system_log().attach();
    hml::drivers().register_builtins();
    if(!archive_note.empty()) HML_INFO("%s", archive_note.c_str());
    if(!active_note.empty()) HML_INFO("%s", active_note.c_str());
    if(argc0 == 1 && !project_from.empty()) HML_INFO("the project: %s (from %s)", project_path.c_str(), project_from.c_str());
    if(!splash && export_log.empty() && export_kind.empty())
        if(const std::string rec = hml::transfer_recover(project_path); !rec.empty()) HML_WARN("%s", rec.c_str());
    if(!splash && export_log.empty() && export_kind.empty()) {
        // (a device that had remote viewing set before the runtime told its own project.local.json from one that came
        // with a folder: kept once, for a project in <runtime>/projects/ - device_state.hpp)
        std::error_code ec;
        const std::filesystem::path pj = std::filesystem::weakly_canonical(std::filesystem::u8path(project_path), ec);
        const std::filesystem::path projects = std::filesystem::weakly_canonical(std::filesystem::u8path(home) / "projects", ec);
        const std::string a = pj.generic_u8string(), b = projects.generic_u8string() + "/";
        hml::local_settings_adopt((pj.parent_path() / "project.local.json").u8string(), !home.empty() && a.size() > b.size() && hml::iequals(a.substr(0, b.size()), b));
    }
    if(!hml::project().load(project_path)) { fail_box("The project cannot be started:"); return 2; }
    if(!splash && export_log.empty() && export_kind.empty()) hml::note_running_project(home, project_path);
    const hml::ProjectInfo& info = hml::project().info();

    if(!export_log.empty()) {
        hml::SystemLogQuery q;
        q.min_level = hml::log_level_from_name(export_level, hml::LogLevel::Info);
        if(!hml::system_log().open(info.system_log, true)) { std::fprintf(stderr, "no system log: \"system_log\" is not enabled in %s, or nothing was recorded yet\n", project_path.c_str()); return 5; }
        int64_t n = hml::system_log().export_csv(export_log, q);
        hml::system_log().close();
        if(n < 0) return 5;
        std::printf("%lld log rows exported to %s\n", static_cast<long long>(n), export_log.c_str());
        return 0;
    }
    if(!export_kind.empty()) {
        hml::project().start_logs(true);
        int64_t n = -1;
        if(export_kind == "data-log") {
            std::vector<std::string> groups = hml::data_log().groups();
            if(export_group.empty() && groups.size() == 1) export_group = groups[0];
            if(export_group.empty()) {
                std::fprintf(stderr, "--group <name> is needed; groups:");
                for(const std::string& g : groups) std::fprintf(stderr, " %s", g.c_str());
                std::fprintf(stderr, "\n");
            }
            else n = hml::data_log().export_csv(export_group, export_file);
        }
        else if(export_kind == "alarm-log") n = hml::alarms().export_csv(export_file);
        else n = hml::operation_log().export_csv(export_file);
        hml::project().stop_logs();
        if(n < 0) return 5;
        std::printf("%lld rows exported to %s\n", static_cast<long long>(n), export_file.c_str());
        return 0;
    }
    // (not for --splash: it runs as root before the HMI and must not create the database)
    if(!splash) hml::system_log().open(info.system_log);

    lv_init();
    hml::platform::Callbacks pcb{ [] { s_reload = true; }, [] { hml::window_quit_record(); s_quit = true; },
                                  [] {
                                      HML_INFO("restart requested (SIGUSR2)");
                                      s_restart = static_cast<int>(hml::RestartTarget::App);
                                      s_quit = true;
                                  },
                                  [](bool on) { hml::window_mode_switched(on); } };
    lv_indev_t* kb = nullptr;
    lv_display_t* disp = hml::platform::init(info, pcb, &kb);
    if(!disp) { HML_ERROR("cannot initialise the '%s' display backend", hml::platform::name()); fail_box("The window cannot be opened:"); return 3; }
    if(splash) return run_splash(disp, info, screenshot, exit_after);
    hml::window_mode_bind({ [] { return hml::platform::can_fullscreen(); }, [] { return hml::platform::fullscreen(); }, [](bool on) { return hml::platform::set_fullscreen(on); },
                            [](int& x, int& y) { return hml::platform::window_position(x, y); }, [](int x, int y) { hml::platform::set_window_position(x, y); } });
    hml::window_mode_start(hml::project().local_window(), hml::project().local_overlay_path(), window_cmdline);   // (System > Display, F11)
    if(hml::window_mode_available()) {               // (System > Display was made before the display existed: made again, with "Show as")
        hml::system_settings().create_tags();
        for(const auto& s : hml::system_settings().screens(info.width, info.height)) hml::ui().replace_source(s);
    }
    if(!s_clicks.empty()) s_clicks.create();

    hml::project().apply_theme(disp);
    hml::ui().init(kb, hml::AppCallbacks{ [] { s_reload = true; }, [] { s_quit = true; },
                                          [](hml::RestartTarget t) { s_restart = static_cast<int>(t); s_quit = true; } });
    hml::system_settings().register_actions();
    hml::register_user_actions();
    // "remote": the screen in a VNC viewer
    // (who may connect is the device's: "remote" of project.local.json, System > Remote)
    hml::vnc_server().set_keys_dir(hml::device_data_dir(data_dir));     // (its certificate: the device's, as for deploy)
    hml::vnc_server().start(hml::project().section("remote"), hml::project().local_remote(), disp, info.title, hml::project().local_overlay_path());
    // projects from the designer without SSH: only when it was switched on at this device
    // (System > Deploy). Its keys and settings are the device's: --data-dir, else <exe>/keys
    hml::deploy_service().open(hml::device_data_dir(data_dir));
    hml::deploy_service().set_project_dir(info.dir);   // (what an accepted designer may ask for, to compare)
    {   // the program file a runtime sent by a designer would replace (System > Deploy > Runtime)
        const std::string exe = hml::os::program_file_name(std::filesystem::u8path(argv[0]).filename().u8string());
        const std::string dir = hml::install_dir();
        if(!dir.empty()) hml::deploy_service().set_runtime_path(dir + "/" + exe);
        // (a runtime sent by a designer: it has started; after a minute of running it is not on trial any more)
        lv_timer_t* trial = lv_timer_create([](lv_timer_t* t) { hml::deploy_runtime_trial_passed(hml::deploy_service().runtime_path()); lv_timer_delete(t); }, 60000, nullptr);
        (void)trial;
    }
    hml::deploy_service().start();
    if(const std::string& note = hml::deploy_rollback_note(); !note.empty()) HML_WARN("deploy: %s", note.c_str());
    hml::system_access().start();                    // a finger held in the corner opens the system settings
    hml::scheduler().start();
    hml::start_log_watch();                          // sys.log.error (the project was loaded before lv_init)
    hml::health_start();                             // sys.health.*
    hml::comm_watch_configure(hml::project().section("comm_warning"), hml::project().section("comm_warning_reopen_min"));
    hml::comm_watch_start();                         // "No connection" badge, greyed values, sys.comm.*
    hml::write_watch_start();                        // "Not sent" badge: a write that did not reach its device
    hml::scanner().start();                          // a reader that types (the project was loaded before lv_init)
    hml::scanner().start_devices();                  // IC card readers (PC/SC), when the project asks
    hml::sound().start();
    hml::mail().start();
    hml::retain().start();                           // retained tags are written from now on (retain.hpp)
    hml::log_jobs().start();                         // exports, the files of an upload, a backup: beside the UI (log_jobs.hpp)
    hml::uploads().start();
    hml::transfers().start();
    // pages that follow outside events; auto logout
    lv_timer_create([](lv_timer_t*) { hml::system_settings().poll(); hml::users().poll(); hml::recipes().poll(); hml::screen_saver().poll(); hml::sound().poll(); hml::mail().poll(); hml::log_jobs().poll(); hml::uploads().poll(); hml::poll_clock_tags(); hml::retain().poll(hml::millis()); }, 250, nullptr);
    // ("system_log.export" and the other actions of the logs: Project::start_logs)

    hml::project().start_drivers();
    // the heartbeats of the PLC drivers (driver.hpp): counted HERE, by the UI loop - a frozen screen stops them, and the
    // PLC notices (also for the drivers started anew by System > Driver "Apply")
    lv_timer_create([](lv_timer_t*) { hml::drivers().heartbeat_tick(hml::millis()); }, 20, nullptr);
    hml::project().start_logs();
    // --set tag=value: the one write pipeline (write_tag.hpp) - a tag the runtime reports, a value the tag does not take,
    // a row its PLC does not write are refused; so is a tag of a PLC: its driver has not read the device yet (nothing
    // is written to a device before that: driver.hpp), said in the log and by the "Not sent" sign
    for(const auto& [name, value] : check_sets) {
        if(hml::Tag* t = hml::tags().find(name)) hml::write_tag(*t, hml::WriteInput::exact(hml::Value::string(value)), { hml::WriteFrom::CommandLine });
        else HML_WARN("--set %s=%s: unknown tag", name.c_str(), value.c_str());
    }
    if(!check_lang.empty()) hml::texts().set_language(check_lang);
    hml::project().build_screens();
    if(!screen.empty()) hml::ui().show_screen(screen, "none");
    HML_INFO("running (%s backend). %s", hml::platform::name(), hml::platform::hint());
    // drawing never takes the whole main loop: touch, tags and scripts keep their time
    hml::frame_pacer().configure(hml::project().info().max_fps, hml::project().info().draw_share);
    hml::frame_pacer().attach(disp);

    const uint32_t t_start = hml::millis();
    s_clicks.set_start(t_start);
    bool shot_done = false;
    // --stats <seconds>: how busy the main loop is, logged every <seconds>. One pass of the loop
    // = tag notifications + LVGL (timers, input, drawing); while a pass runs nothing else is
    // handled, so the longest pass is the worst delay a touch or a tag change can see.
    using clock = std::chrono::steady_clock;
    struct LoopStats {
        uint32_t loops = 0, slow = 0;                 // slow: passes of 50 ms and more
        double   dispatch_us = 0, lvgl_us = 0, max_dispatch_us = 0, max_lvgl_us = 0, max_pass_us = 0;
    } stats;
    clock::time_point stats_from = clock::now();
    if(stats_s) hml::render_stats_attach(disp);            // (and what the drawing in it costs)
    hml::health_attach_display(disp);                      // (sys.health.fps)
    auto us_since = [](clock::time_point t) { return std::chrono::duration<double, std::micro>(clock::now() - t).count(); };
    while(!s_quit) {
        const clock::time_point t0 = clock::now();
        hml::platform::poll();
        hml::network_writes().run();                 // (an MQTT command, an OPC UA client's write: written here, in order)
        hml::tags().dispatch(false);
        const clock::time_point t1 = clock::now();
        uint32_t wait = lv_timer_handler();
        hml::health_note_pass(us_since(t0));
        uint32_t elapsed = hml::millis() - t_start;
        if(stats_s) {
            const double d = std::chrono::duration<double, std::micro>(t1 - t0).count(), l = us_since(t1);
            stats.loops++;
            stats.dispatch_us += d;
            stats.lvgl_us += l;
            if(d > stats.max_dispatch_us) stats.max_dispatch_us = d;
            if(l > stats.max_lvgl_us) stats.max_lvgl_us = l;
            if(d + l > stats.max_pass_us) stats.max_pass_us = d + l;
            if(d + l >= 50000) stats.slow++;
            const double span = us_since(stats_from) / 1e6;
            if(span >= stats_s) {
                HML_INFO("stats: %.1f s, %u passes (%.0f/s), busy %.0f%%, longest pass %.1f ms, %u of 50 ms or more; "
                         "tags avg %.2f max %.1f ms, lvgl avg %.2f max %.1f ms",
                         span, stats.loops, stats.loops / span, (stats.dispatch_us + stats.lvgl_us) / (span * 1e4), stats.max_pass_us / 1000, stats.slow,
                         stats.dispatch_us / stats.loops / 1000, stats.max_dispatch_us / 1000, stats.lvgl_us / stats.loops / 1000, stats.max_lvgl_us / 1000);
                HML_INFO("%s", hml::render_stats_line(hml::render_stats_take(), span, disp).c_str());
                stats = LoopStats{};
                stats_from = clock::now();
            }
        }

        if(!screenshot.empty() && !shot_done && elapsed >= (exit_after ? exit_after / 2 : 1000)) {
            lv_refr_now(disp);
            hml::platform::screenshot(disp, screenshot);
            shot_done = true;
        }
        for(Shot& s : s_shots) {
            if(!s.done && elapsed >= s.at_ms) {
                s.done = true;
                lv_refr_now(disp);
                hml::platform::screenshot(disp, s.path);
            }
        }
        if(exit_after && elapsed >= exit_after) s_quit = true;
        if(reload_after && elapsed >= reload_after) { reload_after = 0; s_reload = true; }
        if(s_reload) {
            s_reload = false;
            HML_INFO("reloading screens...");
            hml::project().build_screens();
        }
        if(wait > 10) wait = 10;
        if(wait < 1) wait = 1;
        hml::sleep_ms(wait);
    }

    HML_INFO("shutting down");
    // A button that is held now (exit by a key, a deploy, a restart): its on_release runs, and what it writes is handed
    // to the drivers, which let it go out before they stop - the PLC kept the ON otherwise (review 4, S3).
    hml::ui().release_held("the runtime stops");
    hml::tags().dispatch(false);
    hml::window_mode_stop();                         // (the window's place, when it was moved)
    hml::vnc_server().stop();
    hml::deploy_service().stop();
    hml::transfers().clear();
    hml::drivers().stop_all();
    hml::scripts().clear();
    hml::project().stop_logs();
    hml::ui().unload_all();
    hml::fonts_close();                              // (the font file: not open in the program a restart executes)
    hml::project().unload();
    lv_deinit();
    hml::tags().clear();
    hml::platform::deinit();
    hml::system_log().close();
    if(s_restart >= 0) {
        if(!hml::platform::restart(static_cast<hml::RestartTarget>(s_restart), argc0, argv0)) return 4;
    }
    return 0;
}
