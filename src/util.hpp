// Small shared helpers: case-insensitive compare, monotonic clock, logging.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hml {

bool     iequals(std::string_view a, std::string_view b);
// The whole text is one finite number ("12", "-0.5", "+3", "1e3"; spaces around it are fine): its value. Anything
// else is none: "", "-", ".", "1.2.3", "12abc", "nan", "inf", "0x10". For everything a person types or a peer sends
// that ends in a PLC: atof / strtod took the part they understood ("-" was 0, "1.2.3" was 1.2) - a value nobody chose.
std::optional<double> parse_number(std::string_view text);
// ---- A number as text: the ONE place (review 5, FR1). "%g" keeps six digits: 1000000 was "1e+06", 123456.7 was
// "123457", and that text went to the screen, to MQTT, into the logs, and back into the PLC when a field was confirmed.
// number_text: the shortest text that reads back as the same number (20.5 is "20.5", 3 is "3", 1234567.891 is
// "1234567.891", 0.1 + 0.2 is "0.30000000000000004"). Written out in full - no exponent - from 0.000001 up to (not
// including) 1e21, as JSON / JavaScript do; beyond that "1e+21", "1e-07". -0 is "0"; "nan", "inf", "-inf".
// Always with a point (the decimal sign of the locale is put in for a screen only: local_number_text).
// Everything that turns a float into text without a format of the project comes here: Value::format(), and with it
// the screens, MQTT, the transfers, the logs, the exports, the operation log, the System pages.
std::string number_text(double v);
// The value of an int tag: a whole number, every digit (what a 64 bit integer holds; beyond it as number_text).
std::string whole_number_text(double v);
// What a SCREEN shows of a float that has no format: the number at 15 significant digits - the noise of binary
// arithmetic is not shown (0.1 + 0.2 is 0.3, 3 * 0.1 with "scale" is 0.3). Never for what is sent, stored or written.
double shown_number(double v);
// A 32 bit float of a device (a REAL of a PLC) as the number it stands for: 20.1, not 20.100000381469727 - the double
// its shortest text gives. Written back as a 32 bit float it is the same float.
double float32_number(float f);
uint32_t millis();                 // monotonic, wraps after ~49 days (only differences are used)
void     sleep_ms(uint32_t ms);
// hml_runtime --check: millis() is a clock of its own from then on, moved only by advance_virtual_clock - what a screen
// shows after a time (a chart's samples, an animation, a simulated value) is the same at every run (#800).
void     use_virtual_clock();
void     advance_virtual_clock(uint32_t ms);
bool     virtual_clock();             // use_virtual_clock() was called
// --check --time: the time of day the virtual clock starts at (ms since 1970) - what the logs record (LogDb::now_ms) is
// that and the virtual time since. virtual_wall_ms(): 0 without both.
void     set_virtual_wall_clock(int64_t epoch_ms);
int64_t  virtual_wall_ms();

enum class LogLevel { Info, Warn, Error };
void log(LogLevel level, const std::string& msg);
// The console lines of log(): the same line again and again (a script that fails every second) is counted, not printed,
// and said once - "(the line above came N more time(s))", at the level of THAT line - when another line comes or after
// 10 minutes (review 3 PCP1: hml.log grew 65 MB a day on a Pi). The count was printed at the level of the line that
// came next: an INFO line repeated before a warning read "[hml WARN ] (the line above came 1 more time(s))" - as if the
// warning above that INFO line had come twice (#452, "startup scripts run twice").
class LogRepeats {
public:
    // The lines to print for this one, "[hml WARN ] ..." (none: it repeats the last one, counted)
    std::vector<std::string> feed(LogLevel level, const std::string& msg, uint32_t now);
private:
    std::string last_;
    LogLevel    last_level_ = LogLevel::Info;
    unsigned    repeats_ = 0;
    uint32_t    since_ = 0;
};
// Everything passed to log() also goes to the sink (the system log, see system_log.hpp).
// log() may be called from any thread, so the sink must be thread-safe. nullptr = none.
using LogSink = void (*)(LogLevel level, const std::string& msg);
void set_log_sink(LogSink sink);
void set_log_quiet(bool quiet);     // true: nothing is printed (the sink still gets every line)
// The log of a device: hml.log, which the service appends the runtime's output to (tools/rpi/hml.service). Nothing
// bounded it - a PLC that refused an address wrote 145 MB a day into it (review 5 FR7). When the file `fd` writes to
// (opened for appending) has reached max_bytes, what is in it is copied to "<file>.1" (the one before is replaced) and
// the file is emptied: two files of max_bytes at most. True when it was emptied. Linux only (elsewhere: false).
bool cap_log_file(int fd, long long max_bytes);
constexpr long long kLogFileMaxBytes = 10LL * 1024 * 1024;
// The last few error lines (newest last): what a message box says when the start fails (start_message.hpp).
std::vector<std::string> recent_log_errors();

#if defined(__GNUC__)
__attribute__((format(printf, 1, 2)))
#endif
std::string vformat(const char* fmt, ...);   // printf-style formatting into a std::string

// Replace a file so that it is either the old or the new content, never half written (a power
// cut while saving): the data goes to "<path>.tmp", is flushed, and is renamed over the file.
// The directory is created. False (and *err) on failure; the old file is then untouched.
// owner_only: a file of the device's own data folder (who may deploy, its locks, what it wrote itself) - only the user
// the runtime runs as (and the system) may read or change it, whatever the folder allows (deploy_owner_only).
bool write_file_atomic(const std::string& path, const std::string& data, std::string* err = nullptr, bool owner_only = false);
// The whole file, or nullopt. Files larger than max_bytes are not read (nullopt, *err says so).
std::optional<std::string> read_file(const std::string& path, size_t max_bytes, std::string* err = nullptr);

// ---- CSV files that people open in a spreadsheet (every export: the logs, the alarm summary, the recipes)
// A cell that starts with = + - @ (or a tab / carriage return) is taken as a formula there - the name of a tag, a text
// from a PLC or a broker, what an operator typed: it gets a ' in front, so that it is shown and not calculated.
// A number ("-12.5", "+3e5") stays a number.
std::string csv_safe_text(const std::string& s);
// The cell as it is written into the file: csv_safe_text, then quoted when it holds a comma, a quote or a line break.
std::string csv_field(const std::string& s);

} // namespace hml

#define HML_INFO(...)  ::hml::log(::hml::LogLevel::Info,  ::hml::vformat(__VA_ARGS__))
#define HML_WARN(...)  ::hml::log(::hml::LogLevel::Warn,  ::hml::vformat(__VA_ARGS__))
#define HML_ERROR(...) ::hml::log(::hml::LogLevel::Error, ::hml::vformat(__VA_ARGS__))
