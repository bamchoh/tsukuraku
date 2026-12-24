#include <map>
#include <set>
#include "retain.hpp"
#include "locale_fmt.hpp"
#include "logdb.hpp"
#include "log_jobs.hpp"
#include "sys_tags.hpp"
#include "project.hpp"
#include "device_state.hpp"
#include "health.hpp"
#include "scanner.hpp"
#include "project_archive.hpp"
#include "project_files.hpp"
#include "schedule.hpp"
#include "alarm.hpp"
#include "clock_tags.hpp"
#include "data_log.hpp"
#include "driver.hpp"
#include "operation_log.hpp"
#include "script.hpp"
#include "system_log.hpp"
#include "system_settings.hpp"
#include "texts.hpp"
#include "data_transfer.hpp"
#include "mail.hpp"
#include "upload.hpp"
#include "screen_saver.hpp"
#include "sound.hpp"
#include "system_access.hpp"
#include <algorithm>
#include "recipe.hpp"
#include "alarm_summary_view.hpp"
#include "alarm_view.hpp"
#include "tag.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "util.hpp"
#include <fstream>
#include <functional>
#include "held_feedback.hpp"
#include <sstream>

namespace hml {
namespace {

std::optional<std::string> read_file(const std::string& path)
{
    std::ifstream f(path, std::ios::binary);
    if(!f) return std::nullopt;
    std::stringstream ss;
    ss << f.rdbuf();
    std::string text = ss.str();
    if(text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);   // UTF-8 BOM
    }
    return text;
}

// Parse a JSON file; comments (// and /* */) are tolerated. Returns a null json on failure.
json parse_json_file(const std::string& path)
{
    auto text = read_file(path);
    if(!text) { HML_ERROR("cannot read '%s'", path.c_str()); return nullptr; }
    // (not nested deeper than kMaxJsonDepth: what reads the JSON later calls itself once per level)
    std::string why;
    json j = parse_json_text(*text, &why);
    if(!j.is_discarded()) return j;
    HML_ERROR("'%s': %s", path.c_str(), why.c_str());
    return nullptr;
}

// A size of the display in pixels: 1 .. kMaxDisplaySide, a whole number. (60000 x 60000 ended the runtime in the first
// buffer it asked for, 200000 in a division by zero - a project is read on the designer's PC before anybody decides to
// trust it.)
constexpr int kMaxDisplaySide = 8192;
bool display_side(const json& d, const char* key, int dflt, int& out)
{
    const json* v = jget(d, key);
    const double n = v ? jscalar_to_number(*v, -1) : dflt;
    if(n >= 1 && n <= kMaxDisplaySide && n == static_cast<int>(n)) { out = static_cast<int>(n); return true; }
    HML_ERROR("display.%s must be a whole number 1 .. %d (it is %s): the project is not started", key, kMaxDisplaySide, v ? json_text(*v).c_str() : "?");
    return false;
}

} // namespace

// project.local.json: { "drivers": { "<key>": { "host": "...", "enabled": false } } } written by the
// system settings screens. Scalars override the matching driver object; the project file itself
// is never modified.
void Project::apply_local_overlay()
{
    base_drivers_ = root_.is_object() && root_.contains("drivers") ? root_["drivers"] : json();
    local_users_ = json();
    local_screen_saver_ = json();
    local_schedules_ = json();
    local_mail_ = json();
    local_uploads_ = json();
    local_sound_ = json();
    local_remote_ = json();
    local_window_ = json();
    std::string path = local_overlay_path();
    std::ifstream probe(path, std::ios::binary);
    if(!probe) return;
    probe.close();
    json overlay = parse_json_file(path);
    if(!overlay.is_object()) return;
    if(const json* lu = jget(overlay, "users")) local_users_ = *lu;
    if(const json* ls = jget(overlay, "screen_saver")) local_screen_saver_ = *ls;
    if(const json* lc = jget(overlay, "schedules")) local_schedules_ = *lc;
    if(const json* lm = jget(overlay, "mail")) local_mail_ = *lm;
    if(const json* lu = jget(overlay, "uploads")) local_uploads_ = *lu;
    if(const json* lo = jget(overlay, "sound")) local_sound_ = *lo;
    // (who may look at and operate this device from the network: only what was set on this device - a project folder
    // that brings its own project.local.json would open it with its author's password; device_state.hpp)
    if(const json* lr = jget(overlay, "remote")) {
        if(local_remote_trusted(path)) local_remote_ = *lr;
        else HML_WARN("project.local.json: its remote viewing settings (\"remote\") were not made on this device (the file came with the "
                      "project folder, or was edited by hand): they are not used. Set them at System > Remote.");
    }
    if(const json* lw = jget(overlay, "window")) local_window_ = *lw;
    const json* od = jget(overlay, "drivers");
    json* drivers = root_.is_object() && root_.contains("drivers") && root_["drivers"].is_array() ? &root_["drivers"] : nullptr;
    if(!od || !od->is_object() || !drivers) return;
    std::vector<std::string> keys = driver_names(drivers);
    // a key is the settings of ONE driver: the first of the name (a second one of the name is not started - driver.cpp
    // load; its settings were the first one's, and it talked to the first one's PLC - review of #486, Q5B-2)
    std::set<std::string> used;
    int applied = 0;
    for(size_t i = 0; i < keys.size(); i++) {
        if(!used.insert(keys[i]).second) continue;
        const json* o = jget(*od, keys[i].c_str());
        if(!o || !o->is_object()) continue;
        json& cfg = (*drivers)[i];
        for(auto it = o->begin(); it != o->end(); ++it) {
            if(it.value().is_object() || it.value().is_array()) continue;
            cfg[it.key()] = it.value();
            applied++;
        }
    }
    if(applied) HML_INFO("project.local.json: %d driver setting(s) applied", applied);
    // (the settings of "modbus_tcp#2" that 0.11.0 wrote, of a driver renamed or taken out: said, never given to another)
    for(auto it = od->begin(); it != od->end(); ++it)
        if(!used.count(it.key()) && overlay_unmatched_said_.insert(it.key()).second)
            HML_WARN("project.local.json: settings for '%s' match no driver - kept, not used", it.key().c_str());
}

