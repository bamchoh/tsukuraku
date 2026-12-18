// The fuzz target of project.json (#798) over its seeds and the inputs that once broke it, as test_fuzz_inputs.cpp does for
// the others. A medium file: each seed loads a project and builds its screens - 0.8 s here, 2.3 s on the Linux machines
// of the CI, over the 2 s of a small test. (The nightly workflow "Fuzz" runs it with the sanitizers.)
#include "doctest.h"
#include "lvgl_fixture.hpp"
#include <cstddef>
#include <cstdint>
#include <string>

int hml_fuzz_project(const uint8_t* data, size_t size);
int fuzz_run_inputs(const std::string& target, int (*fn)(const uint8_t*, size_t));   // test_fuzz_inputs.cpp

TEST_CASE("fuzz targets: project.json - its seeds and the inputs that once broke it go through again (#798)")
{
    hmltest::Runtime rt;                         // (LVGL and the UI the screens are built on)
    CHECK(fuzz_run_inputs("project", hml_fuzz_project) > 0);
}
