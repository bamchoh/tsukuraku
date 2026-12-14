// SDL2 backend (PC simulator).
#if defined(HML_BACKEND_SDL)

#include <SDL2/SDL.h>
#include "platform.hpp"
#include "screenshot.hpp"
#include "sdl_touch.hpp"
#include "scanner.hpp"
#include "util.hpp"
#include "window_mode.hpp"
#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#else
#  include <dlfcn.h>
#  include <sys/stat.h>
#  include <unistd.h>
#  include <cstdlib>
#  include <glob.h>
#endif
#include <cstring>
#include <string>
#include <vector>

namespace hml::platform {
namespace {

Callbacks s_cb;
uint32_t  s_window_id = 0;           // the runtime's window (a finger of another one is made ours: see sdl_touch.hpp)
float     s_zoom = 1.0f;
SDL_Window* s_window = nullptr;
int       s_draw_w = 0, s_draw_h = 0;      // the size of the window as the project wants it (its logical size)
bool      s_fullscreen = false;
bool      s_toggle = false;                // F11 was pressed (switched in poll(), not inside SDL's event pump)
lv_display_t* s_disp = nullptr;
bool      s_input_log = false;       // HML_INPUT_LOG=1: every touch and click in the log (to find out why a touch does nothing)
int       s_win_w = 0, s_win_h = 0;        // the window's size as a window (the project's, or smaller to fit the screen)
int       s_win_x = 0, s_win_y = 0;        // and its place (kept while it is full screen)

// the usable areas of the displays (without the task bar)
std::vector<WindowRect> usable_displays()
{
    std::vector<WindowRect> out;
    for(int i = 0; i < SDL_GetNumVideoDisplays(); i++) {
        SDL_Rect r;
        if(SDL_GetDisplayUsableBounds(i, &r) == 0 && r.w > 0 && r.h > 0) out.push_back({ r.x, r.y, r.w, r.h });
    }
    return out;
}

// The window at (x, y), its inside the project's size - or smaller, on a display that is there (window_fit)
void place_window(int x, int y)
{
    if(!s_window || s_fullscreen) return;
    WindowBorders b;
    if(SDL_GetWindowBordersSize(s_window, &b.top, &b.left, &b.bottom, &b.right) != 0 || b.top <= 0) b = { 32, 8, 8, 8 };   // (not told: as Windows 10/11)
    const WindowRect r = window_fit({ x, y, s_draw_w, s_draw_h }, usable_displays(), b);
    if(r.w != s_win_w || r.h != s_win_h) {
        SDL_SetWindowSize(s_window, r.w, r.h);
        if(r.w != s_draw_w || r.h != s_draw_h)
            HML_INFO("window: the project (%dx%d) is larger than the screen: shown at %dx%d (F11: full screen)", s_draw_w, s_draw_h, r.w, r.h);
    }
    int now_x = 0, now_y = 0;
    SDL_GetWindowPosition(s_window, &now_x, &now_y);
    if(r.x != now_x || r.y != now_y) SDL_SetWindowPosition(s_window, r.x, r.y);
    s_win_w = r.w;
    s_win_h = r.h;
    SDL_GetWindowPosition(s_window, &s_win_x, &s_win_y);
}

// Runs when SDL queues an event, before LVGL's driver polls it. Returning 0 drops the event.
int SDLCALL event_filter(void*, SDL_Event* ev)
{
    auto quit = [] { if(s_cb.quit) s_cb.quit(); return 0; };
    if(ev->type == SDL_QUIT) return quit();
    if(ev->type == SDL_WINDOWEVENT && ev->window.event == SDL_WINDOWEVENT_CLOSE) return quit();
    if(s_input_log) {
        if(ev->type == SDL_FINGERDOWN || ev->type == SDL_FINGERUP)
            HML_INFO("input: finger %s x %.3f y %.3f (part of the window) window %u, device %lld", ev->type == SDL_FINGERDOWN ? "down" : "up",
                     ev->tfinger.x, ev->tfinger.y, static_cast<unsigned>(ev->tfinger.windowID), static_cast<long long>(ev->tfinger.touchId));
        else if(ev->type == SDL_MOUSEBUTTONDOWN || ev->type == SDL_MOUSEBUTTONUP)
            HML_INFO("input: mouse button %d %s at %d,%d window %u%s", ev->button.button, ev->type == SDL_MOUSEBUTTONDOWN ? "down" : "up",
                     ev->button.x, ev->button.y, static_cast<unsigned>(ev->button.windowID), ev->button.which == SDL_TOUCH_MOUSEID ? " (made of a touch)" : "");
    }
    // (LVGL takes the new size of a window as the new size of the display: full screen would lay the project out again on
    // the whole screen. The size stays the project's; SDL scales it to the window - SIZE_CHANGED still reaches SDL's renderer)
    if(ev->type == SDL_WINDOWEVENT && ev->window.event == SDL_WINDOWEVENT_RESIZED && s_window && ev->window.windowID == s_window_id) return 0;
    if(s_window && (ev->type == SDL_FINGERDOWN || ev->type == SDL_FINGERUP || ev->type == SDL_FINGERMOTION)) {
        int w = 0, h = 0;
        SDL_GetWindowSize(s_window, &w, &h);
        sdl_letterbox_finger(*ev, w, h, s_draw_w, s_draw_h);
    }
    sdl_fix_finger(*ev, s_window_id, s_zoom);
    // a barcode or card reader that types (scanner.hpp): the characters and Enter, with the time they were typed
    if(ev->type == SDL_TEXTINPUT) {
        for(const char* p = ev->text.text; *p;) {
            const unsigned char b = static_cast<unsigned char>(*p);
            const int n = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
            char32_t c = n == 1 ? b : n == 2 ? (b & 0x1F) : n == 3 ? (b & 0x0F) : (b & 0x07);
            for(int i = 1; i < n && p[i]; i++) c = (c << 6) | (static_cast<unsigned char>(p[i]) & 0x3F);
            scanner().character(c, ev->text.timestamp);
            p += n;
        }
    }
    else if(ev->type == SDL_KEYDOWN && !ev->key.repeat && (ev->key.keysym.sym == SDLK_RETURN || ev->key.keysym.sym == SDLK_KP_ENTER))
        scanner().enter(ev->key.timestamp);
    if(ev->type == SDL_KEYDOWN) {
        if(ev->key.keysym.sym == SDLK_F5) { if(s_cb.reload) s_cb.reload(); return 0; }
        // (a device that starts in full screen: F11 to a window - and Esc after it - only for who may open the system
        // settings; window_mode.hpp)
        if(ev->key.keysym.sym == SDLK_F11 && !ev->key.repeat) { if(window_key_f11(s_fullscreen)) s_toggle = true; return 0; }
        // Esc ends the runtime only in a window on a developer's PC: never in full screen (a kiosk: the HMI would be gone with
        // its alarms by one key of a keyboard or a scanner), and not while a text field is edited (there it cancels the edit)
        if(ev->key.keysym.sym == SDLK_ESCAPE) {
            lv_group_t* g = lv_group_get_default();
            lv_obj_t* f = g ? lv_group_get_focused(g) : nullptr;
            const bool editing = f && lv_obj_check_type(f, &lv_textarea_class);
            switch(window_key_esc(s_fullscreen, editing)) {
            case EscKey::CancelEdit: lv_obj_send_event(f, LV_EVENT_CANCEL, nullptr); return 0;
            case EscKey::Quit:       return quit();
            default:                 return 0;
            }
        }
    }
    return 1;
}

// No window: say why, as far as can be told - which video drivers SDL was built with, and for Wayland whether the
// compositor's socket is there and the libraries SDL loads when it starts ("wayland not available" says none of it).
void explain_no_window()
{
    const char* err = SDL_GetError();
    HML_ERROR("SDL: %s", err && *err ? err : "(no reason given)");
    std::string drivers;
    for(int i = 0; i < SDL_GetNumVideoDrivers(); i++) { if(!drivers.empty()) drivers += ", "; drivers += SDL_GetVideoDriver(i); }
    const char* want = SDL_getenv("SDL_VIDEODRIVER");
    HML_ERROR("SDL was built with the video drivers: %s%s%s", drivers.empty() ? "(none)" : drivers.c_str(),
              want ? "; SDL_VIDEODRIVER=" : "", want ? want : "");
#ifndef _WIN32
    const bool wayland_built = drivers.find("wayland") != std::string::npos;
    const bool wayland_wanted = (want && SDL_strcasecmp(want, "wayland") == 0) || SDL_getenv("WAYLAND_DISPLAY");
    if(!wayland_wanted) return;
    if(!wayland_built) {
        HML_ERROR("this runtime has no Wayland: SDL was built without it (the build machine had no libwayland-dev, "
                  "libxkbcommon-dev, wayland-protocols); build it again there (./build.sh --sdl-builtin)");
        return;
    }
    // the socket: $WAYLAND_DISPLAY (default wayland-0) in $XDG_RUNTIME_DIR, or an absolute path
    const char* wd = SDL_getenv("WAYLAND_DISPLAY");
    const char* xdg = SDL_getenv("XDG_RUNTIME_DIR");
    const std::string name = wd && *wd ? wd : "wayland-0";
    const std::string sock = name[0] == '/' ? name : std::string(xdg ? xdg : "(XDG_RUNTIME_DIR not set)") + "/" + name;
    struct stat st{};
    if(stat(sock.c_str(), &st) != 0) {
        HML_ERROR("no Wayland socket at %s", sock.c_str());
        glob_t g{};
        if(glob("/run/user/*/wayland-*", 0, nullptr, &g) == 0)
            for(size_t i = 0; i < g.gl_pathc; i++) if(!strstr(g.gl_pathv[i], ".lock")) HML_ERROR("  there is one at %s", g.gl_pathv[i]);
        globfree(&g);
    }
    else if(!S_ISSOCK(st.st_mode)) HML_ERROR("%s is not a socket", sock.c_str());
    else if(access(sock.c_str(), R_OK | W_OK) != 0) HML_ERROR("the Wayland socket %s may not be used by this user (uid %d; it belongs to uid %d)",
                                                             sock.c_str(), static_cast<int>(getuid()), static_cast<int>(st.st_uid));
    else HML_ERROR("the Wayland socket %s is there and may be used", sock.c_str());
    // what SDL loads when Wayland starts (SDL_WAYLAND_SHARED): one missing and Wayland is "not available"
    for(const char* lib : { "libwayland-client.so.0", "libwayland-egl.so.1", "libwayland-cursor.so.0", "libxkbcommon.so.0", "libdecor-0.so.0" }) {
        void* h = dlopen(lib, RTLD_LAZY | RTLD_LOCAL);
        if(h) { dlclose(h); continue; }
        const bool optional = strstr(lib, "libdecor") != nullptr;
        HML_ERROR("%s cannot be loaded%s", lib, optional ? " (only window decorations: not needed)" : ": SDL needs it for Wayland - install it on the device");
    }
#endif
}

} // namespace

lv_display_t* init(const ProjectInfo& info, Callbacks cb, lv_indev_t** kb_out)
{
    s_cb = std::move(cb);
    // Without a window (SDL_VIDEODRIVER=dummy: the designer's preview, the smoke test) there is no
    // accelerated renderer, and LVGL 9.6 refuses to start without one: ask for SDL's software renderer.
    const char* video = SDL_getenv("SDL_VIDEODRIVER");
    if(video && SDL_strcasecmp(video, "dummy") == 0) SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    // #751: "width" / "height" are the size the screens are drawn at - after the rotation, as in the designer and in
    // --render. The window is the panel as it is mounted: turned by 90 / 270 it is the other way round (it was the
    // project's size, and the screens were drawn 320 x 480 for a 480 x 320 project: what lay beyond x 320 was gone).
    const bool turned = info.rotation == 90 || info.rotation == 270;
    lv_display_t* disp = turned ? lv_sdl_window_create(info.height, info.width) : lv_sdl_window_create(info.width, info.height);
    if(!disp) { HML_ERROR("cannot create SDL window"); explain_no_window(); return nullptr; }
    lv_sdl_window_set_title(disp, info.title.c_str());
    lv_display_set_dpi(disp, info.dpi);
    if(info.zoom > 0 && info.zoom != 1.0) lv_sdl_window_set_zoom(disp, static_cast<float>(info.zoom));
    if(info.rotation) lv_display_set_rotation(disp, static_cast<lv_display_rotation_t>(info.rotation / 90));
    lv_sdl_mouse_create();
    lv_sdl_mousewheel_create();
    lv_indev_t* kb = lv_sdl_keyboard_create();
    if(kb_out) *kb_out = kb;
    if(SDL_Window* win = lv_sdl_window_get_window(disp)) {
        s_window_id = SDL_GetWindowID(win);
        // the size the project is drawn at: scaled (proportions kept) when the window is larger - full screen
        const char* drv = SDL_GetCurrentVideoDriver();
        const bool real = drv && SDL_strcasecmp(drv, "dummy") != 0 && SDL_strcasecmp(drv, "offscreen") != 0 && SDL_strcasecmp(drv, "KMSDRM") != 0;
        SDL_GetWindowSize(win, &s_draw_w, &s_draw_h);
        if(SDL_Renderer* r = SDL_GetRenderer(win)) SDL_RenderSetLogicalSize(r, s_draw_w, s_draw_h);
        s_win_w = s_draw_w;
        s_win_h = s_draw_h;
        if(real) {
            s_window = win;
            int x = 0, y = 0;
            SDL_GetWindowPosition(win, &x, &y);
            place_window(x, y);                     // (larger than the screen: smaller, the title bar on the screen)
        }
    }
    s_disp = disp;
    s_zoom = lv_sdl_window_get_zoom(disp);
    const char* log = SDL_getenv("HML_INPUT_LOG");
    s_input_log = log && *log && *log != '0';
    // what SDL found: a touch that does nothing is often a touch screen SDL does not see (or sees as a mouse)
    const int touches = SDL_GetNumTouchDevices();
    HML_INFO("SDL video driver %s, %d touch device(s)%s", SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?", touches,
             s_input_log ? "; HML_INPUT_LOG: touches and clicks are logged" : "");
    for(int i = 0; i < touches; i++) {
        const SDL_TouchID id = SDL_GetTouchDevice(i);
        const SDL_TouchDeviceType t = SDL_GetTouchDeviceType(id);
        const char* name = SDL_GetTouchName(i);
        HML_INFO("  touch %d: %s (%s)", i, name ? name : "?", t == SDL_TOUCH_DEVICE_DIRECT ? "a touch screen" : t == SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE ? "a touch pad, absolute"
                 : t == SDL_TOUCH_DEVICE_INDIRECT_RELATIVE ? "a touch pad, relative" : "of an unknown kind");
    }
    SDL_SetEventFilter(event_filter, nullptr);
    return disp;
}

void poll()
{
    if(s_toggle) { s_toggle = false; set_fullscreen(!s_fullscreen); if(s_cb.fullscreen_changed) s_cb.fullscreen_changed(s_fullscreen); }
}

bool can_fullscreen() { return s_window != nullptr; }
bool fullscreen() { return s_fullscreen; }
bool set_fullscreen(bool on)
{
    if(!s_window) return false;
    if(on == s_fullscreen) return true;
    if(on) SDL_GetWindowPosition(s_window, &s_win_x, &s_win_y);      // (where it goes back to; kept at the end)
    // the desktop's size, without changing the display mode (the other windows stay as they are) - on the display the
    // window is on
    if(SDL_SetWindowFullscreen(s_window, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
        HML_WARN("window: cannot switch to %s: %s", on ? "full screen" : "a window", SDL_GetError());
        return false;
    }
    if(!on) SDL_SetWindowSize(s_window, s_win_w, s_win_h);
    s_fullscreen = on;
    SDL_ShowCursor(SDL_ENABLE);
    if(s_disp) lv_obj_invalidate(lv_display_get_screen_active(s_disp));   // drawn again in the new place
    HML_INFO("window: %s", on ? "full screen" : "a window");
    return true;
}

bool window_position(int& x, int& y)
{
    if(!s_window) return false;
    if(!s_fullscreen) SDL_GetWindowPosition(s_window, &s_win_x, &s_win_y);
    x = s_win_x;
    y = s_win_y;
    return true;
}

void set_window_position(int x, int y) { place_window(x, y); }

// Rendered with lv_snapshot rather than read back from the SDL renderer, so that it also works
// with SDL_VIDEODRIVER=dummy (headless previews for the designer).
void screenshot(lv_display_t* disp, const std::string& path) { save_screenshot_bmp(disp, path); }

void deinit() { SDL_Quit(); }

// PC: a reboot is never what the developer wants, so both targets restart the application.
bool restart(RestartTarget what, int argc, char** argv)
{
    if(what == RestartTarget::System) HML_WARN("restart: system reboot is not supported on the SDL backend, restarting the app");
    (void)argc;
#ifdef _WIN32
    (void)argv;
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::string cmd = GetCommandLineA();                     // same executable, same arguments
    if(!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        HML_ERROR("restart: CreateProcess failed (%lu)", static_cast<unsigned long>(GetLastError()));
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    HML_INFO("restart: new instance started");
    return true;                                             // caller exits
#else
    execv("/proc/self/exe", argv);
    execv(argv[0], argv);
    HML_ERROR("restart: execv failed: %s", std::strerror(errno));
    return false;
#endif
}

const char* name() { return "sdl"; }
const char* hint() { return "F5 = reload screens, F11 = full screen / window, Esc = quit"; }

} // namespace hml::platform

#endif // HML_BACKEND_SDL