const json* Project::driver_config(const std::string& key) const
{
    const json* drivers = jget(root_, "drivers");
    std::vector<std::string> keys = driver_names(drivers);
    for(size_t i = 0; i < keys.size(); i++) if(keys[i] == key) return &(*drivers)[i];
    return nullptr;
}

const json* Project::driver_base_config(const std::string& key) const
{
    std::vector<std::string> keys = driver_names(&base_drivers_);
    for(size_t i = 0; i < keys.size(); i++) if(keys[i] == key) return &base_drivers_[i];
    return nullptr;
}

// The transfers hold on to the drivers: gone before them, back after them.
// "simulation": the items of a sim driver, kept apart from the device drivers (a demo may be
// changed without touching the connection to the PLC). Off with "enabled": false.
// The tags a PLC driver reads (their device is a PLC, by a row that is not write-only - tag_devices): they hold their
// initial values until the PLC answers, and the alarms on them wait for that (Tag::waiting_for_device)
static void mark_device_fed_tags(const json* drivers)
{
    for(const TagDevice& d : tag_devices(drivers))
        if(d.writes && d.reads)
            if(Tag* t = tags().find(d.tag)) t->set_device_fed(true);
}

// Every tag knows its one device (data_transfer.hpp tag_devices): the driver a write of it goes to (write_tag: the PLC
// whose map has it, not an MQTT broker it is also published to) and whose connection its value depends on (the stale
// look, "Alarms not checked"). Set again at every load: a row taken out at Driver Apply is gone too. Each tag's device
// replaces the old one at once: a write from the MQTT / OPC UA server thread meanwhile sees the old driver or the new
// one, never none for a PLC tag (Tag::set_device).
void mark_device_drivers(const json* drivers_cfg)
{
    std::map<std::string, Tag::Device> next;
    for(const TagDevice& d : tag_devices(drivers_cfg)) next.emplace(d.tag, Tag::Device{ d.driver, d.writes, d.reads });
    for(Tag* t : tags().all()) {
        auto it = next.find(t->name());
        t->set_device(it != next.end() ? std::move(it->second) : Tag::Device{});
    }
}

bool simulation_on(const json* sim)
{
    const json* items = sim && sim->is_object() ? jget(*sim, "items") : nullptr;
    return items && jbool(*sim, "enabled", true) && items->is_array() && !items->empty();   // (an empty list moves nothing: not "on")
}

json simulation_driver(const json& section)
{
    return json::array({ json{ { "type", "sim" }, { "name", "simulation" }, { "items", section["items"] } } });
}

// sys.sim.active: 1 when values of the project are simulated (the "simulation" section, or a "sim"
// driver that is on): screens can say so ("SIMULATION").
static void update_sim_tag(const json& root)
{
    bool on = simulation_on(jget(root, "simulation"));
    if(const json* d = jget(root, "drivers"); d && d->is_array())
        for(const json& cfg : *d) on = on || (iequals(jstr(cfg, "type", ""), "sim") && jbool(cfg, "enabled", true));
    Tag* t = tags().find("sys.sim.active");
    Value v = Value::number(on ? 1 : 0, TagType::Bool);
    if(!t) tags().create("sys.sim.active", TagType::Bool, &v, false, 0, 0);
    else t->set(v, nullptr);
}

