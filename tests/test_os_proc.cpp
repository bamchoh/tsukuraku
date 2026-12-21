// The processes, disks and console of the OS layer (src/os/proc.hpp, disk.hpp, console.hpp; issue #1005 stage 2): what
// can be asked without changing the machine. A command through the shell (echo), a variable of this process's own
// environment, a file in a folder of its own.
#include <doctest.h>
#include "os/console.hpp"
#include "os/disk.hpp"
#include "os/proc.hpp"
#include "temp_dir.hpp"

#include <cstdlib>
#include <fstream>
#include <string>

using namespace hml;

TEST_CASE("os proc: a command through the shell, its output and its exit code")
{
    std::FILE* p = os::pipe_open("echo hml_os_proc", "r");
    REQUIRE(p != nullptr);
    std::string out;
    char buf[256];
    while(size_t n = std::fread(buf, 1, sizeof buf, p)) out.append(buf, n);
    CHECK(os::exit_code(os::pipe_close(p)) == 0);
    CHECK(out.find("hml_os_proc") != std::string::npos);

    p = os::pipe_open("exit 3", "r");
    REQUIRE(p != nullptr);
    while(std::fread(buf, 1, sizeof buf, p) > 0) {}
    CHECK(os::exit_code(os::pipe_close(p)) == 3);
    CHECK(os::exit_code(-1) == -1);                              // (pclose failed: stays as it is)
}

TEST_CASE("os proc: the environment of this process")
{
    const char* name = "HML_TEST_OS_PROC_ENV";
    os::set_env(name, "one", true);
    REQUIRE(std::getenv(name) != nullptr);
    CHECK(std::string(std::getenv(name)) == "one");
    os::set_env(name, "two", true);
    CHECK(std::string(std::getenv(name)) == "two");
}

TEST_CASE("os proc: the name of a program file, a quiet command")
{
    const std::string n = os::program_file_name("hml_runtime");
    CHECK((n == "hml_runtime" || n == "hml_runtime.exe"));
    CHECK(os::program_file_name(n) == n);                        // (not added twice)
    CHECK(os::program_file_name("hml_runtime.exe") == "hml_runtime.exe");
    const std::string cmd = os::quiet_command("/opt/hml/hml_runtime", "--help");
    CHECK(cmd.find("\"/opt/hml/hml_runtime\" --help") != std::string::npos);
    unsigned uid = 12345;
    if(!os::user_id(&uid)) CHECK(uid == 12345);                  // (left alone where there is none)
}

TEST_CASE("os disk: a file and its folder written through to the disk; the removable drives")
{
    const hmltest::TempDir tmp("hml_test_os_disk");
    const std::filesystem::path f = tmp.path() / "a.txt";
    std::ofstream(f, std::ios::binary) << "abc";
    CHECK(os::flush_to_disk(f, false));
    CHECK(os::flush_to_disk(tmp.path(), true));
    std::vector<std::string> roots;
    const bool letters = os::removable_drive_roots(roots);
    CHECK(letters == !os::mounts_usb_itself);
    for(const std::string& r : roots) { CHECK(r.size() == 3); CHECK(r[1] == ':'); }
    if(!letters) CHECK(roots.empty());
}

TEST_CASE("os console: the language of the system screens")
{
    const std::string lang = os::ui_language();
    CHECK((lang == "en" || lang == "ja" || lang == "de" || lang == "zh"));
}
