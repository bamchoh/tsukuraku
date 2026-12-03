// --stats: what the drawing costs (src/render_stats.hpp).
#include <doctest.h>
#include "lvgl_fixture.hpp"
#include "render_stats.hpp"

using namespace hml;

TEST_SUITE("performance efficiency") {
TEST_CASE("render stats: the frames drawn, the area and the biggest area; nothing when nothing changed")
{
    hmltest::Runtime rt;
    lv_display_t* disp = hmltest::Lvgl::get().disp;
    hmltest::Lvgl::get().render();                     // (what the tests before left to draw)
    render_stats_attach(disp);
    render_stats_take();

    lv_obj_t* box = lv_obj_create(lv_screen_active());
    lv_obj_set_pos(box, 10, 20);
    lv_obj_set_size(box, 100, 50);
    hmltest::Lvgl::get().render();
    RenderStats s = render_stats_take();
    CHECK(s.frames == 1);
    CHECK(s.area_px >= 100 * 50);
    CHECK(lv_area_get_width(&s.biggest) >= 100);
    CHECK(s.biggest.x1 <= 10);
    const std::string line = render_stats_line(s, 1.0, disp);
    CHECK(line.find("1 frames/s") != std::string::npos);
    CHECK(line.find("biggest") != std::string::npos);

    hmltest::Lvgl::get().render();                     // nothing changed: no frame
    s = render_stats_take();
    CHECK(s.frames == 0);
    CHECK(render_stats_line(s, 1.0, disp) == "draw: nothing was drawn");

    render_stats_detach(disp);
    lv_obj_invalidate(box);
    hmltest::Lvgl::get().render();
    CHECK(render_stats_take().frames == 0);            // detached: not counted
    lv_obj_delete(box);
}
}