// The runtime's own tags a project may name wherever a tag is - a column of a data log group, the tag of an alarm, the
// trigger of a script, a binding - exist from here on, before any of those looks its tags up. Each was made by its part
// when that part started: the data log starts before the alarms and the recipes, the scripts are read before the first
// screen, and `--check` never starts the watch of the connections. So "sys.alarm.active" in a data log group was "unknown
// tag" (a warning in the log, the column left out), a script was never run by "sys.screen", and `--check` refused the
// documented sys.comm.* tags (review 5, FR11). Made here with the type and the first value their part gives them; the
// part finds the tag and goes on writing it.
static void make_runtime_tags(const json& root)
{
    auto make = [](const std::string& name, TagType type) {
        if(tags().find(name)) return;
        const Value v = type == TagType::String ? Value::string("") : Value::number(0, type);
        tags().create(name, type, &v, false, 0, 0);
    };
    make("sys.screen", TagType::String);
    for(const char* n : { "sys.alarm.active", "sys.alarm.unacked", "sys.alarm.shelved", "sys.alarm.flood", "sys.alarm.unchecked" }) make(n, TagType::Int);
    for(const char* n : { "sys.alarm.latest", "sys.alarm.latest_severity" }) make(n, TagType::String);
    for(const char* n : { "sys.comm.down", "sys.comm.no_value", "sys.comm.old" }) make(n, TagType::Int);
    for(const char* n : { "sys.comm.drivers", "sys.comm.no_value_tags" }) make(n, TagType::String);
    make("sys.recipe.status", TagType::String);
    if(const json* rc = jget(root, "recipes"); rc && rc->is_object())
        if(const json* books = jget(*rc, "books"); books && books->is_array())
            for(const json& b : *books)
                if(const std::string name = jstr(b, "name", ""); b.is_object() && !name.empty())
                    for(const char* k : { ".selected", ".written" }) make("sys.recipe." + name + k, TagType::String);
    if(users().enabled()) for(const char* n : { "sys.login.user", "sys.login.pin", "sys.login.message" }) make(n, TagType::String);
}

void start_log_watch()
{
    // looked at twice a second; once for the whole run (also over reloads of the project)
    static lv_timer_t* log_watch = nullptr;
    if(log_watch || !lv_is_initialized()) return;
    log_watch = lv_timer_create([](lv_timer_t*) {
        if(Tag* t = tags().find("sys.log.error")) {
            const bool bad = !LogDb::write_problem().empty();
            if((t->get_number() != 0) != bad) t->set_number(bad ? 1 : 0, nullptr);
        }
    }, 500, nullptr);
}

static int load_drivers_and_transfers(const json& root)
{
    // (the tags know their drivers before any driver runs: an MQTT message or an OPC UA write to a PLC tag that comes
    // as soon as its driver started is checked against the PLC - which is not running yet: refused, write_tag.cpp)
    mark_device_drivers(jget(root, "drivers"));
    int n = drivers().load(jget(root, "drivers"));
    if(simulation_on(jget(root, "simulation"))) {
        const json one = simulation_driver(*jget(root, "simulation"));
        n += drivers().load(&one);
    }
    transfers().load(jget(root, "transfers"), jget(root, "drivers"), drivers());
    return n;
}

// The "held_feedback" of every held button (on_press and on_release) of the screens - held_feedback.hpp: the alarms make
// one alarm for each tag. All screens, not only those built yet (they are built later, one at a time): it is checked
// always. (A template's "${...}" is the screen's: left out.)
// Every widget of every screen of the project (inline or a file), the children too
static void each_widget(const json& root, const std::string& dir, const std::function<void(const json&)>& fn)
{
    std::function<void(const json&, int)> walk = [&](const json& w, int depth) {
        if(!w.is_object() || depth > 64) return;
        fn(w);
        if(const json* ch = jget(w, "children"); ch && ch->is_array()) for(const json& c : *ch) walk(c, depth + 1);
    };
    const json* screens = jget(root, "screens");
    if(!screens || !screens->is_array()) return;
    for(const json& s : *screens) {
        if(!s.is_string()) { walk(s, 0); continue; }
        const std::string file = project_file_path(s.get<std::string>(), dir, "screens");
        if(file.empty()) continue;
        const json def = parse_json_file(file);
        walk(def, 0);
    }
}

static std::vector<HeldFeedback> held_feedback_uses(const json& root, const std::string& dir)
{
    std::vector<HeldFeedback> out;
    each_widget(root, dir, [&](const json& w) {
        if(const json* hf = jget(w, "held_feedback"); hf && jget(w, "on_press") && jget(w, "on_release"))
            if(auto f = parse_held_feedback(*hf); f && f->tag.find("${") == std::string::npos) out.push_back(*f);
    });
    return out;
}

// The screens or the drivers were loaded again (F5, Driver Apply): the lasting "Not sent" sign of a held button's OFF
// (driver.hpp WriteNotice) goes when no held button's on_release writes its tag any more, or no driver writes the tag -
// nothing on the screens could switch it off, and the sign stayed for good. (An on_release that runs a script, or a
// template's "${...}" tag: which tags it writes is not known - the signs stay.)
static void prune_release_signs(const json& root, const std::string& dir)
{
    std::vector<std::string> written;
    bool unknown = false;
    each_widget(root, dir, [&](const json& w) {
        if(const json* rel = jget(w, "on_release")) unknown = !action_writes(*rel, written) || unknown;
    });
    const std::set<std::string> held(written.begin(), written.end());
    write_notices_prune([&](const std::string& name) {
        const Tag* t = tags().find(name);
        if(!t || t->write_driver().empty()) return false;
        return unknown || held.count(name) > 0;
    });
}

