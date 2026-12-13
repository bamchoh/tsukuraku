// Review 5 (issue #434), the medium findings of usability and performance: a PIN typed once and blind (U4), the lock of
// the login that did not count (U1), the badge that stayed open over the page (U6), the stale look that could not be
// read (U5), a table at its limits (PCP5).
#include <doctest.h>
#include "check.hpp"
#include "comm_watch.hpp"
#include "driver.hpp"
#include "jsonutil.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "screenshot.hpp"
#include "system_i18n.hpp"
#include "system_settings.hpp"
#include "table_view.hpp"
#include "texts.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "util.hpp"
#include "temp_dir.hpp"

#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <string>
#include <vector>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

struct TempDir {
    hmltest::TempDir tmp{ "hml_review5b_test" };
    fs::path dir = tmp.path();
    TempDir()
    {
        fs::create_directories(dir / "screens");
    }
    std::string path(const std::string& rel) const { return (dir / rel).generic_string(); }
    std::string write(const std::string& rel, const std::string& text)
    {
        std::ofstream f(dir / rel, std::ios::binary);
        f << text;
        return path(rel);
    }
};

std::string tagstr(const std::string& name) { Tag* t = tags().find(name); return t ? t->get().format() : std::string("<none>"); }
double tagnum(const std::string& name) { Tag* t = tags().find(name); return t ? t->get_number() : -999; }

// a clock of the users the test moves by hand
struct Clock {
    uint32_t now = 1000, inactive = 0;
    void install() { users().set_clock([this] { return now; }, [this] { return inactive; }); }
};

void keypad(const std::string& pin)
{
    for(char c : pin) ui().call_action("user.key", std::string(1, c));
    ui().call_action("user.key", "OK");
}

// the widget whose label says `text`, on the screen shown (nullptr: none)
lv_obj_t* with_text(lv_obj_t* root, const std::string& text)
{
    if(lv_obj_check_type(root, &lv_label_class) && text == lv_label_get_text(root)) return lv_obj_get_parent(root);
    for(uint32_t i = 0; i < lv_obj_get_child_count(root); i++)
        if(lv_obj_t* hit = with_text(lv_obj_get_child(root, static_cast<int32_t>(i)), text)) return hit;
    return nullptr;
}

const char* kUsersProject = R"json({
    "start_screen": "main",
    "users": { "max_failures": 3, "lock_s": 30,
               "list": [ { "name": "op", "level": 1, "pin": "1111" }, { "name": "admin", "level": 3, "pin": "0000" } ] },
    "screens": [ { "name": "main", "children": [ { "type": "label", "text": "main" } ] } ] })json";

// the fields of System > Users as a person types them
void users_form(const char* name, int level, const char* pin, const char* again)
{
    TagGuardPass person;
    tags().find("sys.users.name")->set_string(name, nullptr);
    tags().find("sys.users.level")->set_number(level - 1, nullptr);
    tags().find("sys.users.pin")->set_string(pin, nullptr);
    tags().find("sys.users.pin2")->set_string(again, nullptr);
}

} // namespace

// ================================================================ U4: a PIN is typed twice, and asked about

TEST_CASE("review 5 U4: System > Users takes a new PIN only when it is typed twice the same, and asks before it saves a PIN that opens the system settings")
{
    Runtime rt;
    TempDir tmp;
    Project p;
    REQUIRE(p.load(tmp.write("project.json", kUsersProject)));
    REQUIRE(p.build_screens() == 1);
    SystemSettings& sys = system_settings();
    REQUIRE(sys.page("users") != nullptr);
    REQUIRE(users().login("admin", "0000") == Users::LoginResult::Ok);
    REQUIRE(ui().show_screen("__system_users", "none"));
    const std::string local = tmp.path("project.local.json");

    // ---- a slip in one of the two: nothing is saved, and the page says why
    users_form("admin", 3, "4321", "4312");
    sys.command("users", "save");
    CHECK(tagstr("sys.users.status") == "The two PINs are not the same. Type the new PIN twice.");
    CHECK(tagnum("sys.users.ask") == 0);
    CHECK(tagstr("sys.users.name") == "admin");                  // what was typed stays - but never a PIN
    CHECK(tagstr("sys.users.pin") == "");
    CHECK(tagstr("sys.users.pin2") == "");
    users_form("admin", 3, "4321", "");                          // typed once, as before the fix
    sys.command("users", "save");
    CHECK(tagstr("sys.users.status").find("a second time") != std::string::npos);
    CHECK(tagnum("sys.users.ask") == 0);
    users_form("admin", 3, "", "4321");
    sys.command("users", "save");
    CHECK(tagstr("sys.users.status") == "The two PINs are not the same. Type the new PIN twice.");
    users().logout();
    CHECK(users().login("admin", "4321") == Users::LoginResult::WrongPin);
    REQUIRE(users().login("admin", "0000") == Users::LoginResult::Ok);
    CHECK_FALSE(fs::exists(local));

    // ---- twice the same, for a user who opens the system settings: a question first, with what it means
    users_form("admin", 3, "4321", "4321");
    sys.command("users", "save");
    CHECK(tagnum("sys.users.ask") == 1);
    const std::string q = tagstr("sys.users.ask_text");
    CHECK(q.find("Change the PIN of 'admin'?") != std::string::npos);
    CHECK(q.find("You will need this PIN to open the system settings.") != std::string::npos);
    CHECK(q.find("From now on this device keeps its own list of users") != std::string::npos);   // (the first change on the device)
    CHECK_FALSE(fs::exists(local));                              // nothing yet
    sys.command("users", "save_no");
    CHECK(tagnum("sys.users.ask") == 0);
    CHECK(tagstr("sys.users.status") == "Nothing was changed.");
    CHECK_FALSE(fs::exists(local));
    CHECK_FALSE(users().local_list());
    sys.command("users", "save_yes");                            // (a "yes" with no question open does nothing)
    CHECK_FALSE(fs::exists(local));

    users_form("admin", 3, "4321", "4321");
    sys.command("users", "save");
    sys.command("users", "save_yes");
    CHECK(tagstr("sys.users.status") == "'admin' changed.");
    CHECK(tagnum("sys.users.ask") == 0);
    CHECK(users().local_list());
    users().logout();
    CHECK(users().login("admin", "0000") == Users::LoginResult::WrongPin);
    REQUIRE(users().login("admin", "4321") == Users::LoginResult::Ok);

    // ---- a user below the system level, on a device that has its own list already: saved at once (typed twice all the same)
    users_form("op", 1, "2468", "2468");
    sys.command("users", "save");
    CHECK(tagnum("sys.users.ask") == 0);
    CHECK(tagstr("sys.users.status") == "'op' changed.");
    users_form("op", 2, "", "");                                 // the level alone: no PIN, no question
    sys.command("users", "save");
    CHECK(tagstr("sys.users.status") == "'op' changed.");

    // ---- adding a user of the system level asks too (the note about the device's own list is said once only)
    users_form("boss", 3, "7531", "7531");
    sys.command("users", "save");
    CHECK(tagnum("sys.users.ask") == 1);
    CHECK(tagstr("sys.users.ask_text").find("Add 'boss' with this PIN?") != std::string::npos);
    CHECK(tagstr("sys.users.ask_text").find("From now on") == std::string::npos);
    // (what cannot be saved is refused before the question, not after it)
    users_form("bo$$", 3, "7531", "7531");
    sys.command("users", "save");
    CHECK(tagnum("sys.users.ask") == 0);
    CHECK(tagstr("sys.users.status").find("name:") == 0);

    // ---- the page has the second field and the question
    std::string page;
    for(const json& s : sys.screens(480, 320)) if(jstr(s, "name", "") == "__system_users") page = s.dump();
    CHECK(page.find("sys.users.pin2") != std::string::npos);
    CHECK(page.find("users:save_yes") != std::string::npos);
    CHECK(page.find("users:save_no") != std::string::npos);
}

