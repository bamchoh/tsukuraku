// os/disk.hpp: what only Linux has.
#include "os/disk.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace hml::os {

bool flush_to_disk(const std::filesystem::path& what, bool folder)
{
    const int fd = ::open(what.c_str(), (folder ? O_RDONLY | O_DIRECTORY : O_WRONLY) | O_CLOEXEC);
    if(fd < 0) return false;
    const bool ok = ::fsync(fd) == 0;
    ::close(fd);
    return ok;
}

bool cap_log_file(int fd, long long max_bytes)
{
    struct stat st;
    if(fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < max_bytes) return false;
    // (a file that is not appended to would go on at its old place after it was emptied, behind a hole)
    const int fl = fcntl(fd, F_GETFL);
    if(fl < 0 || !(fl & O_APPEND)) return false;
    char path[4096];
    const ssize_t n = readlink(("/proc/self/fd/" + std::to_string(fd)).c_str(), path, sizeof path - 1);
    if(n > 0) {
        path[n] = 0;
        // (no link is followed: the copy is a file of the folder the log is in, written as the user the runtime runs as)
        const int in = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
        const int out = in >= 0 ? open((std::string(path) + ".1").c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0644) : -1;
        if(in >= 0 && out >= 0) {
            char buf[65536];
            ssize_t got;
            while((got = read(in, buf, sizeof buf)) > 0) {
                ssize_t done = 0;
                while(done < got) { const ssize_t w = write(out, buf + done, static_cast<size_t>(got - done)); if(w <= 0) { got = -1; break; } done += w; }
                if(got < 0) break;
            }
        }
        if(in >= 0) close(in);
        if(out >= 0) close(out);
    }
    // (also when the copy could not be written - a full disk: the bound is what counts)
    return ftruncate(fd, 0) == 0;
}

} // namespace hml::os
