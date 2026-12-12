#include "health.hpp"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <algorithm>
#include <cstdlib>

#include "lvgl.h"
#include "project.hpp"
#include "tag.hpp"

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#  include <psapi.h>
#else
#  include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace hml {
namespace {

using clock = std::chrono::steady_clock;
const clock::time_point s_started = clock::now();
const char* const kTemperatureFile = "/sys/class/thermal/thermal_zone0/temp";

struct State {
    lv_timer_t*       timer = nullptr;
    double            busy_us = 0;                 // main loop, since the last sample
    uint32_t          frames = 0;                  // frames drawn, since the last sample
    bool              rendering = false;           // (a refresh that drew something: a frame)
    clock::time_point last_wall = clock::now();
    uint64_t          last_cpu_us = 0;
    bool              have_cpu = false;
} s;

// CPU time of the whole process (all threads), in microseconds
uint64_t process_cpu_us()
{
#ifdef _WIN32
    FILETIME c, e, k, u;
    if(!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) return 0;
    auto us = [](const FILETIME& f) { return ((static_cast<uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10; };
    return us(k) + us(u);
#else
    std::ifstream f("/proc/self/stat");
    std::string line;
    if(!std::getline(f, line)) return 0;
    const size_t p = line.rfind(')');                       // (the name may hold spaces)
    if(p == std::string::npos) return 0;
    std::istringstream in(line.substr(p + 2));
    std::string field;
    uint64_t utime = 0, stime = 0;
    for(int i = 3; i <= 15 && in >> field; i++) {          // fields 14 and 15: utime, stime (clock ticks)
        if(i == 14) utime = std::strtoull(field.c_str(), nullptr, 10);
        if(i == 15) stime = std::strtoull(field.c_str(), nullptr, 10);
    }
    const long hz = sysconf(_SC_CLK_TCK);
    return hz > 0 ? (utime + stime) * 1000000ull / static_cast<uint64_t>(hz) : 0;
#endif
}

double process_memory_mb()
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc{};
    if(!K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) return 0;
    return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
#else
    std::ifstream f("/proc/self/statm");
    unsigned long size = 0, resident = 0;
    if(!(f >> size >> resident)) return 0;
    return static_cast<double>(resident) * static_cast<double>(sysconf(_SC_PAGESIZE)) / (1024.0 * 1024.0);
#endif
}

void set(const char* name, double v)
{
    if(Tag* t = tags().find(name)) t->set_number(v, nullptr);
}

double round1(double v) { return std::round(v * 10.0) / 10.0; }

} // namespace

double health_cpu_percent(uint64_t cpu_us, uint64_t wall_us)
{
    return wall_us == 0 ? 0.0 : 100.0 * static_cast<double>(cpu_us) / static_cast<double>(wall_us);
}

double health_read_temperature(const std::string& file)
{
    std::ifstream f(file);
    long milli = 0;
    if(!(f >> milli)) return std::numeric_limits<double>::quiet_NaN();
    return static_cast<double>(milli) / 1000.0;
}

void health_create_tags()
{
    auto make = [](const char* name, TagType t) {
        if(tags().find(name)) return;
        Value v = Value::number(0, t);
        tags().create(name, t, &v, false, 0, 0);
    };
    make("sys.health.uptime", TagType::Int);
    make("sys.health.cpu", TagType::Float);
    make("sys.health.memory", TagType::Float);
    make("sys.health.disk_free", TagType::Float);
    make("sys.health.loop_busy", TagType::Float);
    make("sys.health.fps", TagType::Float);
    if(!std::isnan(health_read_temperature(kTemperatureFile))) make("sys.health.temperature", TagType::Float);
}

void health_note_pass(double busy_us) { s.busy_us += busy_us; }

void health_attach_display(lv_display_t* d)
{
    // (as render_stats.cpp counts them for --stats: a refresh in which nothing was invalid draws no frame - #642)
    lv_display_add_event_cb(d, [](lv_event_t*) { s.rendering = true; }, LV_EVENT_RENDER_START, nullptr);
    lv_display_add_event_cb(d, [](lv_event_t*) { if(s.rendering) s.frames++; s.rendering = false; }, LV_EVENT_REFR_READY, nullptr);
}

void health_update()
{
    const clock::time_point now = clock::now();
    const uint64_t wall_us = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(now - s.last_wall).count());
    const uint64_t cpu = process_cpu_us();
    set("sys.health.uptime", std::floor(std::chrono::duration<double>(now - s_started).count()));
    if(s.have_cpu && cpu >= s.last_cpu_us) set("sys.health.cpu", round1(health_cpu_percent(cpu - s.last_cpu_us, wall_us)));
    set("sys.health.loop_busy", round1(std::min(100.0, health_cpu_percent(static_cast<uint64_t>(s.busy_us), wall_us))));
    set("sys.health.fps", wall_us ? round1(static_cast<double>(s.frames) * 1e6 / static_cast<double>(wall_us)) : 0.0);
    s.frames = 0;
    s.last_cpu_us = cpu;
    s.have_cpu = true;
    s.last_wall = now;
    s.busy_us = 0;
    set("sys.health.memory", round1(process_memory_mb()));
    std::error_code ec;
    const std::string& dir = project().info().dir;
    fs::space_info sp = fs::space(dir.empty() ? fs::current_path(ec) : fs::u8path(dir), ec);
    if(ec && !dir.empty()) { ec.clear(); sp = fs::space(fs::current_path(ec), ec); }   // (the folder is gone: where it runs)
    if(!ec) set("sys.health.disk_free", std::floor(static_cast<double>(sp.available) / (1024.0 * 1024.0)));
    if(tags().find("sys.health.temperature")) {
        const double t = health_read_temperature(kTemperatureFile);
        if(!std::isnan(t)) set("sys.health.temperature", round1(t));
    }
}

void health_start()
{
    if(s.timer || !lv_is_initialized()) return;
    health_update();
    s.timer = lv_timer_create([](lv_timer_t*) { health_update(); }, 5000, nullptr);
}

} // namespace hml
