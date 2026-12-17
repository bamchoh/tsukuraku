// The fuzz targets of tests/fuzz (#798) without libFuzzer: each runs once over every file of its seeds
// (tests/fuzz/corpus/<target>) and of the inputs that once broke it (tests/fuzz/regress/<target>). A crash or a
// sanitizer's report here is a regression.
#include "doctest.h"
#include "lvgl_fixture.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

int hml_fuzz_s7(const uint8_t* data, size_t size);
int hml_fuzz_enip(const uint8_t* data, size_t size);
int hml_fuzz_fins(const uint8_t* data, size_t size);
int hml_fuzz_slmp(const uint8_t* data, size_t size);
int hml_fuzz_modbus(const uint8_t* data, size_t size);
int hml_fuzz_modbus_tcp(const uint8_t* data, size_t size);
int hml_fuzz_lua(const uint8_t* data, size_t size);
int hml_fuzz_project(const uint8_t* data, size_t size);

namespace {

int run_inputs(const std::string& target, int (*fn)(const uint8_t*, size_t))
{
    namespace fs = std::filesystem;
    int n = 0;
    for(const char* kind : { "corpus", "regress" }) {
        const fs::path dir = fs::path(HML_TEST_SOURCE_DIR) / "tests" / "fuzz" / kind / target;
        if(!fs::is_directory(dir)) continue;
        for(const auto& e : fs::directory_iterator(dir)) {
            if(!e.is_regular_file()) continue;
            std::ifstream in(e.path(), std::ios::binary);
            const std::vector<char> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            INFO(e.path().string());
            fn(reinterpret_cast<const uint8_t*>(b.data()), b.size());
            n++;
        }
    }
    return n;
}

} // namespace

TEST_CASE("fuzz targets: their seeds and the inputs that once broke them go through again (#798)")
{
    struct T { const char* name; int (*fn)(const uint8_t*, size_t); };
    for(const T& t : { T{ "s7", hml_fuzz_s7 }, T{ "enip", hml_fuzz_enip }, T{ "fins", hml_fuzz_fins },
                       T{ "slmp", hml_fuzz_slmp }, T{ "modbus", hml_fuzz_modbus } }) {
        CAPTURE(t.name);
        CHECK(run_inputs(t.name, t.fn) > 0);     // (every target has seeds)
    }
}

TEST_CASE("fuzz targets: Lua - its seeds and the inputs that once broke it go through again (#798)")
{
    hmltest::Runtime rt;                         // (LVGL and the UI the scripts reach: goto_screen, back, call)
    CHECK(run_inputs("lua", hml_fuzz_lua) > 0);
}

TEST_CASE("fuzz targets: project.json - its seeds and the inputs that once broke it go through again (#798)")
{
    hmltest::Runtime rt;                         // (LVGL and the UI the screens are built on)
    CHECK(run_inputs("project", hml_fuzz_project) > 0);
}

TEST_CASE("fuzz targets: Modbus TCP - its seeds and the inputs that once broke it go through again (#798)")
{
    hmltest::Runtime rt;                         // (the tag store the driver reads into)
    CHECK(run_inputs("modbus_tcp", hml_fuzz_modbus_tcp) > 0);
}
