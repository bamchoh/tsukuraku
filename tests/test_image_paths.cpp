// Image paths that leave the project folder: the list the designer is tested with as well
// (tests/assets/image_paths.json; U.projectFileUrl in tools/designer/renderer/js/util.js).
#include <doctest.h>
#include "ui_internal.hpp"
#include "util.hpp"

#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#ifndef HML_TEST_SOURCE_DIR
#  error "HML_TEST_SOURCE_DIR must point at the repository root"
#endif

using namespace hml;

namespace {
std::mutex g_mu;
std::vector<std::string> g_log;
void capture(LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(g_mu); g_log.push_back(m); }
}

TEST_SUITE("security") {

TEST_CASE("images: every path of the shared list that leaves the project is refused before a file is looked at")
{
    const char* env = std::getenv("HML_TEST_SOURCE_DIR");
    const std::string root = env && *env ? env : HML_TEST_SOURCE_DIR;
    std::ifstream f(root + "/tests/assets/image_paths.json", std::ios::binary);
    REQUIRE(f.good());
    const json list = json::parse(f, nullptr, false);
    REQUIRE(list.is_object());
    REQUIRE(list["outside"].size() >= 10);
    set_log_sink(&capture);
    for(const json& p : list["outside"]) {
        { std::lock_guard<std::mutex> l(g_mu); g_log.clear(); }
        const std::string src = p.get<std::string>();
        CHECK_MESSAGE(image_path(root + "/tests/assets/images", src).empty(), src);
        // (refused for where it is, not because there is no such file)
        std::lock_guard<std::mutex> l(g_mu);
        bool said = false;
        for(const std::string& m : g_log) if(m.find("only files inside the project folder") != std::string::npos) said = true;
        CHECK_MESSAGE(said, src);
    }
    set_log_sink(nullptr);
}

}
