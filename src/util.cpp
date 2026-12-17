#include "util.hpp"
#include "device_state.hpp"
#include "deploy_link.hpp"
#include <atomic>
#include <fstream>
#include <filesystem>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>
#if defined(__linux__)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace hml {

std::optional<double> parse_number(std::string_view text)
{
    while(!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while(!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' || text.back() == '\n')) text.remove_suffix(1);
    if(text.empty() || text.size() > 400) return std::nullopt;
    bool digit = false;
    for(const char c : text) {
        if(c >= '0' && c <= '9') digit = true;
        else if(c != '+' && c != '-' && c != '.' && c != 'e' && c != 'E') return std::nullopt;       // (no "nan", "inf", "0x..")
    }
    if(!digit) return std::nullopt;
    const std::string s(text);
    char* end = nullptr;
    const double d = std::strtod(s.c_str(), &end);
    if(end != s.c_str() + s.size() || !std::isfinite(d)) return std::nullopt;
    return d;
}

std::string number_text(double v)
{
    if(std::isnan(v)) return "nan";
    if(std::isinf(v)) return v < 0 ? "-inf" : "inf";
    if(v == 0) return "0";                               // (also -0.0: nobody reads a "-0")
    // the fewest digits that read back as the same number: 15 are always enough for what was written with 15, 17 for all
    char buf[40];
    int digits = 15;
    for(; digits <= 17; digits++) {
        std::snprintf(buf, sizeof buf, "%.*e", digits - 1, v);
        if(digits == 17 || std::strtod(buf, nullptr) == v) break;
    }
    // "-d.ddddde+XX": the digits and where the point is
    std::string mant;
    const char* p = buf;
    const bool neg = *p == '-';
    if(neg) p++;
    for(; *p && *p != 'e' && *p != 'E'; p++) if(*p >= '0' && *p <= '9') mant += *p;
    const int exp10 = *p ? std::atoi(p + 1) : 0;
    while(mant.size() > 1 && mant.back() == '0') mant.pop_back();
    const int n = static_cast<int>(mant.size());
    std::string out = neg ? "-" : "";
    if(exp10 >= 21 || exp10 < -6) {                      // 1e21 and above, below 0.000001: with an exponent
        out += mant.substr(0, 1);
        if(n > 1) out += "." + mant.substr(1);
        out += vformat("e%c%02d", exp10 < 0 ? '-' : '+', std::abs(exp10));
    }
    else if(exp10 < 0) out += "0." + std::string(static_cast<size_t>(-exp10 - 1), '0') + mant;
    else if(n <= exp10 + 1) out += mant + std::string(static_cast<size_t>(exp10 + 1 - n), '0');
    else out += mant.substr(0, static_cast<size_t>(exp10) + 1) + "." + mant.substr(static_cast<size_t>(exp10) + 1);
    return out;
}

std::string whole_number_text(double v)
{
    if(!(std::fabs(v) < 9.2e18)) return number_text(v);
    return vformat("%lld", static_cast<long long>(v));
}

double shown_number(double v)
{
    if(!std::isfinite(v) || v == 0) return v;
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.14e", v);          // (a 16th digit would keep the noise: 0.30000000000000004)
    return std::strtod(buf, nullptr);
}

double float32_number(float f)
{
    if(!std::isfinite(f) || f == 0) return f;
    // the fewest digits that give this float again (9 always do): that is the number the device means
    char buf[40];
    for(int digits = 6; digits <= 9; digits++) {
        std::snprintf(buf, sizeof buf, "%.*e", digits - 1, static_cast<double>(f));
        if(std::strtof(buf, nullptr) == f) break;
    }
    return std::strtod(buf, nullptr);
}

bool iequals(std::string_view a, std::string_view b)
{
    if(a.size() != b.size()) return false;
    for(size_t i = 0; i < a.size(); i++) {
        if(std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

std::string csv_safe_text(const std::string& s)
{
    if(s.empty() || std::string_view("=+-@\t\r").find(s[0]) == std::string_view::npos) return s;
    if((s[0] == '-' || s[0] == '+') && s.find_first_not_of("0123456789.eE+-") == std::string::npos) {
        char* end = nullptr;
        std::strtod(s.c_str(), &end);
        if(end && end != s.c_str() && *end == '\0') return s;        // a number
    }
    return "'" + s;
}

std::string csv_field(const std::string& s0)
{
    const std::string s = csv_safe_text(s0);
    if(s.find_first_of(",\"\r\n") == std::string::npos) return s;
    std::string out = "\"";
    for(char c : s) {
        if(c == '"') out += '"';
        out += c;
    }
    return out + "\"";
}

namespace {
std::atomic<bool>     s_virtual{ false };
std::atomic<uint32_t> s_virtual_ms{ 0 }, s_virtual_start{ 0 };
std::atomic<int64_t>  s_virtual_wall{ 0 };
} // namespace

void use_virtual_clock() { s_virtual_ms = s_virtual_start = millis(); s_virtual = true; }
void set_virtual_wall_clock(int64_t epoch_ms) { s_virtual_wall = epoch_ms; }
int64_t virtual_wall_ms()
{
    if(!s_virtual || s_virtual_wall == 0) return 0;
    return s_virtual_wall + static_cast<uint32_t>(s_virtual_ms - s_virtual_start);
}
void advance_virtual_clock(uint32_t ms) { s_virtual_ms += ms; }
bool virtual_clock() { return s_virtual.load(); }

uint32_t millis()
{
    using namespace std::chrono;
    if(s_virtual) return s_virtual_ms.load();
    static const auto t0 = steady_clock::now();
    return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now() - t0).count());
}

void sleep_ms(uint32_t ms)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

namespace {
std::atomic<LogSink> s_log_sink{ nullptr };
std::atomic<bool> s_log_quiet{ false };
std::mutex s_errors_mu;
std::vector<std::string> s_errors;               // the last few error lines
}

void set_log_quiet(bool quiet) { s_log_quiet = quiet; }

bool cap_log_file(int fd, long long max_bytes)
{
#if defined(__linux__)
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
#else
    (void)fd; (void)max_bytes;
    return false;
#endif
}

std::vector<std::string> recent_log_errors()
{
    std::lock_guard<std::mutex> l(s_errors_mu);
    return s_errors;
}

void set_log_sink(LogSink sink)
{
    s_log_sink = sink;
}

namespace {
const char* level_name(LogLevel level) { return level == LogLevel::Info ? "INFO" : level == LogLevel::Warn ? "WARN" : "ERROR"; }
}

std::vector<std::string> LogRepeats::feed(LogLevel level, const std::string& msg, uint32_t now)
{
    std::vector<std::string> out;
    if(msg == last_ && level == last_level_ && now - since_ < 600000) { repeats_++; return out; }
    if(repeats_) out.push_back(vformat("[hml %-5s] (the line above came %u more time(s))", level_name(last_level_), repeats_));
    last_ = msg;
    last_level_ = level;
    since_ = now;
    repeats_ = 0;
    out.push_back(vformat("[hml %-5s] ", level_name(level)) + msg);
    return out;
}

void log(LogLevel level, const std::string& msg)
{
    if(level == LogLevel::Error) {
        std::lock_guard<std::mutex> l(s_errors_mu);
        s_errors.push_back(msg);
        if(s_errors.size() > 6) s_errors.erase(s_errors.begin());
    }
    if(!s_log_quiet) {
        // (a repeat is counted, not printed: LogRepeats. The system log folds repeats into one row in its own way.)
        static std::mutex mu;
        static LogRepeats repeats;
        std::lock_guard<std::mutex> l(mu);
        const std::vector<std::string> lines = repeats.feed(level, msg, millis());
        if(!lines.empty()) {
            for(const std::string& line : lines) std::printf("%s\n", line.c_str());
            std::fflush(stdout);
            // the log file of a device has an upper bound (cap_log_file): looked at every 64 KB written
            static size_t written = 0;
            written += msg.size() + 16;
            if(written >= 65536) {
                written = 0;
                if(cap_log_file(1, kLogFileMaxBytes)) {
                    std::printf("[hml INFO ] the log had reached %lld MB: what was in it is now in the file of the same name with .1 at its end\n", kLogFileMaxBytes / 1048576);
                    std::fflush(stdout);
                }
            }
        }
    }
    if(LogSink sink = s_log_sink.load()) sink(level, msg);
}

std::string vformat(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    va_list ap2;
    va_copy(ap2, ap);
    int n = std::vsnprintf(nullptr, 0, fmt, ap);
    va_end(ap);
    std::string s;
    if(n > 0) {
        s.resize(static_cast<size_t>(n));
        std::vsnprintf(&s[0], static_cast<size_t>(n) + 1, fmt, ap2);
    }
    va_end(ap2);
    return s;
}

// The bytes of a file on the disk itself, not only in the cache of the OS (#725). Without it a power cut right after the
// rename could leave the new name with no data in it: an empty project.local.json, the settings made on the device gone.
// what: a file, or (Linux) the folder whose entry the rename changed. False when it could not be done (said by the caller).
static bool flush_to_disk(const std::filesystem::path& what, bool folder)
{
#ifdef _WIN32
    if(folder) return true;                      // (NTFS keeps its folders in its journal)
    HANDLE h = CreateFileW(what.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if(h == INVALID_HANDLE_VALUE) return false;
    const bool ok = FlushFileBuffers(h) != 0;
    CloseHandle(h);
    return ok;
#elif defined(__linux__)
    const int fd = ::open(what.c_str(), (folder ? O_RDONLY | O_DIRECTORY : O_WRONLY) | O_CLOEXEC);
    if(fd < 0) return false;
    const bool ok = ::fsync(fd) == 0;
    ::close(fd);
    return ok;
#else
    (void)what; (void)folder;
    return true;
#endif
}

bool write_file_atomic(const std::string& path, const std::string& data, std::string* err, bool owner_only)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path p = fs::u8path(path), tmp = fs::u8path(path + ".tmp");
    if(p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    // (every page that keeps a setting of the device writes this file through here: what this device wrote is noted,
    // so that a project.local.json that came with a project folder is told from it - device_state.hpp)
    if(p.filename() == "project.local.json") local_settings_writing(path, data);
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if(!f) { if(err) *err = "cannot write '" + path + ".tmp'"; return false; }
        f.write(data.data(), static_cast<std::streamsize>(data.size()));
        f.flush();
        if(!f) { if(err) *err = "cannot write '" + path + ".tmp' (disk full?)"; f.close(); fs::remove(tmp, ec); return false; }
    }
    // (before it takes the place of the old file: on Windows the new file had the rights of its folder - keys/ next to
    // the program, which other users of the PC may be allowed to write)
    if(owner_only && !deploy_owner_only(tmp.u8string())) HML_WARN("'%s': its access rights could not be set to its owner alone", path.c_str());
    // (on the disk before it takes the old file's name: a power cut leaves the old file or the new one, never an empty one)
    if(!flush_to_disk(tmp, false)) HML_WARN("'%s': could not be written through to the disk (a power cut now could lose it)", path.c_str());
    fs::rename(tmp, p, ec);                      // replaces the old file in one step
    if(ec) { if(err) *err = "cannot replace '" + path + "': " + ec.message(); fs::remove(tmp, ec); return false; }
    // (the new name itself on the disk; else after a power cut the folder may still name the old file)
    flush_to_disk(p.has_parent_path() ? p.parent_path() : fs::path("."), true);
    return true;
}

std::optional<std::string> read_file(const std::string& path, size_t max_bytes, std::string* err)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const auto size = fs::file_size(fs::u8path(path), ec);
    if(ec) { if(err) *err = "cannot read '" + path + "'"; return std::nullopt; }
    if(size > max_bytes) { if(err) *err = "'" + path + "' is too large (" + std::to_string(size) + " bytes, at most " + std::to_string(max_bytes) + ")"; return std::nullopt; }
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if(!f) { if(err) *err = "cannot read '" + path + "'"; return std::nullopt; }
    std::string data(static_cast<size_t>(size), char(0));
    f.read(data.data(), static_cast<std::streamsize>(size));
    data.resize(static_cast<size_t>(f.gcount()));
    return data;
}

} // namespace hml
