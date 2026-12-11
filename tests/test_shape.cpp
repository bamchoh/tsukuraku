// Shape widgets drawn by ThorVG (issue #542).
#include <doctest.h>
#include "lvgl_fixture.hpp"

TEST_CASE("shape: ThorVG is built in")
{
    CHECK(LV_USE_VECTOR_GRAPHIC == 1);
    CHECK(LV_USE_THORVG == 1);
    lv_vector_path_t* p = lv_vector_path_create(LV_VECTOR_PATH_QUALITY_MEDIUM);
    REQUIRE(p != nullptr);
    lv_vector_path_delete(p);
}