TEST_CASE("review 5 U4: the first change of the users on a device says, before it is saved, that the device keeps its own list from then on")
{
    Runtime rt;
    TempDir tmp;
    Project p;
    REQUIRE(p.load(tmp.write("project.json", kUsersProject)));
    REQUIRE(p.build_screens() == 1);
    SystemSettings& sys = system_settings();
    REQUIRE(users().login("admin", "0000") == Users::LoginResult::Ok);
    REQUIRE(ui().show_screen("__system_users", "none"));

    users_form("nina", 1, "8642", "8642");                       // not a user of the system level: asked because it is the first change
    sys.command("users", "save");
    CHECK(tagnum("sys.users.ask") == 1);
    CHECK(tagstr("sys.users.ask_text").find("Add 'nina'?") != std::string::npos);
    CHECK(tagstr("sys.users.ask_text").find("From now on this device keeps its own list of users") != std::string::npos);
    CHECK(tagstr("sys.users.ask_text").find("system settings") == std::string::npos);
    sys.command("users", "save_no");
    sys.command("users", "delete", "1");                         // deleting is a change as well
    CHECK(tagstr("sys.users.confirm_text").find("From now on this device keeps its own list of users") != std::string::npos);
    sys.command("users", "delete_yes");
    CHECK(users().local_list());
    sys.command("users", "delete", "1");
    CHECK(tagstr("sys.users.confirm_text").find("From now on") == std::string::npos);
    sys.command("users", "delete_no");
}

// ================================================================ U1: the lock of the login

TEST_CASE("review 5 U1: the login screen counts a lock down, ends it, and says it as soon as the locked user is chosen")
{
    Runtime rt;
    TempDir tmp;
    Clock clock;
    Project p;
    REQUIRE(p.load(tmp.write("project.json", kUsersProject)));
    clock.install();
    REQUIRE(p.build_screens() == 1);
    CHECK_FALSE(ui().show_screen("__system", "none"));
    REQUIRE(ui().current_screen().value_or("") == "__login");

    ui().call_action("user.select", "2");
    keypad("9991");
    CHECK(tagstr("sys.login.message") == "Wrong PIN. 2 more tries.");
    keypad("9992");
    CHECK(tagstr("sys.login.message") == "Wrong PIN. 1 more try.");
    CHECK(tagnum("sys.login.locked") == 0);
    keypad("9993");
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 30 s.");
    CHECK(tagnum("sys.login.locked") == 1);

    // it counts (it was written once, at the press of OK, and stayed)
    clock.now += 3000;
    users().poll();
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 27 s.");
    // the keys are shown as not usable, and type nothing
    rt.advance(50);
    lv_obj_t* five = with_text(lv_screen_active(), "5");
    lv_obj_t* ok = with_text(lv_screen_active(), "OK");
    REQUIRE(five != nullptr);
    REQUIRE(ok != nullptr);
    CHECK(lv_obj_has_state(five, LV_STATE_DISABLED));
    CHECK(lv_obj_has_state(ok, LV_STATE_DISABLED));
    ui().call_action("user.key", "5");
    CHECK(tagstr("sys.login.pin") == "PIN");

    // another user is not locked; back at the locked one the lock is said at once - not after four digits and OK
    ui().call_action("user.select", "1");
    CHECK(tagnum("sys.login.locked") == 0);
    CHECK(tagstr("sys.login.message").find("Locked") == std::string::npos);
    rt.advance(50);
    CHECK_FALSE(lv_obj_has_state(five, LV_STATE_DISABLED));
    ui().call_action("user.select", "2");
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 27 s.");
    CHECK(tagnum("sys.login.locked") == 1);

    // the lock ends: the text goes, the keys come back, the right PIN logs in
    clock.now += 26500;
    users().poll();
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 1 s.");
    clock.now += 600;
    users().poll();
    CHECK(tagstr("sys.login.message").find("Locked") == std::string::npos);
    CHECK(tagnum("sys.login.locked") == 0);
    rt.advance(50);
    CHECK_FALSE(lv_obj_has_state(five, LV_STATE_DISABLED));

    // the next lock in a row is twice as long: the screen shows the real time
    keypad("9994"); keypad("9995"); keypad("9996");
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 60 s.");
    clock.now += 1000;
    users().poll();
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 59 s.");
    clock.now += 60000;
    users().poll();
    keypad("9997"); keypad("9998"); keypad("9999");
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 2 min 0 s.");
    clock.now += 1000;
    users().poll();
    CHECK(tagstr("sys.login.message") == "Locked. Try again in 1 min 59 s.");
    clock.now += 120000;
    users().poll();
    keypad("0000");
    CHECK(users().level() == 3);
    CHECK(ui().current_screen().value_or("") == "__system");
}

