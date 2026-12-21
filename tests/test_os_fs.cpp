// The file system part of the OS layer (src/os/fs.hpp, issue #1005 stage 2): case of file names, the cache and program
// folders, a file only its owner may use.
#include <doctest.h>
#include "os/fs.hpp"
#include "temp_dir.hpp"

#include <fstream>
#include <string>

using namespace hml;
namespace fs = std::filesystem;

TEST_CASE("os fs: whether file names ignore case")
{
#ifdef _WIN32
    CHECK(os::paths_ignore_case);
#else
    CHECK_FALSE(os::paths_ignore_case);
#endif
}

TEST_CASE("os fs: the cache folder is named hml")
{
    const fs::path dir = os::user_cache_dir();
    CHECK(dir.filename() == "hml");
    CHECK(dir.has_parent_path());
}

TEST_CASE("os fs: the folder of the program")
{
    const std::string dir = os::exe_dir();
#if defined(_WIN32) || defined(__linux__)
    REQUIRE_FALSE(dir.empty());
#endif
    if(!dir.empty()) {
        std::error_code ec;
        CHECK(fs::is_directory(fs::u8path(dir), ec));
        CHECK(dir.find('\\') == std::string::npos);            // the generic form
    }
}

TEST_CASE("os fs: a file only its owner may use stays usable by its owner")
{
    hmltest::TempDir tmp("hml_os_fs_test");
    std::error_code ec;
    const fs::path p = tmp.path() / "owner_only.txt";
    { std::ofstream f(p, std::ios::binary | std::ios::trunc); f << "secret"; }
    CHECK(os::set_owner_only(p.u8string()));
    std::string text;
    { std::ifstream f(p, std::ios::binary); std::getline(f, text); }
    CHECK(text == "secret");
#ifndef _WIN32
    CHECK((fs::status(p, ec).permissions() & fs::perms::all) == (fs::perms::owner_read | fs::perms::owner_write));
#endif
    { std::ofstream f(p, std::ios::binary | std::ios::app); f << "!"; CHECK(f.good()); }
    fs::remove(p, ec);
    CHECK_FALSE(fs::exists(p, ec));
}
