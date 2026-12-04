#include "window_mode.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include "util.hpp"
#include "operation_log.hpp"
#include "users.hpp"

namespace hml {
namespace {
std::string s_store;
WindowModeBackend s_be;
bool s_placed = false;                 // where the window was after the start (a place kept, or where the system put it)
int  s_start_x = 0, s_start_y = 0;
bool s_kiosk = false;                  // started in full screen (the device's setting, --fullscreen)
uint32_t s_refused_said = 0;

bool key_allowed(const char* what)
{
    if(!s_kiosk || users().allowed(users().system_level())) return true;
    const uint32_t now = millis();
    if(s_refused_said == 0 || now - s_refused_said > 10000) {       // (a key that repeats, a scanner that types Esc)
        HML_INFO("window: %s is not done: this device shows the HMI in full screen - log in as %s (or higher) first",
                 what, users().level_name(users().system_level()).c_str());
        s_refused_said = now ? now : 1;
    }
    return false;
}
}

void window_mode_bind(WindowModeBackend backend) { s_be = std::move(backend); }

void window_mode_store(json& overlay, bool fullscreen)
{
    if(fullscreen) { overlay["window"]["fullscreen"] = true; return; }
    if(overlay.is_object() && overlay.contains("window") && overlay["window"].is_object()) {
        overlay["window"].erase("fullscreen");
        if(overlay["window"].empty()) overlay.erase("window");
    }
}

void window_mode_start(const json* local, const std::string& store, int cmdline)
{
    s_store = store;
    s_placed = false;
    s_kiosk = false;
    s_refused_said = 0;
    if(!window_mode_available()) return;
    // the place kept: there again (before full screen - it goes to the display the window is on)
    if(s_be.move && local && local->is_object()) {
        const json* x = jget(*local, "x");
        const json* y = jget(*local, "y");
        if(x && y && x->is_number() && y->is_number()) s_be.move(static_cast<int>(x->get<double>()), static_cast<int>(y->get<double>()));
    }
    if(s_be.position) s_placed = s_be.position(s_start_x, s_start_y);
    const bool want = cmdline >= 0 ? cmdline == 1 : (local && local->is_object() && jbool(*local, "fullscreen", false));
    if(want) s_kiosk = s_be.set(true);
}

bool window_mode_kiosk() { return s_kiosk; }

bool window_key_f11(bool fullscreen_now)
{
    return !fullscreen_now || key_allowed("F11 (to a window)");
}

EscKey window_key_esc(bool fullscreen_now, bool editing_text)
{
    if(fullscreen_now) return EscKey::Nothing;
    if(editing_text) return EscKey::CancelEdit;
    return key_allowed("Esc (quit)") ? EscKey::Quit : EscKey::Nothing;
}

void window_quit_record() { operation_log().record("system", "runtime", "", "quit (Esc or the window closed)"); }

bool window_mode_available() { return s_be.available && s_be.fullscreen && s_be.set && s_be.available(); }
bool window_mode_fullscreen() { return window_mode_available() && s_be.fullscreen(); }

namespace {
std::string write_overlay(const std::function<void(json&)>& change)
{
    if(s_store.empty()) return "";
    json overlay = read_overlay(s_store);
    if(!overlay.is_object()) overlay = json::object();
    change(overlay);
    std::error_code ec;
    if(overlay.empty()) { std::filesystem::remove(std::filesystem::u8path(s_store), ec); return ""; }
    std::string err;
    if(!write_file_atomic(s_store, json_text(overlay, 2) + "\n", &err)) return err;
    return "";
}
std::string keep(bool fullscreen) { return write_overlay([fullscreen](json& o) { window_mode_store(o, fullscreen); }); }
} // namespace

std::string window_mode_set(bool fullscreen)
{
    if(!window_mode_available()) return "this display cannot switch to full screen";
    if(!s_be.set(fullscreen)) return "could not switch (see the log)";
    return keep(fullscreen);
}

void window_mode_switched(bool fullscreen)
{
    const std::string err = keep(fullscreen);
    if(!err.empty()) HML_WARN("window: the choice is not kept: %s", err.c_str());
}

void window_mode_stop()
{
    int x = 0, y = 0;
    if(!s_placed || !s_be.position || !s_be.position(x, y)) return;
    if(x == s_start_x && y == s_start_y) return;         // not moved: nothing written (no file for every run on a PC)
    const std::string err = write_overlay([x, y](json& o) { o["window"]["x"] = x; o["window"]["y"] = y; });
    if(!err.empty()) HML_WARN("window: its place is not kept: %s", err.c_str());
    s_start_x = x;
    s_start_y = y;
}

WindowRect window_fit(WindowRect want, const std::vector<WindowRect>& displays, WindowBorders b)
{
    if(displays.empty() || want.w <= 0 || want.h <= 0) return want;
    auto has = [](const WindowRect& d, int x, int y) { return x >= d.x && x < d.x + d.w && y >= d.y && y < d.y + d.h; };
    const WindowRect* d = nullptr;
    for(const WindowRect& r : displays) if(has(r, want.x, want.y)) { d = &r; break; }
    const bool elsewhere = d == nullptr;
    if(elsewhere) d = &displays.front();
    const int aw = std::max(1, d->w - b.left - b.right), ah = std::max(1, d->h - b.top - b.bottom);
    WindowRect out = want;
    if(out.w > aw || out.h > ah) {
        const double s = std::min(static_cast<double>(aw) / out.w, static_cast<double>(ah) / out.h);
        out.w = std::max(1, static_cast<int>(std::floor(out.w * s)));
        out.h = std::max(1, static_cast<int>(std::floor(out.h * s)));
    }
    if(elsewhere) { out.x = d->x + b.left + (aw - out.w) / 2; out.y = d->y + b.top + (ah - out.h) / 2; }
    out.x = std::clamp(out.x, d->x + b.left, d->x + b.left + aw - out.w);
    out.y = std::clamp(out.y, d->y + b.top, d->y + b.top + ah - out.h);
    return out;
}

} // namespace hml