TEST_CASE("review 5 U1 / U4: the new texts of the login and of System > Users are in every language")
{
    const char* texts[] = {
        "Locked. Try again in 12 s.", "Locked. Try again in 2 min 5 s.", "Wrong PIN. 1 more try.", "Wrong PIN. 3 more tries.",
        "The two PINs are not the same. Type the new PIN twice.", "Type the new PIN a second time, under Again: it is not shown while it is typed.",
        "Change the PIN of 'admin'?", "Add 'boss' with this PIN?", "Change 'op'?", "Add 'nina'?", "You will need this PIN to open the system settings.",
        "From now on this device keeps its own list of users: the users of a project that is sent later are not used.", "Nothing was changed.", "Again",
        "Change the level, or type a new PIN twice, then press Save. An empty PIN keeps the old one.",
        "Its level is above 2: the card alone will not log it in (the PIN will).",
    };
    for(const char* lang : { "ja", "de", "zh" }) {
        set_system_language(lang);
        for(const char* t : texts) { CAPTURE(lang); CAPTURE(t); CHECK(sys_text(t) != t); }
        CHECK(sys_text("Locked. Try again in 2 min 5 s.").find('5') != std::string::npos);
        CHECK(sys_text("Change the PIN of 'admin'?").find("admin") != std::string::npos);
    }
    // (one try is not "1 more tries", in the languages that tell one from many)
    set_system_language("de");
    CHECK(sys_text("Wrong PIN. 1 more try.").find("Versuche") == std::string::npos);
    CHECK(sys_text("Wrong PIN. 2 more tries.").find("Versuche") != std::string::npos);
    set_system_language("en");
}

// ================================================================ U5: a stale value can still be read

namespace {

// a driver with a connection that the test moves
class LinkDriver final : public Driver {
public:
    explicit LinkDriver(const char* name) { set_name(name); link_set(false); }
    const char* type() const override { return "fake"; }
    bool start() override { return true; }
    void stop() override {}
    void link(bool on) { link_set(on); }
};
LinkDriver* add_link_driver(const char* name)
{
    auto d = std::make_unique<LinkDriver>(name);
    LinkDriver* raw = d.get();
    drivers().add(std::move(d));
    return raw;
}

// The picture of the display, and what the review measured on it (cr.py): in a box, the contrast of the text - the
// colour of at least 3 pixels that stands out most - against the commonest colour, the background.
struct Picture {
    int w = 0, h = 0;
    std::vector<unsigned char> bmp;
    size_t row = 0;
    Picture()
    {
        hmltest::Lvgl& lv = hmltest::Lvgl::get();
        lv.render();
        const hmltest::TempDir tmp("hml_review5b_stale");
        const fs::path out = tmp / "shot.bmp";
        REQUIRE(save_screenshot_bmp(lv.disp, out.generic_string()));
        {
            std::ifstream f(out, std::ios::binary);
            bmp.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        }
        w = lv_display_get_horizontal_resolution(lv.disp);
        h = lv_display_get_vertical_resolution(lv.disp);
        row = (static_cast<size_t>(w) * 3 + 3) & ~static_cast<size_t>(3);
        REQUIRE(bmp.size() == 54 + row * static_cast<size_t>(h));
    }
    uint32_t at(int x, int y) const
    {
        const unsigned char* p = &bmp[54 + row * static_cast<size_t>(h - 1 - y) + static_cast<size_t>(x) * 3];
        return (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[1]) << 8) | p[0];
    }
    static double lum(uint32_t c)
    {
        auto ch = [](uint32_t v) { const double x = v / 255.0; return x <= 0.03928 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4); };
        return 0.2126 * ch((c >> 16) & 255) + 0.7152 * ch((c >> 8) & 255) + 0.0722 * ch(c & 255);
    }
    static double ratio(uint32_t a, uint32_t b) { const double la = lum(a), lb = lum(b); return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05); }
    struct Read { double contrast = 0; uint32_t text = 0, back = 0; };
    Read read(const lv_area_t& a) const
    {
        std::map<uint32_t, int> count;
        for(int y = std::max<int>(a.y1, 0); y <= std::min<int>(a.y2, h - 1); y++)
            for(int x = std::max<int>(a.x1, 0); x <= std::min<int>(a.x2, w - 1); x++) {
                // (not the mark of a stale widget - its dashed edge and the "?" in the top left corner, #735: the
                // widget's own colours are read)
                if(x < a.x1 + 3 || x > a.x2 - 3 || y < a.y1 + 3 || y > a.y2 - 3 || (x < a.x1 + 16 && y < a.y1 + 16)) continue;
                count[at(x, y)]++;
            }
        Read r;
        int most = 0;
        for(const auto& [c, n] : count) if(n > most) { most = n; r.back = c; }
        for(const auto& [c, n] : count) if(n >= 3 && ratio(c, r.back) > r.contrast) { r.contrast = ratio(c, r.back); r.text = c; }
        return r;
    }
};

