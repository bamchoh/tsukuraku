// os/fs.hpp on Linux and macOS.
#include "os/fs.hpp"

#include <cstdlib>

#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace hml::os {

const bool paths_ignore_case = false;

std::string home_dir()
{
    const char* home = std::getenv("HOME");
    if(!home || !*home) {
        if(struct passwd* pw = getpwuid(getuid())) home = pw->pw_dir;
    }
    return home && *home ? home : "";
}

fs::path user_cache_dir()
{
    std::error_code ec;
    const char* xdg = std::getenv("XDG_CACHE_HOME");
    const char* home = std::getenv("HOME");
    return xdg && *xdg ? fs::path(xdg) / "hml" : home && *home ? fs::path(home) / ".cache" / "hml" : fs::temp_directory_path(ec) / "hml";
}

std::string exe_dir()
{
    std::error_code ec;
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    return ec ? std::string() : p.parent_path().generic_string();
}

bool set_owner_only(const std::string& path) { return ::chmod(path.c_str(), 0600) == 0; }

void chmod_private_dir(const fs::path& dir) { ::chmod(dir.c_str(), 0700); }
void chmod_private_file(const fs::path& file) { ::chmod(file.c_str(), 0600); }

} // namespace hml::os
