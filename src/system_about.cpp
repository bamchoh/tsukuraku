// System > About: the name and the addresses of the device, the project, the display, the version of the runtime,
// and whether the logs can be written. A SettingsPage like the others, with nothing to apply.
// (The parts of the system settings: see system_internal.hpp.)
#include "system_internal.hpp"

#include <cctype>
#include <filesystem>
#include "logdb.hpp"
#include "project.hpp"
#include "system_i18n.hpp"
#include "util.hpp"
#include "lvgl.h"

namespace hml {

namespace {

const char* backend_name()
{
#if defined(HML_BACKEND_FBDEV)
    return "fbdev";
#elif defined(HML_BACKEND_DRM)
    return "drm";
#else
    return "sdl";
#endif
}

class AboutPage final : public SettingsPage {
public:
    explicit AboutPage(Project& proj) : proj_(proj) {}
    std::string id() const override { return "about"; }
    std::string title() const override { return "About"; }
    // (the tile of the menu says it too: the page itself is the last place an operator looks)
    std::string summary() override { return LogDb::write_problem().empty() ? proj_.info().title : proj_.info().title + " - " + sys_text("logs cannot be written"); }
    bool has_apply() const override { return false; }
    // "alarm.db (the disk is full)", "and 1 more": the file's name, not its path; the reasons SQLite gives, in words
    static std::string log_problem()
    {
        const auto all = LogDb::write_problems();
        if(all.empty()) return sys_text("recorded");
        std::string why = all.front().second;
        const std::string low = [&] { std::string s = why; for(char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }();
        if(low.find("full") != std::string::npos) why = "the disk is full";
        else if(low.find("readonly") != std::string::npos || low.find("read-only") != std::string::npos) why = "the storage is read-only";
        else if(low.find("locked") != std::string::npos || low.find("busy") != std::string::npos) why = "another program uses it";
        else if(low.find("unable to open") != std::string::npos) why = "it cannot be opened (the folder?)";
        const std::string file = std::filesystem::u8path(all.front().first).filename().u8string();
        return sys_text("cannot be written:") + " " + file + " (" + sys_text(why) + ")"
             + (all.size() > 1 ? " " + vformat(sys_text("and %d more").c_str(), static_cast<int>(all.size() - 1)) : std::string());
    }
    std::vector<SettingField> fields() override
    {
        const ProjectInfo& info = proj_.info();
        auto f = [](const char* key, const char* label, std::string value) {
            SettingField s; s.key = key; s.label = label; s.type = SettingField::Type::Info; s.value = std::move(value); return s;
        };
        return {
            f("host", "Host name", hostname()),
            f("ip", "IP address", local_ip_addresses()),
            f("project", "Project", info.title),
            f("file", "Project file", info.path),
            f("display", "Display", vformat("%s %dx%d", backend_name(), info.width, info.height)),
            f("version", "Runtime", vformat("Tsukuraku %s, built %s, LVGL %d.%d.%d", HML_VERSION, __DATE__, LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH)),
            f("logs", "Logs", log_problem()),
        };
    }
    std::string apply(const std::map<std::string, std::string>&) override { return ""; }

private:
    Project& proj_;
};

} // namespace

std::unique_ptr<SettingsPage> make_about_page(Project& proj) { return std::make_unique<AboutPage>(proj); }

} // namespace hml