lv_area_t box_of(lv_obj_t* o)
{
    lv_obj_update_layout(o);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    return a;
}

} // namespace

TEST_CASE("review 5 U5: a stale widget is plainly not live - and its text reads 4.5 : 1 against its own background, on a dark and on a light screen")
{
    struct Case { const char* name; const char* widget; };
    // every one shows the tag "v" of a PLC, or is shown by it. %s: the colours of the theme (the text, a panel)
    const Case cases[] = {
        { "a text on a panel",          R"j({ "type": "panel", "w": 150, "h": 40, "style": { "bg_color": "%PANEL%", "bg_opa": 100, "border_width": 0, "radius": 0, "pad": 0 }, "bind": { "visible": "on" },
                                             "children": [ { "type": "label", "text": "setpoint 50", "align": "center", "style": { "text_color": "%TEXT%" } } ] })j" },
        { "the chosen row, white on orange", R"j({ "type": "panel", "w": 150, "h": 40, "style": { "bg_color": "#ff9800", "bg_opa": 100, "border_width": 0, "radius": 0, "pad": 0 }, "bind": { "visible": "on" },
                                             "children": [ { "type": "label", "text": "Standard", "align": "center", "style": { "text_color": "#ffffff" } } ] })j" },
        { "a button, white on blue",    R"j({ "type": "button", "w": 150, "h": 40, "text": "-10", "style": { "bg_color": "#2196f3", "radius": 0, "shadow_width": 0 }, "style_label": { "text_color": "#ffffff" },
                                             "bind": { "enabled": "on" } })j" },
        { "a button, white on red",     R"j({ "type": "button", "w": 150, "h": 40, "text": "Write", "style": { "bg_color": "#f44336", "radius": 0, "shadow_width": 0 }, "style_label": { "text_color": "#ffffff" },
                                             "bind": { "enabled": "on" } })j" },
        { "a button that cannot be pressed now", R"j({ "type": "button", "w": 150, "h": 40, "text": "+10", "style": { "bg_color": "#2196f3", "radius": 0, "shadow_width": 0 }, "style_label": { "text_color": "#ffffff" },
                                             "bind": { "enabled": { "tag": "on", "invert": true } } })j" },
        { "a value, a text alone",      R"j({ "type": "label", "w": 150, "h": 40, "bind": { "text": "v", "format": "%d %%" }, "style": { "text_color": "%TEXT%" } })j" },
        { "a muted text alone",         R"j({ "type": "label", "w": 150, "h": 40, "bind": { "text": "v", "format": "last %d" }, "style": { "text_color": "%MUTED%" } })j" },
        { "a checkbox",                 R"j({ "type": "checkbox", "w": 150, "h": 40, "text": "Auto (by temperature)", "bind": "on", "style": { "text_color": "%TEXT%" } })j" },
        { "a lamp with its name",       R"j({ "type": "panel", "w": 150, "h": 40, "style": { "bg_color": "#00c853", "bg_opa": 100, "border_width": 0, "radius": 0, "pad": 0 }, "bind": { "visible": "on" },
                                             "children": [ { "type": "label", "text": "RUN", "align": "center", "style": { "text_color": "#ffffff" } } ] })j" },
    };
    struct Theme { const char* name; const char* screen; const char* panel; const char* text; const char* muted; };
    const Theme themes[] = { { "dark", "#141a22", "#1b2430", "#ffffff", "#9fb3c8" }, { "light", "#eef1f5", "#ffffff", "#16202b", "#5b6b7c" } };
    auto fill = [](std::string text, const Theme& t) {
        for(const auto& [key, to] : { std::pair<const char*, const char*>{ "%PANEL%", t.panel }, { "%TEXT%", t.text }, { "%MUTED%", t.muted } })
            for(size_t at; (at = text.find(key)) != std::string::npos;) text.replace(at, std::strlen(key), to);
        return text;
    };

    for(const Theme& theme : themes) {
        CAPTURE(theme.name);
        Runtime rt;
        rt.tag("v", TagType::Int, 40);
        rt.tag("on", TagType::Bool, 1);
        tags().find("v")->set_device_driver("plc");
        tags().find("on")->set_device_driver("plc");
        LinkDriver* drv = add_link_driver("plc");
        drv->link(true);
        comm_watch_configure(nullptr);
        json children = json::array();
        for(const Case& c : cases) children.push_back(json::parse(fill(c.widget, theme)));
        json scr = { { "name", "s" }, { "scrollable", false }, { "flex", "row_wrap" },
                     { "style", { { "bg_color", theme.screen }, { "pad", 4 }, { "pad_row", 6 }, { "pad_column", 6 } } }, { "children", children } };
        lv_obj_t* s = ui().build_screen(scr, "");
        REQUIRE(s != nullptr);
        REQUIRE(ui().show_screen("s", "none"));
        const size_t n = sizeof(cases) / sizeof(cases[0]);
        REQUIRE(lv_obj_get_child_count(s) == n);

        comm_watch_poll(1000);
        rt.advance(400);
        std::vector<Picture::Read> live;
        {
            const Picture pic;
            for(size_t i = 0; i < n; i++) live.push_back(pic.read(box_of(lv_obj_get_child(s, static_cast<int32_t>(i)))));
        }

        drv->link(false);
        comm_watch_poll(2000);
        rt.advance(400);
        {
            const Picture pic;
            for(size_t i = 0; i < n; i++) {
                CAPTURE(cases[i].name);
                lv_obj_t* o = lv_obj_get_child(s, static_cast<int32_t>(i));
                REQUIRE(lv_obj_has_state(o, LV_STATE_USER_4));
                const Picture::Read r = pic.read(box_of(o));
                CAPTURE(live[i].contrast);
                CHECK(r.contrast >= 4.5);                        // read (it was 3.0, 1.5 for the chosen row, 2.0 and 1.8 for the buttons, 2.75 for the checkbox)
                CHECK((r.text != live[i].text || r.back != live[i].back));   // ... and plainly not as when it is live
                // veiled - or a button: the one grey look of a stale button (review 5, Z3)
                CHECK((lv_obj_get_style_recolor_opa(o, LV_PART_MAIN) > LV_OPA_TRANSP || lv_color_eq(lv_obj_get_style_bg_color(o, LV_PART_MAIN), lv_color_hex(0x4d4d4d))));
            }
        }
        // back: every colour as it was
        drv->link(true);
        comm_watch_poll(3000);
        rt.advance(400);
        {
            const Picture pic;
            for(size_t i = 0; i < n; i++) {
                CAPTURE(cases[i].name);
                const Picture::Read r = pic.read(box_of(lv_obj_get_child(s, static_cast<int32_t>(i))));
                CHECK(r.text == live[i].text);
                CHECK(r.back == live[i].back);
            }
        }
        comm_watch_configure(nullptr);
        ui().unload_all();
        drivers().stop_all();
    }
}

