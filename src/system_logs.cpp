// System > Operation log, System > System log: the logs of the device on its own system settings, for the person at it
// (who did what; what the runtime says about itself). Read only; behind the level of the system settings like the other
// pages. Exporting stays with the Storage page and "uploads".
#include "system_i18n.hpp"
#include "system_settings.hpp"

namespace hml {
namespace {

class LogPage final : public SettingsPage {
public:
    LogPage(std::string id, std::string title, std::string source) : id_(std::move(id)), title_(std::move(title)), source_(std::move(source)) {}
    std::string id() const override { return id_; }
    std::string title() const override { return title_; }
    bool has_apply() const override { return false; }
    std::vector<SettingField> fields() override { return {}; }
    std::string apply(const std::map<std::string, std::string>&) override { return ""; }

    json custom_rows(bool compact, int font) const override
    {
        const bool op = source_ == "operation";
        json cols = op ? (compact ? json::array({ "time", "user", "target", "new" }) : json::array({ "time", "user", "screen", "target", "old", "new" }))
                       : (compact ? json::array({ "time", "level", "message" }) : json::array({ "time", "level", "source", "message" }));
        json labels = { { "empty", sys_text("No entries") }, { "time", sys_text("Time") }, { "user", sys_text("User") }, { "screen", sys_text("Screen") },
                        { "target", sys_text("Target") }, { "old", sys_text("Before") }, { "new", sys_text("After") }, { "level", sys_text("Level") },
                        { "source", sys_text("Source") }, { "message", sys_text("Message") } };
        json w = { { "type", "log_view" }, { "source", source_ }, { "w", "100%" }, { "h", "100%" }, { "rows", compact ? 4 : 7 },
                   { "columns", cols }, { "labels", labels }, { "style", { { "font", font } } } };
        // (#729: on a small display the room goes to what was done - "Screen: alarms" - not to a user column that is
        // often empty)
        if(op && compact) w["widths"] = { { "user", 80 }, { "new", 96 } };
        return json::array({ w });
    }

private:
    std::string id_, title_, source_;
};

} // namespace

std::unique_ptr<SettingsPage> make_operation_log_page() { return std::make_unique<LogPage>("oplog", "Operation log", "operation"); }
std::unique_ptr<SettingsPage> make_system_log_page() { return std::make_unique<LogPage>("syslog", "System log", "system"); }

} // namespace hml
