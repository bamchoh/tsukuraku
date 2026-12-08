// A scratch folder for a test: unique, made at once, removed with everything in it when the object goes.
//
//   hmltest::TempDir tmp("hml_logs_test");     // %TEMP%/hml_logs_test_<pid>_<n>_<random>/ exists now
//   load(tmp.path() / "project.json");
//
// The name has the process id, a counter and a random part, and the folder is made only if it did not exist: two runs
// at once (ctest -j, two worktrees) and a later run never share it. Names made from millis() (time since the program
// started) were the same in different runs, and as the folders were not removed, a test read the rows an earlier run
// had left (#483). A test that "restarts" something on the same folder keeps one TempDir for the whole test.
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace hmltest {

class TempDir {
public:
    explicit TempDir(const std::string& prefix = "hml_test")
    {
        namespace fs = std::filesystem;
        static std::atomic<unsigned> counter{ 0 };
#ifdef _WIN32
        const long long pid = _getpid();
#else
        const long long pid = getpid();
#endif
        std::random_device rd;
        const unsigned long long seed = (static_cast<unsigned long long>(rd()) << 32) ^ static_cast<unsigned long long>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
        std::mt19937_64 rng(seed);
        const fs::path base = fs::temp_directory_path();
        for(int attempt = 0; attempt < 100; attempt++) {
            char rnd[17];
            const unsigned long long r = rng();
            for(int i = 0; i < 16; i++) rnd[i] = "0123456789abcdef"[(r >> (i * 4)) & 0xf];
            rnd[16] = 0;
            fs::path p = base / (prefix + "_" + std::to_string(pid) + "_" + std::to_string(counter++) + "_" + rnd);
            std::error_code ec;
            if(fs::create_directory(p, ec) && !ec) {    // (false: it was there already - take another name)
                path_ = std::move(p);
                return;
            }
        }
        throw std::runtime_error("TempDir: cannot make a folder in " + base.string());
    }
    ~TempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const std::filesystem::path& path() const { return path_; }
    std::filesystem::path operator/(const std::filesystem::path& rel) const { return path_ / rel; }
    std::string string() const { return path_.string(); }

private:
    std::filesystem::path path_;
};

} // namespace hmltest