TEST_CASE("review 5 Z3: a stale button whose TEXT is the value is plainly stale - its fill too - and reads 4.5 : 1, red, blue, theme blue, disabled, dark and light")
{
    // (the binding is the label in the button: the veil reached the text only, the fill stayed as live - 2.9 .. 3.6 : 1,
    // and dark text on the bright theme blue looked live)
    const char* cases[] = {
        R"j({ "type": "button", "w": 150, "h": 50, "text": "x", "style": { "bg_color": "#c62828", "radius": 0, "shadow_width": 0 }, "bind": { "text": "v" } })j",
        R"j({ "type": "button", "w": 150, "h": 50, "text": "x", "style": { "bg_color": "#1565c0", "radius": 0, "shadow_width": 0 }, "bind": { "text": "v" } })j",
        R"j({ "type": "button", "w": 150, "h": 50, "text": "x", "style": { "radius": 0, "shadow_width": 0 }, "bind": { "text": "v" } })j",
        R"j({ "type": "button", "w": 150, "h": 50, "text": "x", "style": { "radius": 0, "shadow_width": 0 }, "style_label": { "text_color": "#000000" }, "bind": { "text": "v", "enabled": "off" } })j",
    };
    for(const char* screen : { "#141a22", "#eef1f5" }) {
        CAPTURE(screen);
        Runtime rt;
        rt.tag("v", TagType::Int, 40);
        rt.tag("off", TagType::Bool, 0);
        tags().find("v")->set_device_driver("plc");
        LinkDriver* drv = add_link_driver("plc");
        drv->link(true);
        comm_watch_configure(nullptr);
        json children = json::array();
        for(const char* c : cases) children.push_back(json::parse(c));
        json scr = { { "name", "s" }, { "scrollable", false }, { "flex", "row_wrap" },
                     { "style", { { "bg_color", screen }, { "pad", 4 }, { "pad_row", 6 }, { "pad_column", 6 } } }, { "children", children } };
        lv_obj_t* s = ui().build_screen(scr, "");
        REQUIRE(s != nullptr);
        REQUIRE(ui().show_screen("s", "none"));
        const size_t n = sizeof(cases) / sizeof(cases[0]);
        comm_watch_poll(1000);
        rt.advance(400);
        std::vector<Picture::Read> live;
        { const Picture pic; for(size_t i = 0; i < n; i++) live.push_back(pic.read(box_of(lv_obj_get_child(s, static_cast<int32_t>(i))))); }
        drv->link(false);
        comm_watch_poll(2000);
        rt.advance(400);
        {
            const Picture pic;
            for(size_t i = 0; i < n; i++) {
                CAPTURE(i);
                lv_obj_t* b = lv_obj_get_child(s, static_cast<int32_t>(i));
                CHECK(lv_obj_has_state(b, LV_STATE_USER_4));             // the button is stale, not only its label
                const Picture::Read r = pic.read(box_of(b));
                CAPTURE(live[i].contrast);
                CAPTURE(r.back);
                CHECK(r.contrast >= 4.5);
                CHECK(r.back == 0x4d4d4du);                              // the fill: the one grey of a stale button
                CHECK(r.back != live[i].back);
            }
        }
        drv->link(true);
        comm_watch_poll(3000);
        rt.advance(400);
        {
            const Picture pic;
            for(size_t i = 0; i < n; i++) { CAPTURE(i); const Picture::Read r = pic.read(box_of(lv_obj_get_child(s, static_cast<int32_t>(i)))); CHECK(r.back == live[i].back); CHECK(r.text == live[i].text); }
        }
        comm_watch_configure(nullptr);
        ui().unload_all();
        drivers().stop_all();
    }
}

