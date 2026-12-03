// A touch made right for LVGL's SDL input driver (src/sdl_touch.hpp). Only in an SDL build.
#include <doctest.h>
#include "sdl_touch.hpp"
#include <cmath>

#if defined(HML_BACKEND_SDL)
using namespace hml;

namespace {
SDL_Event finger(Uint32 type, float x, float y, Uint32 window)
{
    SDL_Event ev{};
    ev.type = type;
    ev.tfinger.x = x;
    ev.tfinger.y = y;
#if SDL_VERSION_ATLEAST(2, 0, 12)
    ev.tfinger.windowID = window;
#else
    (void)window;
#endif
    return ev;
}
// where LVGL's driver puts it: resolution * x / zoom (lv_sdl_mouse.c)
int lvgl_x(const SDL_Event& ev, int res, float zoom) { return static_cast<int>(static_cast<float>(res) * ev.tfinger.x / zoom); }
} // namespace

TEST_SUITE("functional suitability") {
TEST_CASE("sdl touch: with a zoom, a finger lands where it touched (LVGL divided by the zoom once more)")
{
    // an 800 px wide project in a window zoomed 2 times: a finger in the middle of the window is x 400
    SDL_Event ev = finger(SDL_FINGERDOWN, 0.5f, 0.25f, 7);
    CHECK(lvgl_x(ev, 800, 2.0f) == 200);                         // (what LVGL made of it: half the place)
    CHECK(sdl_fix_finger(ev, 7, 2.0f));
    CHECK(lvgl_x(ev, 800, 2.0f) == 400);
    CHECK(static_cast<int>(480 * ev.tfinger.y / 2.0f) == 120);
    // no zoom: left as it is
    SDL_Event plain = finger(SDL_FINGERMOTION, 0.5f, 0.5f, 7);
    CHECK_FALSE(sdl_fix_finger(plain, 7, 1.0f));
    CHECK(lvgl_x(plain, 800, 1.0f) == 400);
}
}

TEST_SUITE("reliability") {
TEST_CASE("sdl touch: a finger without the window's id is made one of ours (LVGL dropped it); other events are left alone")
{
    SDL_Event ev = finger(SDL_FINGERUP, 0.1f, 0.1f, 0);
    CHECK(sdl_fix_finger(ev, 7, 1.0f));
#if SDL_VERSION_ATLEAST(2, 0, 12)
    CHECK(ev.tfinger.windowID == 7);
#endif
    SDL_Event mouse{};
    mouse.type = SDL_MOUSEBUTTONDOWN;
    mouse.button.x = 10;
    CHECK_FALSE(sdl_fix_finger(mouse, 7, 2.0f));
    CHECK(mouse.button.x == 10);
}

TEST_CASE("sdl touch: full screen - a finger in the scaled project lands where it is seen; the black bars give the edge")
{
    // an 800x480 project on a 1920x1080 screen: scaled 2.25 times to 1800x1080, black bars of 60 px left and right
    SDL_Event ev = finger(SDL_FINGERDOWN, 0.5f, 0.5f, 7);
    CHECK(sdl_letterbox_finger(ev, 1920, 1080, 800, 480));
    CHECK(lvgl_x(ev, 800, 1) == 400);                                   // the middle stays the middle
    ev = finger(SDL_FINGERDOWN, (60.0f + 1800.0f * 0.25f) / 1920.0f, 0.1f, 7);   // a quarter into the picture
    sdl_letterbox_finger(ev, 1920, 1080, 800, 480);
    CHECK(lvgl_x(ev, 800, 1) == 200);
    CHECK(static_cast<int>(480 * ev.tfinger.y) == 48);
    ev = finger(SDL_FINGERUP, 10.0f / 1920.0f, 0.5f, 7);                // on the black bar: the edge of the picture
    sdl_letterbox_finger(ev, 1920, 1080, 800, 480);
    CHECK(ev.tfinger.x == 0.0f);
    // a 5:4 screen: 1280x1024 shows the project 1.6 times, 1280x768 from y 128 - bars at top and bottom
    ev = finger(SDL_FINGERMOTION, 0.5f, (128.0f + 768.0f * 0.25f) / 1024.0f, 7);
    sdl_letterbox_finger(ev, 1280, 1024, 800, 480);
    CHECK(std::abs(ev.tfinger.y - 0.25f) < 0.001f);
    CHECK(std::abs(ev.tfinger.x - 0.5f) < 0.001f);
    // a window as large as the project, and what is not a finger: unchanged
    ev = finger(SDL_FINGERDOWN, 0.3f, 0.3f, 7);
    CHECK_FALSE(sdl_letterbox_finger(ev, 800, 480, 800, 480));
    CHECK(ev.tfinger.x == 0.3f);
    SDL_Event key{};
    key.type = SDL_KEYDOWN;
    CHECK_FALSE(sdl_letterbox_finger(key, 1920, 1080, 800, 480));
}
}
#endif
