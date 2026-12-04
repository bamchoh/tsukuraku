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
uint32_t millis();                 // monotonic, wraps after ~49 days (only differences are used)
void     sleep_ms(uint32_t ms);

enum class LogLevel { Info, Warn, Error };
void log(LogLevel level, const std::string& msg);
// Everything passed to log() also goes to the sink (the system log, see system_log.hpp).
// log() may be called from any thread, so the sink must be thread-safe. nullptr = none.
using LogSink = void (*)(LogLevel level, const std::string& msg);
void set_log_sink(LogSink sink);
void set_log_quiet(bool quiet);     // true: nothing is printed (the sink still gets every line)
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