TEST_CASE("review 5 Z4: a colour that changes while a widget is stale - its texts are looked at again at once, a button and a panel")
{
    Runtime rt;
    rt.tag("v", TagType::Int, 40);
    Tag* loc = rt.tag("loc", TagType::Int, 1);
    tags().find("v")->set_device_driver("plc");
    LinkDriver* drv = add_link_driver("plc");
    drv->link(true);
    comm_watch_configure(nullptr);
    json scr = json::parse(R"j({ "name": "s", "scrollable": false, "flex": "row_wrap", "style": { "bg_color": "#141a22", "pad": 4, "pad_column": 6 }, "children": [
        { "type": "button", "w": 150, "h": 50, "text": "x", "style": { "radius": 0, "shadow_width": 0 },
          "bind": { "text": "v", "bg_color": { "tag": "loc", "map": { "0": "#f9a825", "1": "#1565c0" } }, "text_color": { "tag": "loc", "map": { "0": "#000000", "1": "#ffffff" } } } },
        { "type": "panel", "w": 150, "h": 50, "scrollable": false, "style": { "radius": 0, "border_width": 0, "pad": 0, "bg_opa": 100 }, "bind": { "bg_color": { "tag": "loc", "map": { "0": "#f9a825", "1": "#0d2a4a" } } },
          "children": [ { "type": "label", "align": "center", "style": { "text_color": "#ffffff" }, "bind": { "text": "v" } } ] } ] })j");
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    comm_watch_poll(1000);
    rt.advance(400);
    drv->link(false);
    comm_watch_poll(2000);
    rt.advance(400);
    auto check = [&](const char* when) {
        CAPTURE(when);
        const Picture pic;
        for(int32_t i = 0; i < 2; i++) {
            CAPTURE(i);
            const Picture::Read r = pic.read(box_of(lv_obj_get_child(s, i)));
            CHECK(r.contrast >= 4.5);
        }
    };
    check("stale, dark fills");
    loc->set_number(0, nullptr);                                   // the fills go bright while the texts are stale
    rt.advance(100);                                               // (before the next look of comm_watch: at once)
    check("stale, the fills bright");
    loc->set_number(1, nullptr);
    rt.advance(100);
    check("stale, dark again");
    comm_watch_configure(nullptr);
    ui().unload_all();
    drivers().stop_all();
}

TEST_CASE("review 5 U5: what a stale widget builds while it is stale - a row that is chosen then - is made readable too; a lamp without a text keeps its colour")
{
    Runtime rt;
    rt.tag("on", TagType::Bool, 1);
    tags().find("on")->set_device_driver("plc");
    LinkDriver* drv = add_link_driver("plc");
    drv->link(true);
    comm_watch_configure(nullptr);
    json scr = json::parse(R"j({ "name": "s", "scrollable": false, "style": { "bg_color": "#141a22", "pad": 4 }, "children": [
        { "type": "panel", "x": 0, "y": 0, "w": 300, "h": 100, "scrollable": false, "style": { "bg_color": "#1b2430", "bg_opa": 100, "border_width": 0, "radius": 0, "pad": 0 }, "bind": { "visible": "on" } },
        { "type": "panel", "x": 0, "y": 110, "w": 100, "h": 40, "style": { "bg_color": "#ff0000", "bg_opa": 100, "border_width": 0, "radius": 0 }, "bind": { "visible": "on" } } ] })j");
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    lv_obj_t* list = lv_obj_get_child(s, 0);
    lv_obj_t* lamp = lv_obj_get_child(s, 1);
    comm_watch_poll(1000);
    drv->link(false);
    comm_watch_poll(2000);
    REQUIRE(lv_obj_has_state(list, LV_STATE_USER_4));

    // a row comes into the stale list (a recipe that is chosen: white on orange)
    lv_obj_t* row = lv_button_create(list);
    lv_obj_set_size(row, 200, 40);
    lv_obj_set_style_bg_color(row, lv_color_hex(0xff9800), 0);
    lv_obj_set_style_radius(row, 0, 0);
    lv_obj_set_style_shadow_width(row, 0, 0);
    lv_obj_t* name = lv_label_create(row);
    lv_label_set_text(name, "Standard");
    lv_obj_set_style_text_color(name, lv_color_white(), 0);
    lv_obj_center(name);
    for(uint32_t t = 2500; t <= 4000; t += 500) comm_watch_poll(t);     // (looked at again within a second or two)
    rt.advance(400);
    {
        const Picture pic;
        CHECK(pic.read(box_of(row)).contrast >= 4.5);
        // the lamp: greyed, and still red - no text, nothing to put right
        const uint32_t c = pic.at(box_of(lamp).x1 + 30, box_of(lamp).y1 + 20);   // (away from the mark in the corner: #735)
        CHECK(((c >> 16) & 255) > 180);
        CHECK(((c >> 16) & 255) < 240);
        CHECK(((c >> 8) & 255) < 80);
        CHECK(((c >> 8) & 255) > 0);
    }
    comm_watch_configure(nullptr);
    ui().unload_all();
    drivers().stop_all();
}

