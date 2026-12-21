// System > Date and time: the clock of the device, whether it is taken from the network (NTP), and setting it by hand
// on Linux (systemd: timedatectl) - information only on the PC (#181).
// Setting the clock needs root: the runtime runs as a user of its own, so it goes through root's helper
// /usr/local/sbin/hml-time (tools/rpi/hml-time), which /etc/sudoers.d/hml lets that user run without a password and
// which takes exactly "ntp on|off" or "set <date> <time>" - as System > Network goes through hml-net.
// (The parts of the system settings: see system_internal.hpp.)
#include "system_internal.hpp"

#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <map>
#include "operation_log.hpp"
#include "os/sys.hpp"
#include "os/time.hpp"
#include "util.hpp"

namespace hml {

namespace {

std::string now_text(const char* fmt)
{
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
    os::local_time(t, tm);
    char buf[32];
    std::strftime(buf, sizeof buf, fmt, &tm);
    return buf;
}

} // namespace

// "2026-12-13" and "08:30" / "08:30:05": a date and a time that exist (the helper checks them again). The time is
// given back with its seconds.
bool clock_entry_ok(const std::string& date, std::string& time)
{
    int y, mo, d, h, mi, s = 0;
    char extra;
    if(date.size() != 10 || std::sscanf(date.c_str(), "%4d-%2d-%2d%c", &y, &mo, &d, &extra) != 3) return false;
    for(size_t i : { 4u, 7u }) if(date[i] != '-') return false;
    for(size_t i = 0; i < date.size(); i++) if(i != 4 && i != 7 && !std::isdigit(static_cast<unsigned char>(date[i]))) return false;
    if(time.size() == 5) time += ":00";
    if(time.size() != 8 || time[2] != ':' || time[5] != ':' || std::sscanf(time.c_str(), "%2d:%2d:%2d%c", &h, &mi, &s, &extra) != 3) return false;
    for(size_t i = 0; i < time.size(); i++) if(i != 2 && i != 5 && !std::isdigit(static_cast<unsigned char>(time[i]))) return false;
    static const int days[] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    if(y < 2000 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > days[mo - 1] || (mo == 2 && d == 29 && !leap)) return false;
    return h <= 23 && mi <= 59 && s <= 59;
}

namespace {

class TimePage final : public SettingsPage {
public:
    std::string id() const override { return "time"; }
    std::string title() const override { return "Date and time"; }
    bool has_apply() const override { return os::system_settings_settable(); }      // information only on the PC

    std::vector<SettingField> fields() override
    {
        std::vector<SettingField> out;
        auto info = [&](const char* key, const char* label, std::string value) {
            SettingField s; s.key = key; s.label = label; s.type = SettingField::Type::Info; s.value = std::move(value); out.push_back(s);
        };
        info("now", "Now", now_text("%Y-%m-%d %H:%M"));
        if(!os::system_settings_settable()) {
            info("note", "Note", "The clock of the PC is set in Windows");
            return out;
        }
        int rc = 0;
        const std::string show = run_command("timedatectl show -p NTP -p NTPSynchronized -p Timezone", &rc);
        settable_ = rc == 0;
        if(!settable_) { info("note", "Note", "timedatectl (systemd) is not available: the clock cannot be set here"); return out; }
        std::map<std::string, std::string> kv;
        for(const std::string& line : split_lines(show))
            if(const size_t eq = line.find('='); eq != std::string::npos) kv[line.substr(0, eq)] = line.substr(eq + 1);
        ntp_ = kv["NTP"] == "yes";
        info("zone", "Time zone", kv["Timezone"].empty() ? "-" : kv["Timezone"]);
        info("synced", "Synchronised", kv["NTPSynchronized"] == "yes" ? "Yes" : "No");
        SettingField auto_; auto_.key = "ntp"; auto_.label = "Automatic (NTP)"; auto_.type = SettingField::Type::Bool; auto_.value = ntp_ ? "1" : "0";
        out.push_back(auto_);
        date_ = now_text("%Y-%m-%d");
        time_ = now_text("%H:%M");
        // (rollers, not the text keyboard: "-" and ":" had to be found and typed, #805)
        auto pick = [&](const char* key, const char* label, SettingField::Type type, std::string value) {
            SettingField s; s.key = key; s.label = label; s.type = type; s.value = std::move(value); out.push_back(s);
        };
        pick("date", "Date", SettingField::Type::Date, date_);
        pick("time", "Time", SettingField::Type::Time, time_);
        // a Raspberry Pi has no clock of its own that runs while it is off
        std::error_code ec;
        if(!std::filesystem::exists("/dev/rtc0", ec) && !std::filesystem::exists("/dev/rtc", ec))
            info("rtc", "Note", "No battery clock (RTC): the time is lost when the device is switched off - with Automatic on it comes from the network again");
        return out;
    }

    std::string apply(const std::map<std::string, std::string>& values) override
    {
        if(!os::system_settings_settable()) return "The clock of the PC is set in Windows";
        if(!settable_) return "timedatectl (systemd) is not available: the clock cannot be set here";
        auto get = [&](const char* k) { auto it = values.find(k); return it == values.end() ? std::string() : it->second; };
        const bool ntp = get("ntp") == "1";
        const std::string date = trim(get("date"));
        std::string time = trim(get("time"));
        const bool by_hand = date != date_ || time != time_;
        if(ntp != ntp_) {
            if(const std::string why = helper(ntp ? "ntp on" : "ntp off"); !why.empty()) return why;
            operation_log().record("system", "automatic time (NTP)", ntp_ ? "on" : "off", ntp ? "on" : "off");
            ntp_ = ntp;
            confirm_.clear();
            if(ntp || !by_hand) return "";
        }
        if(!by_hand) return "";
        if(ntp) return "The time comes from the network (NTP): switch Automatic off to set it by hand";
        if(!clock_entry_ok(date, time)) return "The date is like 2026-12-13 and the time like 08:30";
        // A jump of the clock moves what is set against it (logs, alarms, schedules): Apply a second time.
        const std::string want = date + " " + time;
        if(want != confirm_) {
            confirm_ = want;
            return "Press Apply again to set the clock to " + want + ": logs, alarms and schedules go by the new time.";
        }
        confirm_.clear();
        const std::string before = now_text("%Y-%m-%d %H:%M:%S");
        if(const std::string why = helper("set " + want); !why.empty()) return why;
        operation_log().record("system", "clock set", before, want);
        return "";
    }


private:
    // root's helper (tools/rpi/hml-time); "" when it worked. (The values have passed clock_entry_ok: digits, '-', ':'.)
    static std::string helper(const std::string& args)
    {
        int rc = 0;
        const std::string out = run_command("sudo -n /usr/local/sbin/hml-time " + args, &rc);
        if(rc == 0) return "";
        // sudo itself (no rule for the helper, or no helper: an install of before #181) - else what the helper or
        // timedatectl said ("Failed to set time: ...")
        if(out.find("sudo:") != std::string::npos || (out.find("hml-time") == std::string::npos && out.find("ailed") == std::string::npos))
            return "The clock cannot be set: run sudo ./tools/rpi/install_service.sh --sudoers in the runtime's folder";
        return trim(out).substr(0, 200);
    }

    bool ntp_ = false, settable_ = false;
    std::string date_, time_;             // what the fields showed: a change of them is a time set by hand
    std::string confirm_;                 // the time Apply was pressed once for (pressed again: set)
};

} // namespace

std::unique_ptr<SettingsPage> make_time_page() { return std::make_unique<TimePage>(); }

} // namespace hml
