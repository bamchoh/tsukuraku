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

uint32_t millis()
{
    using namespace std::chrono;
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

std::vector<std::string> recent_log_errors()
{
    std::lock_guard<std::mutex> l(s_errors_mu);
    return s_errors;
}

void set_log_sink(LogSink sink)
{
    s_log_sink = sink;
}

void log(LogLevel level, const std::string& msg)
{
    const char* name = level == LogLevel::Info ? "INFO" : level == LogLevel::Warn ? "WARN" : "ERROR";
    if(level == LogLevel::Error) {
        std::lock_guard<std::mutex> l(s_errors_mu);
        s_errors.push_back(msg);
        if(s_errors.size() > 6) s_errors.erase(s_errors.begin());
    }
    if(!s_log_quiet) {
        // The same line again and again (a script that fails every second) filled hml.log on a Pi with 65 MB a day
        // (review 3 PCP1): a repeat is counted, not printed, and said once when another line comes or after 10 minutes.
        // (The system log folds repeats into one row in its own way.)
        static std::mutex mu;
        static std::string last;
        static LogLevel last_level = LogLevel::Info;
        static unsigned repeats = 0;
        static uint32_t since = 0;
        std::lock_guard<std::mutex> l(mu);
        const uint32_t now = millis();
        const bool same = msg == last && level == last_level;
        if(same && now - since < 600000) repeats++;
        else {
            if(repeats) std::printf("[hml %-5s] (the line above came %u more time(s))\n", name, repeats);
            last = msg;
            last_level = level;
            since = now;
            repeats = 0;
            std::printf("[hml %-5s] %s\n", name, msg.c_str());
            std::fflush(stdout);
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
    fs::rename(tmp, p, ec);                      // replaces the old file in one step
    if(ec) { if(err) *err = "cannot replace '" + path + "': " + ec.message(); fs::remove(tmp, ec); return false; }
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