TEST_CASE("stale: a mark of its own - a magenta dashed edge and a \"?\" in the corner - so a stale grey button is not a live grey one (#735)")
{
    Runtime rt;
    rt.tag("on", TagType::Bool, 1);
    tags().find("on")->set_device_driver("plc");
    LinkDriver* drv = add_link_driver("plc");
    drv->link(true);
    comm_watch_configure(nullptr);
    // a grey screen of ISA-101: a live grey button, a stale one of the same grey, a small lamp
    json scr = json::parse(R"j({ "name": "s", "scrollable": false, "style": { "bg_color": "#d0d0d0", "pad": 0 }, "children": [
        { "type": "button", "x": 10, "y": 10, "w": 120, "h": 40, "text": "Start", "style": { "bg_color": "#4d4d4d", "radius": 0, "shadow_width": 0 } },
        { "type": "button", "x": 10, "y": 60, "w": 120, "h": 40, "text": "Stop", "style": { "bg_color": "#4d4d4d", "radius": 0, "shadow_width": 0 }, "bind": { "enabled": "on" } },
        { "type": "panel", "x": 10, "y": 110, "w": 16, "h": 16, "style": { "bg_color": "#00c853", "bg_opa": 100, "border_width": 0, "radius": 0 }, "bind": { "visible": "on" } } ] })j");
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("s", "none"));
    lv_obj_t* live = lv_obj_get_child(s, 0);
    lv_obj_t* stale = lv_obj_get_child(s, 1);
    lv_obj_t* lamp = lv_obj_get_child(s, 2);
    auto magenta = [](uint32_t c) { return c == 0xd000d0; };
    auto count = [&](const Picture& pic, lv_obj_t* o) {
        const lv_area_t a = box_of(o);
        int n = 0;
        for(int y = a.y1; y <= a.y2; y++) for(int x = a.x1; x <= a.x2; x++) n += magenta(pic.at(x, y));
        return n;
    };
    comm_watch_poll(1000);
    rt.advance(400);
    {
        const Picture pic;
        CHECK(count(pic, stale) == 0);                         // live: no mark
    }
    drv->link(false);
    comm_watch_poll(2000);
    rt.advance(400);
    {
        const Picture pic;
        REQUIRE(lv_obj_has_state(stale, LV_STATE_USER_4));
        CHECK(count(pic, live) == 0);
        const lv_area_t a = box_of(stale);
        CHECK(magenta(pic.at(a.x1 + 2, a.y1 + 2)));             // the corner
        CHECK(magenta(pic.at(a.x1 + 40, a.y1 + 1)));            // a dash of the top edge ...
        int gaps = 0;
        for(int x = a.x1 + 16; x < a.x2 - 2; x++) gaps += !magenta(pic.at(x, a.y1 + 1));
        CHECK(gaps > 10);                                       // ... and the gaps between them: dashed, not a line
        int right = 0, bottom = 0;                              // (the other edges too)
        for(int y = a.y1 + 16; y < a.y2; y++) right += magenta(pic.at(a.x2 - 1, y));
        for(int x = a.x1 + 16; x < a.x2; x++) bottom += magenta(pic.at(x, a.y2 - 1));
        CHECK(right > 5);
        CHECK(bottom > 20);
        CHECK(count(pic, lamp) > 0);                            // a small one: the corner
    }
    drv->link(true);
    comm_watch_poll(3000);
    rt.advance(400);
    {
        const Picture pic;
        CHECK(count(pic, stale) == 0);                         // back: no mark
    }
    comm_watch_configure(nullptr);
    ui().unload_all();
    drivers().stop_all();
}

// ================================================================ MD3: a test starts from a clean slate

TEST_CASE("review 5 MD3: the language of the system screens, a project's font file, its texts, its users and the login screen do not reach the next test")
{
    const std::string font = (hmltest::source_dir() / "tools/designer/fonts/NotoSans-subset.ttf").generic_string();
    REQUIRE(fs::exists(font));
    {
        Runtime rt;
        CHECK(hmltest::globals_changed().empty());
        // what a test with a Japanese project, users and a login leaves
        set_system_language("ja");
        set_font_file(font);
        json project = json::parse(R"j({ "languages": [ "ja", "en" ], "texts": { "hello": { "ja": "A", "en": "B" } } })j");
        texts().load(project);
        json cfg = json::parse(R"j({ "list": [ { "name": "op", "level": 1, "pin": "2580" }, { "name": "boss", "level": 2, "pin": "8642" } ] })j");
        users().load(&cfg, nullptr, "");
        REQUIRE(users().login("op", "2580") == Users::LoginResult::Ok);
        ui().call_action("user.login", "");
        ui().call_action("user.select", "2");
        ui().call_action("user.key", "7");
        const json f16 = 16;
        CHECK(font_from_json(&f16) != &lv_font_montserrat_16);  // (the font of the file)
        CHECK(hmltest::globals_changed().size() == 5);           // each is seen ...
    }
    CHECK(hmltest::globals_changed().empty());                   // ... and gone with the Runtime
    {
        Runtime rt;
        CHECK(system_language() == "en");
        CHECK_FALSE(has_font_file());
        const json n16 = 16;
        CHECK(font_from_json(&n16) == &lv_font_montserrat_16);
        CHECK(texts().languages().empty());
        CHECK_FALSE(users().enabled());
        CHECK(users().level() == 0);
        // the login screen of the next project: nobody picked, nothing typed
        json cfg = json::parse(R"j({ "list": [ { "name": "a", "level": 1, "pin": "2580" }, { "name": "b", "level": 1, "pin": "8642" } ] })j");
        users().load(&cfg, nullptr, "");
        refresh_login_tags();
        CHECK(tagstr("sys.login.user") == "Pick a user");
        CHECK(tagstr("sys.login.pin") == "PIN");
        CHECK(tagstr("sys.login.message") == "");
    }
    // a test without a Runtime that sets one by hand: test_main.cpp finds it after the test (and fails the run) with this
    set_system_language("de");
    const std::vector<std::string> left = hmltest::globals_changed();
    REQUIRE(left.size() == 1);
    CHECK(left[0].find("the language of the system screens ('de'") == 0);
    hmltest::reset_globals();
    CHECK(hmltest::globals_changed().empty());
    CHECK(system_language() == "en");
}

// ================================================================ PCP5: a table at its limits

namespace {
// a table of rows x cols cells, each a text or (tags) the tag "t<n>" of 100
std::string table_json(int rows, int cols, bool tags_in_it, const char* more = "")
{
    std::string out = std::string("{ \"type\": \"table\", \"w\": 320, \"h\": 200") + more + ", \"rows\": [";
    for(int r = 0; r < rows; r++) {
        out += r ? ",[" : "[";
        for(int c = 0; c < cols; c++) {
            if(c) out += ",";
            if(tags_in_it) out += "{ \"tag\": \"t" + std::to_string((r * cols + c) % 100) + "\" }";
            else out += "\"r" + std::to_string(r) + "c" + std::to_string(c) + "\"";
        }
        out += "]";
    }
    return out + "] }";
}
std::string check_of(TempDir& tmp, const std::string& screens)
{
    std::string tags = "[";
    for(int i = 0; i < 100; i++) tags += std::string(i ? "," : "") + "{ \"name\": \"t" + std::to_string(i) + "\", \"type\": \"int\" }";
    tmp.write("project.json", "{ \"start_screen\": \"main\", \"tags\": " + tags + "], \"screens\": [" + screens + "] }");
    std::string all;
    for(const CheckProblem& p : check_project(tmp.path("project.json"))) all += p.line() + "\n";
    return all;
}
} // namespace