// The screens were read again (F5, "reload", a language switch): the held buttons they have now. When their alarms differ
// from those loaded - a button got or lost its "held_feedback", another tag, another delay - the alarms are loaded again
// (their state is read back from the history, as at a start: an active alarm stays active and is not recorded twice).
// A list from before kept an alarm whose button is gone, or missed a new one, until a restart.
void Project::reload_held_alarms()
{
    if(!alarms_live_) return;
    const std::vector<HeldFeedback> held = jget(root_, "alarms") ? held_feedback_uses(root_, info_.dir) : std::vector<HeldFeedback>{};
    json items = held_feedback_alarm_items(held);
    if(items == held_items_) return;
    HML_INFO("alarms: the held buttons of the screens changed - the alarms are loaded again");
    alarms().load(jget(root_, "alarms"), alarm_dir_, false, jget(root_, "drivers"), &held);
    held_items_ = std::move(items);
}

int Project::restart_drivers()
{
    // A button that is held now (by another finger, a viewer of the remote display): its on_release runs first, and what
    // it writes is handed to the drivers, which let it go out before they stop (DriverRegistry::stop_all) - as when the
    // runtime stops or the screens are built again. The new drivers knew nothing of the press, and the PLC kept the ON.
    {
        TagGuardSuspend not_the_page;                // (this runs inside a page's "Apply": the actions are the project's)
        if(ui().release_held("the drivers are started again")) tags().dispatch(false);
    }
    transfers().clear();
    drivers().stop_all();
    json fresh = parse_json_file(info_.path);
    if(!fresh.is_null()) root_ = std::move(fresh);
    apply_local_overlay();
    // (the system pages are not refreshed here: unsaved edits on other pages must survive an Apply)
    const int n = load_drivers_and_transfers(root_);
    prune_release_signs(root_, info_.dir);
    return n;
}

// A file the project names: inside its folder, or "" (and an error in the log) - project_files.hpp
std::string Project::resolve_path(const std::string& rel, const char* what) const
{
    return project_file_path(rel, info_.dir, what);
}

