#include "window_mode.hpp"
#include <filesystem>
#include "util.hpp"

namespace hml {
namespace {
std::string s_store;
WindowModeBackend s_be;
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
    if(!window_mode_available()) return;
    const bool want = cmdline >= 0 ? cmdline == 1 : (local && local->is_object() && jbool(*local, "fullscreen", false));
    if(want) s_be.set(true);
}

bool window_mode_available() { return s_be.available && s_be.fullscreen && s_be.set && s_be.available(); }
bool window_mode_fullscreen() { return window_mode_available() && s_be.fullscreen(); }

namespace {
std::string keep(bool fullscreen)
{
    if(s_store.empty()) return "";
    json overlay = read_overlay(s_store);
    if(!overlay.is_object()) overlay = json::object();
    window_mode_store(overlay, fullscreen);
    std::error_code ec;
    if(overlay.empty()) { std::filesystem::remove(std::filesystem::u8path(s_store), ec); return ""; }
    std::string err;
    if(!write_file_atomic(s_store, overlay.dump(2) + "\n", &err)) return err;
    return "";
}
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

} // namespace hml