TEST_CASE("review 5 PCP5: --check counts the cells of a table in the time a screen takes to open - a table at its documented limits is said")
{
    TempDir tmp;
    // 2000 x 8: nothing to say (0.6 s)
    CHECK(check_of(tmp, "{ \"name\": \"main\", \"children\": [" + table_json(2000, 8, false) + "] }").find("Raspberry Pi 4") == std::string::npos);
    // 2000 x 32, the limits of the README: said with the cells (the designer says the same: model.test.js)
    const std::string said = check_of(tmp, "{ \"name\": \"main\", \"children\": [" + table_json(2000, 32, false) + "] }");
    CHECK(said.find("the screen has 1 widgets and 64032 cells in its tables: a Raspberry Pi 4 needs about 2.6 s to open it (a cell of a table: about 0.04 ms there; a widget: 0.1 to 0.5 ms)") != std::string::npos);
    // rows and columns the runtime does not show do not count; without titles one row less; a table in a panel counts
    CHECK(check_of(tmp, "{ \"name\": \"main\", \"children\": [" + table_json(2500, 40, false) + "] }").find("64032 cells") != std::string::npos);
    CHECK(check_of(tmp, "{ \"name\": \"main\", \"children\": [ { \"type\": \"panel\", \"children\": [" + table_json(2000, 32, false, ", \"header\": false") + "] } ] }").find("2 widgets and 64000 cells") != std::string::npos);
    // the table of a template counts in the screen that uses it
    const std::string with = check_of(tmp, "{ \"name\": \"main\", \"template\": \"tpl\", \"children\": [] }, { \"name\": \"tpl\", \"children\": [" + table_json(2000, 32, true) + "] }");
    CHECK(with.find("the screen has 1 widgets with those of its template \"tpl\" and 64032 cells in its tables") != std::string::npos);
}

TEST_CASE("review 5 PCP5: a table of 32 columns is filled and kept up to date without measuring a row once per cell; rows out of view wait until they are seen")
{
    Runtime rt;
    for(int i = 0; i < 100; i++) rt.tag("t" + std::to_string(i), TagType::Int, i);
    // ---- 300 rows x 32 columns of tags, all of them changing: built, and a pass that changes every tag is short
    json scr = json::parse("{ \"name\": \"big\", \"scrollable\": false, \"children\": [" + table_json(300, 32, true) + "] }");
    uint32_t t0 = millis();
    lv_obj_t* s = ui().build_screen(scr, "");
    REQUIRE(s != nullptr);
    REQUIRE(ui().show_screen("big", "none"));
    rt.advance(300);
    const uint32_t build_ms = millis() - t0;
    lv_obj_t* t = lv_obj_get_child(s, 0);
    REQUIRE(table_view_rows(t) == 300);
    REQUIRE(table_view_columns(t) == 32);
    CHECK(table_view_cell(t, 0, 5) == "5");
    CHECK(table_view_cell(t, 299, 31) == "99");                  // (the last cell: 299 * 32 + 31 = 9599)
    t0 = millis();
    for(int f = 1; f <= 10; f++) {
        for(int i = 0; i < 100; i++) tags().find("t" + std::to_string(i))->set_number(1000 * f + i, nullptr);
        rt.advance(250);
    }
    const double busy_ms = static_cast<double>(millis() - t0) / 10;
    MESSAGE("300 x 32 cells of tags: built in " << build_ms << " ms, a pass in which every tag changed " << busy_ms << " ms");
    CHECK(build_ms < 1500);                                       // (0.03 s here; 2000 x 32 took 5.9 s, 15 times as long as 2000 x 8)
    CHECK(busy_ms < 60);                                          // (2 ms here; it was 110 ms for this table, 734 ms for 2000 rows)
    // the rows that are seen follow their tags ...
    CHECK(table_view_cell(t, 0, 5) == "10005");
    // ... and so does a row far below, when it is asked for or scrolled to
    CHECK(table_view_cell(t, 299, 31) == "10099");
    for(int i = 0; i < 100; i++) tags().find("t" + std::to_string(i))->set_number(77000 + i, nullptr);
    lv_obj_scroll_to_y(t, 100000, LV_ANIM_OFF);                   // to the end
    rt.advance(300);
    const char* last = lv_table_get_cell_value(t, 300, 31);       // (the cell as it is drawn: row 299 under the titles)
    REQUIRE(last != nullptr);
    CHECK(std::string(last) == "77099");
    // what a wrapped text needs is still there: a long text makes its row higher than a short one
    json wrap = json::parse(R"j({ "name": "wrap", "scrollable": false, "children": [ { "type": "table", "w": 300, "h": 200, "header": false, "columns": [ { "width": 60 }, { "width": 60 } ],
        "rows": [ [ "a", "b" ], [ "a text that is much longer than its column is wide", "b" ] ] } ] })j");
    lv_obj_t* ws = ui().build_screen(wrap, "");
    REQUIRE(ws != nullptr);
    REQUIRE(ui().show_screen("wrap", "none"));
    rt.advance(300);
    lv_obj_t* wt = lv_obj_get_child(ws, 0);
    lv_area_t one, two;
    lv_obj_update_layout(wt);
    // (the height of a row: from the place of a cell of the row below it - the cells are drawn where LVGL measured them)
    const int32_t content = lv_obj_get_self_height(wt);
    CHECK(content > 3 * lv_font_get_line_height(lv_obj_get_style_text_font(wt, LV_PART_ITEMS)) + 12);   // one line + several lines
    (void)one; (void)two;
    ui().unload_all();
}