bool Project::load(const std::string& path)
{
    info_ = ProjectInfo{};
    info_.path = path;
    overlay_unmatched_said_.clear();
    size_t slash = path.find_last_of("/\\");
    info_.dir = slash == std::string::npos ? "." : path.substr(0, slash);

    root_ = parse_json_file(path);
    if(root_.is_null()) return false;
    apply_local_overlay();

    info_.title = jstr(root_, "title", "Tsukuraku");
    const json* disp = jget(root_, "display");
    const json  none = json::object();
    const json& d = disp ? *disp : none;
    if(!display_side(d, "width", 800, info_.width) || !display_side(d, "height", 480, info_.height)) return false;
    info_.zoom = jnum(d, "zoom", 1.0);
    // (the window of a PC is width x zoom: a zoom of 1000 asked for a window no PC has the memory for)
    if(!(info_.zoom >= 0.25 && info_.zoom <= 8) || info_.width * info_.zoom > 2 * kMaxDisplaySide || info_.height * info_.zoom > 2 * kMaxDisplaySide) {
        HML_WARN("display.zoom must be 0.25 .. 8, and the window not larger than %d pixels (got %g); using 1", 2 * kMaxDisplaySide, info_.zoom);
        info_.zoom = 1.0;
    }
    info_.rotation = static_cast<int>(jnum(d, "rotation", 0));
    if(info_.rotation % 90 != 0 || info_.rotation < 0 || info_.rotation > 270) {
        HML_WARN("display.rotation must be 0, 90, 180 or 270 (got %d); using 0", info_.rotation);
        info_.rotation = 0;
    }
    // Linux fbdev/drm drivers derive the DPI from the (often wrong) physical size the kernel
    // reports; fix it so that the theme looks the same on every backend.
    info_.dpi = static_cast<int>(jnum(d, "dpi", 130));
    if(info_.dpi < 50 || info_.dpi > 600) {
        HML_WARN("display.dpi must be 50..600 (got %d); using 130", info_.dpi);
        info_.dpi = 130;
    }
    info_.max_fps = static_cast<int>(jnum(d, "max_fps", 60));
    if(info_.max_fps < 1 || info_.max_fps > 120) {
        HML_WARN("display.max_fps must be 1..120 (got %d); using 60", info_.max_fps);
        info_.max_fps = 60;
    }
    info_.draw_share = static_cast<int>(jnum(d, "draw_share", 50));
    if(info_.draw_share < 10 || info_.draw_share > 100) {
        HML_WARN("display.draw_share must be 10..100 (got %d); using 50", info_.draw_share);
        info_.draw_share = 50;
    }
    info_.fbdev = jstr(d, "fbdev", "");
    info_.drm = jstr(d, "drm", "");
    info_.input = jstr(d, "input", "");
    info_.console = jstr(d, "console", "/dev/tty1");
    info_.splash = jstr(d, "splash", "");
    info_.splash = resolve_path(info_.splash, "display.splash");
    info_.splash_bg = parse_color(jstr(d, "splash_bg", ""), lv_color_black());
    if(const json* touch = jget(d, "touch")) {
        info_.touch_swap_axes = jbool(*touch, "swap_axes", false);
        info_.touch_filter = parse_touch_filter(touch);
        const json* calib = jget(*touch, "calibration");
        if(calib && calib->is_array() && calib->size() == 4) {
            info_.touch_has_calib = true;
            for(size_t i = 0; i < 4; i++) info_.touch_calib[i] = static_cast<int>(jscalar_to_number((*calib)[i]));
        }
    }

    set_display_locale(jget(root_, "locale"));      // how dates and numbers are written on the screen
    const json* theme = jget(root_, "theme");
    const json& t = theme ? *theme : none;
    info_.dark = jbool(t, "dark", true);
    set_keyboard_light(!info_.dark);
    info_.primary = parse_color(jstr(t, "primary", ""), lv_palette_main(LV_PALETTE_BLUE));
    info_.secondary = parse_color(jstr(t, "secondary", ""), lv_palette_main(LV_PALETTE_RED));
    info_.start_screen = jstr(root_, "start_screen", "");

    // system log ("system_log"): off unless the section exists
    if(const json* lg = jget(root_, "system_log"); lg && lg->is_object()) {
        info_.system_log.enabled = jbool(*lg, "enabled", true);
        // (as the other logs - parse_log_config: a .db file inside the project only; it could be put anywhere)
        std::string rel = jstr(*lg, "path", "logs/system.db");
        if(rel.size() <= 3 || rel.compare(rel.size() - 3, 3, ".db") != 0 || !project_rel_path(rel)) {
            HML_WARN("log path '%s': only a .db file inside the project folder - '%s' is used", rel.c_str(), "logs/system.db");
            rel = "logs/system.db";
        }
        info_.system_log.path = resolve_path(rel, "system_log.path");
        std::string level = jstr(*lg, "level", "info");
        info_.system_log.level = log_level_from_name(level, LogLevel::Info);
        if(!iequals(level, log_level_name(info_.system_log.level))) HML_WARN("system_log.level must be info, warn or error (got '%s'); using info", level.c_str());
        info_.system_log.retention_days = static_cast<int>(jnum(*lg, "retention_days", 30));
        std::string few;
        info_.system_log.max_rows = log_max_rows(*lg, 100000, &few);
        if(!few.empty()) HML_WARN("system_log: %s", few.c_str());
        if(info_.system_log.retention_days < 0) info_.system_log.retention_days = 0;
        if(info_.system_log.max_rows < 0) info_.system_log.max_rows = 0;
    }

    // tags
    const json* tag_list = jget(root_, "tags");
    if(!tag_list || !tag_list->is_array()) HML_WARN("project has no \"tags\" array");
    else {
        int n = 0;
        // "retain": the values kept in logs/retain.json start the tags instead of "init" (retain.hpp, #794)
        retain().load(info_.dir + "/logs/retain.json");
        for(const json& tj : *tag_list) {
            auto name = jstr_opt(tj, "name");
            if(!name) { HML_WARN("tag without \"name\" skipped"); continue; }
            if(!hml_tag_name_ok(*name)) HML_WARN("tag '%s': a tag name is letters, digits and _ (no dot: kept for now, rename it)", name->c_str());
            TagType type = type_from_name(jstr(tj, "type", ""), TagType::Float);
            Value init;
            const json* iv = jget(tj, "init");
            if(iv && iv->is_string()) init = Value::string(iv->get<std::string>());
            else if(iv && iv->is_boolean()) init = Value::number(iv->get<bool>(), TagType::Bool);
            else init = Value::number(iv ? jscalar_to_number(*iv) : 0);
            bool has_limits = jhas(tj, "min") || jhas(tj, "max");
            double min = jnum(tj, "min", -1e300), max = jnum(tj, "max", 1e300);
            Value kept;
            if(jbool(tj, "retain", false)) retain().mark(*name);
            if(retain().initial(*name, type, kept)) {
                // (limits made narrower since: the kept value outside them is not taken)
                if(has_limits && !kept.is_string() && (kept.num < min || kept.num > max))
                    HML_WARN("tag '%s': the retained value %s is outside min / max now: it starts from \"init\"", name->c_str(), kept.format().c_str());
                else init = kept;
            }
            if(tags().create(*name, type, &init, has_limits, min, max)) n++;
        }
        HML_INFO("%d tags created", n);
        // "from": the tags each is made from (Tag::sources, #718) - once all are there
        for(const json& tj : *tag_list) {
            const json* from = jget(tj, "from");
            Tag* made = tags().find(jstr(tj, "name", ""));
            if(!made) continue;
            std::vector<const Tag*> sources;
            if(!from) { made->set_sources({}); continue; }
            for(const json& f : from->is_array() ? *from : json::array({ *from })) {
                const Tag* s = f.is_string() ? tags().find(f.get<std::string>()) : nullptr;
                if(s && s != made) sources.push_back(s);
                else HML_WARN("tag '%s': \"from\" %s is not another tag (left out)", made->name().c_str(), json_text(f).c_str());
            }
            made->set_sources(std::move(sources));
        }
    }
    // sys.date / sys.time / sys.datetime (clock_tags.hpp)
    poll_clock_tags();
    update_sim_tag(root_);
    health_create_tags();                            // sys.health.* (health.hpp)
    scanner().configure(jget(root_, "scanner"));    // a reader that types (scanner.hpp)
    // sys.log.error: 1 while a log cannot be written (a banner or an alarm can say it)
    {
        Value v = Value::number(0, TagType::Bool);
        if(!tags().find("sys.log.error")) tags().create("sys.log.error", TagType::Bool, &v, false, 0, 0);
        log_jobs().create_tags();                    // sys.export.* (log_jobs.hpp)
        if(lv_is_initialized()) start_log_watch();   // (else main() starts it after lv_init: the project is loaded before)
    }

    // the corner that opens the system settings without a button of the project ("system_access")
    system_access().configure(jget(root_, "system_access"));

    // users and levels ("users"); a list edited on the device comes from project.local.json
    users().load(jget(root_, "users"), local_users_.is_null() ? nullptr : &local_users_, local_overlay_path());

    // the screen goes dark after a while without input ("screen_saver")
    screen_saver().configure(jget(root_, "screen_saver"), local_screen_saver_.is_null() ? nullptr : &local_screen_saver_, local_overlay_path());
    scheduler().load(jget(root_, "schedules"), local_schedules_.is_null() ? nullptr : &local_schedules_, local_overlay_path());
    mail().configure(jget(root_, "mail"), local_mail_.is_null() ? nullptr : &local_mail_, info_.dir, local_overlay_path(), info_.title);
    alarms().set_listener(mail().configured() ? std::function<void(const AlarmEvent&)>([](const AlarmEvent& e) { mail().on_alarm(e); }) : nullptr);
    uploads().configure(jget(root_, "uploads"), local_uploads_.is_null() ? nullptr : &local_uploads_, info_.dir, local_overlay_path(), info_.title);
    sound().configure(jget(root_, "sound"), local_sound_.is_null() ? nullptr : &local_sound_, info_.dir, local_overlay_path());

    // languages and texts ("@id"), and the font they are drawn with
    texts().load(root_);
    texts().set_on_change([] { project().rebuild_screens(); });
    {
        std::string font = jstr(jget(root_, "font") ? *jget(root_, "font") : json::object(), "file", "");
        set_font_file(resolve_path(font, "font.file"));
    }
    register_language_actions();

    // built-in system settings pages (About, Network, one per driver) and their "sys.*" tags
    register_builtin_pages(system_settings(), *this);
    system_settings().create_tags();
    make_runtime_tags(root_);

    HML_INFO("project '%s' loaded (%dx%d)", info_.title.c_str(), info_.width, info_.height);
    return true;
}

void Project::apply_theme(lv_display_t* disp)
{
    const json* theme = jget(root_, "theme");
    const json* font = jget(theme, "font");
    // (with a font file: its size 16 unless the theme says otherwise)
    const lv_font_t* f = font ? font_from_json(font) : has_font_file() && font_of_size(16) ? font_of_size(16) : LV_FONT_DEFAULT;
    lv_theme_t* th = lv_theme_default_init(disp, info_.primary, info_.secondary, info_.dark, f);
    lv_display_set_theme(disp, th);
    // The theme gives its font to screens only. What is put on the layers above them (popups,
    // dialogs) inherits from the layer: without this, text there is in the built-in font, which
    // has no Japanese.
    for(lv_obj_t* layer : { lv_display_get_layer_top(disp), lv_display_get_layer_sys(disp) })
        if(layer) lv_obj_set_style_text_font(layer, f, LV_PART_MAIN);
    fonts_release_unused();                                  // (the font of a file before, that the theme had)
}

int Project::start_drivers()
{
    return load_drivers_and_transfers(root_);
}

void Project::start_logs(bool read_only, const std::string& log_dir)
{
    const std::string& dir = log_dir.empty() ? info_.dir : log_dir;
    // --check (log_dir: a folder that is thrown away) runs the project's scripts as on the device, but nothing of it may
    // leave the check: no mail queued in the project, no upload, no file exported or written (another project's scripts
    // run on the designer's PC when "What changed" renders it)
    const bool check = !log_dir.empty();
    data_log().load(jget(root_, "data_log"), dir, read_only);
    uploads().set_read_only(read_only || check);
    mail().set_read_only(read_only || check);                    // (before the alarms are looked at: an alarm of a check mails nobody)
    // the tags a PLC driver reads: they hold their initial value until it answers (the alarms wait for it)
    if(!read_only) mark_device_fed_tags(jget(root_, "drivers"));
    {
        const std::vector<HeldFeedback> held = read_only || !jget(root_, "alarms") ? std::vector<HeldFeedback>{} : held_feedback_uses(root_, info_.dir);
        alarms().load(jget(root_, "alarms"), dir, read_only, jget(root_, "drivers"), &held);
        held_items_ = held_feedback_alarm_items(held);
        alarm_dir_ = dir;
        alarms_live_ = !read_only;
    }
    operation_log().load(jget(root_, "operation_log"), dir, read_only);
    if(read_only) return;
    recipes().load(jget(root_, "recipes"), info_.dir);
    register_recipe_actions();

    // { "action": "call", "fn": "data_log.export", "arg": "<group>" } or "<group>,<file.csv>";
    // without a file the CSV goes next to the database. The other two take the file (or nothing).
    // (where the file goes: project_files.hpp - not anywhere the runtime may write)
    auto target = [this](const std::string& requested, const char* what, std::string& out) { return project_export_target(requested, info_.dir, what, out); };
    // { "action": "call", "fn": "system_log.export", "arg": "<file.csv>" } / Lua: call("system_log.export", path)
    // (as the other exports: it took any path, and wrote lines a script chooses over any file the runtime may write)
    // (they run beside the UI: log_jobs.hpp - the tags sys.export.busy / .status / .error say how far they are)
    ui().register_action("system_log.export", [target](const std::string& arg) {
        std::string path;
        if(!target(arg, "system log", path)) return;
        if(!system_log().is_open()) { HML_ERROR("system log: export failed: system_log is not enabled"); return; }
        if(path.empty()) path = system_log().default_export_path();
        start_export("System log", "", path, system_log().export_job(path));
    });
    ui().register_action("data_log.export", [target](const std::string& arg) {
        size_t comma = arg.find(',');
        std::string group = arg.substr(0, comma), path;
        if(!target(comma == std::string::npos ? "" : arg.substr(comma + 1), "data log", path)) return;
        if(!data_log().db().is_open()) { HML_ERROR("data log: export failed: the data log is not enabled"); return; }
        std::vector<std::string> groups = group.empty() ? data_log().groups() : std::vector<std::string>{ group };
        for(const std::string& g : groups) {
            const std::string file = path.empty() ? data_log().db().export_path("data-" + g) : path;
            start_export("Data log", g, file, data_log().export_job(g, file));
        }
    });
    ui().register_action("data_log.sample", [](const std::string& arg) { data_log().sample(arg); });
    register_alarm_actions();
    register_alarm_summary_actions();
    register_sound_actions();
    register_mail_actions();
    register_upload_actions();
    ui().register_action("alarm_log.export", [target](const std::string& arg) {
        std::string path;
        if(!target(arg, "alarm log", path)) return;
        if(!alarms().db().is_open()) { HML_ERROR("alarm log: export failed: no alarms are defined"); return; }
        if(path.empty()) path = alarms().db().export_path("alarm-log");
        start_export("Alarm log", "", path, alarms().export_job(path));
    });
    ui().register_action("operation_log.export", [target](const std::string& arg) {
        std::string path;
        if(!target(arg, "operation log", path)) return;
        if(!operation_log().enabled()) { HML_ERROR("operation log: export failed: the operation log is not enabled"); return; }
        if(path.empty()) path = operation_log().db().export_path("operation-log");
        start_export("Operation log", "", path, operation_log().export_job(path));
    });
    if(check)
        for(const char* name : { "data_log.export", "alarm_log.export", "operation_log.export", "system_log.export", "alarm.export_summary", "mail.send",
                                 "upload.run", "recipe.save", "recipe.delete", "recipe.import", "recipe.export" })
            ui().register_action(name, [n = std::string(name)](const std::string&) { HML_INFO("--check: %s is not run (it would write or send)", n.c_str()); });
}

void Project::stop_logs()
{
    alarms_live_ = false;
    held_items_ = json();
    log_jobs().stop();                  // (an export that runs: it reads the logs that are closed below)
    data_log().clear();
    alarms().clear();
    operation_log().clear();
    recipes().clear();
}

// The screens again, as they are in memory (no file is read, the scripts keep their state):
// after a language switch. The screen shown and the history stay.
void Project::rebuild_screens()
{
    if(lv_display_t* d = lv_display_get_default()) apply_theme(d);
    std::string current = ui().current_screen().value_or("");
    std::vector<std::string> history = ui().history();
    // the system screens follow the language: their texts are made again
    choose_system_language(*this);
    users().update_tags();                                  // (the name of the level, in the new language)
    system_settings().create_tags();
    for(const json& s : system_settings().screens(info_.width, info_.height)) ui().replace_source(s);
    for(const json& s : login_screens(info_.width, info_.height)) ui().replace_source(s);
    ui().rebuild_all();
    if(!current.empty()) ui().show_screen(current, "none", true);
    ui().set_history(history);
    tags().dispatch(true);
}

int Project::build_screens()
{
    stop_build_timer();
    std::string current = ui().current_screen().value_or("");
    std::vector<std::string> history = ui().history();      // keep "Back" working across a reload
    ui().unload_all();

    // Re-read the project file too so that screen list / start screen edits are picked up.
    json fresh = parse_json_file(info_.path);
    if(!fresh.is_null()) {
        root_ = std::move(fresh);
        apply_local_overlay();
        info_.start_screen = jstr(root_, "start_screen", "");
    }
    // Scripts are reloaded with the screens (fresh Lua state). They come first so that
    // { "action": "script" } can be checked against them while the screens are built.
    scripts().load(jget(root_, "scripts"), info_.dir);
    reload_held_alarms();
    prune_release_signs(root_, info_.dir);

    int built = 0;
    std::string first;
    std::vector<std::string> added;                          // the names of the project's screens, in their order
    const json* screens = jget(root_, "screens");
    if(screens && screens->is_array()) {
        for(const json& s : *screens) {
            json owned;
            const json* def = &s;
            if(s.is_string()) {
                const std::string file = resolve_path(s.get<std::string>(), "screens");
                if(file.empty()) continue;
                owned = parse_json_file(file);
                if(owned.is_null()) continue;
                def = &owned;
            }
            // "__..." names are the runtime's own screens (system settings, login): a project screen with such a name could
            // stand in for them (and its buttons would count as pressed on the system screens)
            if(jstr(*def, "name", "").rfind("__", 0) == 0) { HML_WARN("screen '%s' skipped: names starting with \"__\" are the runtime's own", jstr(*def, "name", "").c_str()); continue; }
            // registered now, built when first shown or shortly after startup (see below)
            if(ui().add_screen(*def, info_.dir)) {
                added.push_back(jstr(*def, "name", ""));
                built++;
            }
        }
    }
    // (a screen that is too big with the widgets of its template: taken out again, as one that is too big by itself)
    for(const std::string& gone : ui().drop_overfull_screens()) {
        added.erase(std::remove(added.begin(), added.end(), gone), added.end());
        built--;
    }
    if(!added.empty()) first = added.front();
    // system settings screens (not counted: they are not part of the project)
    for(const json& s : system_settings().screens(info_.width, info_.height)) {
        if(!ui().add_screen(s, info_.dir)) HML_WARN("system screen '%s' could not be built", jstr(s, "name", "?").c_str());
    }
    // the login screen (with "users")
    for(const json& s : login_screens(info_.width, info_.height)) {
        if(!ui().add_screen(s, info_.dir)) HML_WARN("screen '%s' could not be built", jstr(s, "name", "?").c_str());
    }
    users().set_home(!info_.start_screen.empty() ? info_.start_screen : first);
    ui().refresh_access();

    if(built == 0) {
        HML_ERROR("no screens could be built");
        lv_obj_t* l = lv_label_create(lv_screen_active());   // keep something visible
        lv_label_set_text(l, "Tsukuraku: no screens loaded\n(check the console log, press F5 to retry)");
        lv_obj_center(l);
        return 0;
    }

    // Startup scripts run before the first screen is shown (so screen_show scripts can rely on
    // them); if one of them navigates, its choice wins.
    scripts().run_startup();
    if(!ui().current_screen()) {
        const std::string& show = !current.empty() ? current : (!info_.start_screen.empty() ? info_.start_screen : first);
        // (a start screen that needs a login leaves the login screen up: that is not a failure)
        if(!ui().show_screen(show, "none") && !ui().current_screen()) ui().show_screen(first, "none");
    }
    ui().set_history(history);
    tags().dispatch(true);
    HML_INFO("%d screens built, showing '%s'", built, ui().current_screen().value_or("").c_str());
    // Only the screen that is shown has its widgets so far. The others are built one at a time
    // while the application already runs: a large project starts at once, and a mistake in any
    // screen is still reported shortly after startup, not when somebody first opens it.
    // (the timer is the project's: it went on after the project was unloaded or built again - two of them then, and in
    // the tests it built the screens of a later test under it, #423)
    if(ui().build_pending(0) > 0) {
        build_timer_ = lv_timer_create([](lv_timer_t* t) {
            if(ui().build_pending(1) == 0) { static_cast<Project*>(lv_timer_get_user_data(t))->stop_build_timer(); return; }
            // Building a screen can take longer than the period. Count the pause from now, or
            // LVGL would call this again at once, screen after screen, and nothing else would run.
            lv_timer_reset(t);
        }, 20, this);
    }
    return built;
}

void Project::stop_build_timer()
{
    if(build_timer_ && lv_is_initialized()) lv_timer_delete(build_timer_);
    build_timer_ = nullptr;
}

Project::~Project() { stop_build_timer(); }

void Project::unload()
{
    stop_build_timer();
    retain().save_now();                             // (what changed in the last seconds: kept over a quit and a reload)
    retain().clear();
    set_display_locale(nullptr);
    screen_saver().clear();
    system_access().clear();
    scheduler().clear();
    sound().clear();
    alarms().set_listener(nullptr);
    mail().clear();
    uploads().clear();
    transfers().clear();
    scanner().clear();
    // (load() asked to rebuild the screens on a switch of the language: a project unloaded kept being rebuilt - in the
    // tests, a later one's screen was rebuilt under it)
    texts().set_on_change(nullptr);
    root_ = nullptr;
}

Project& project()
{
    static Project instance;
    return instance;
}

} // namespace hml
