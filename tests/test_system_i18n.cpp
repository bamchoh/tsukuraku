// The system screens in Japanese (system_i18n.hpp): which language is chosen, and that no text
// of a screen was forgotten in the table.
#include <doctest.h>
#include "capabilities.hpp"
#include "deploy_service.hpp"
#include "lvgl_fixture.hpp"
#include "project.hpp"
#include "system_i18n.hpp"
#include "system_settings.hpp"
#include "tag.hpp"
#include "texts.hpp"

#include <algorithm>
#include <functional>
#include <set>

using namespace hml;
using hmltest::Runtime;

namespace {

// every fixed text of a screen: what its labels and buttons say (not what is bound to a tag)
void fixed_texts(const json& w, std::set<std::string>& out)
{
    if(w.is_array()) { for(const json& c : w) fixed_texts(c, out); return; }
    if(!w.is_object()) return;
    for(const char* key : { "text", "placeholder" })
        if(const json* t = jget(w, key); t && t->is_string() && !t->get<std::string>().empty()) out.insert(t->get<std::string>());
    if(w.contains("children")) fixed_texts(w["children"], out);
}

bool has_letters(const std::string& s)
{
    int n = 0;
    for(unsigned char c : s) if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) n++;
    return n >= 2;
}

} // namespace

TEST_CASE("system i18n: every fixed text of the system screens of the demo project has a Japanese entry")
{
    Runtime rt;
    Project p;
    REQUIRE(p.load((hmltest::source_dir() / "projects" / "demo" / "project.json").generic_string()));
    SystemSettings& sys = system_settings();
    set_system_language("en");                                    // (collect what the code says)
    sys.create_tags();
    std::set<std::string> texts;
    for(const json& s : sys.screens(800, 480)) fixed_texts(s, texts);
    // what the pages say about themselves: their titles, the lines in the menu, what they only show
    for(const std::string& id : sys.page_ids()) {
        SettingsPage* page = sys.page(id);
        texts.insert(page->title());
        texts.insert(page->summary());
        for(const SettingField& f : page->fields()) {
            if(id == "about" || id == "network") { texts.insert(f.label); continue; }   // (their values are the names of this machine and this project)
            if(f.label != f.key) texts.insert(f.label);           // (a label that is the key: a page with rows of its own, or a setting of a driver)
            // what a page only shows: its sentences (they begin with a capital), not the names and values of the project
            if(f.type == SettingField::Type::Info && !f.value.empty() && f.value[0] >= 'A' && f.value[0] <= 'Z') texts.insert(f.value);
        }
    }
    std::set<std::string> names;
    for(const DeployDesigner& d : deploy_service().designers()) names.insert(d.name);
    std::string missing;
    int n = 0;
    for(const std::string& t : texts) {
        if(!has_letters(t)) continue;                             // numbers, symbols, icons
        if(t[0] >= '0' && t[0] <= '9' && !sys_text_known(t, "ja")) continue;   // (an address of this machine: "10.1.0.57 (eth0)")
        if(static_cast<unsigned char>(t[0]) >= 0x80) continue;   // (an icon and a title: the title is looked at by itself)
        // names and values that are not language: tags, files, addresses, fingerprints, versions
        if(t.find("SHA256:") != std::string::npos || t.find('/') != std::string::npos) continue;
        if(t == p.info().title) continue;                         // (the project's title: a name, not a text of the system)
        if(names.count(t)) continue;                              // (a designer this machine has accepted: a name)
        n++;
        for(const std::string& lang : system_languages())
            if(!sys_text_known(t, lang)) missing += "\n  [" + lang + "] " + t;
    }
    CHECK(n > 60);
    CHECK_MESSAGE(missing.empty(), "no translation for:" << missing);

    ui().unload_all();
    p.stop_logs();
    p.unload();
    set_system_language("en");
}

TEST_CASE("system i18n: a text is translated only in Japanese, a text without an entry stays as it is")
{
    set_system_language("ja");
    CHECK(system_language() == "ja");
    CHECK(sys_text("Apply") == "適用");
    CHECK(sys_text("Driver: plc") == "ドライバー: plc");
    CHECK(sys_text("3 keys") == "鍵 3 個");
    CHECK(sys_text("1 key") == "鍵 1 個");
    CHECK(sys_text("pump_1") == "pump_1");
    CHECK(sys_text("Admin or higher is needed.") == "Admin 以上のレベルが必要です。");
    CHECK(sys_text("Wrong PIN. 2 more tries.") == "PIN が違います（あと 2 回）。");
    CHECK(sys_text("Not installed: the file is damaged") == "入れ替えられませんでした: the file is damaged");
    CHECK(sys_text("(none)") == "(なし)");
    CHECK(sys_text("08:00  weekdays") == "08:00  平日");
    CHECK(sys_text("Next 11-30 08:00") == "次回 11-30 08:00");
    CHECK(sys_text("") == "");
    set_system_language("fr");                                    // (anything else is English)
    CHECK(system_language() == "en");
    CHECK(sys_text("Apply") == "Apply");
    CHECK(sys_text("Driver: plc") == "Driver: plc");
}

TEST_CASE("system i18n: the system screens follow the language of the project, also when it is switched")
{
    Runtime rt;
    Project p;
    REQUIRE(p.load((hmltest::source_dir() / "projects" / "demo" / "project.json").generic_string()));
    REQUIRE(texts().language() == "ja");                          // (the demo starts in Japanese and has a Japanese font)
    CHECK(system_language() == "ja");
    CHECK(tags().find("sys.deploy.summary") != nullptr);
    REQUIRE(texts().set_language("en"));
    p.rebuild_screens();
    CHECK(system_language() == "en");
    REQUIRE(texts().set_language("ja"));
    p.rebuild_screens();
    CHECK(system_language() == "ja");

    ui().unload_all();
    p.stop_logs();
    p.unload();
    set_system_language("en");
}

TEST_CASE("system i18n: German")
{
    set_system_language("de");
    CHECK(system_language() == "de");
    CHECK(sys_text("Apply") == "Übernehmen");
    CHECK(sys_text("Driver: plc") == "Treiber: plc");
    CHECK(sys_text("Admin or higher is needed.") == "Admin oder höher ist nötig.");
    CHECK(sys_text("Backup failed: disk full") == "Sicherung fehlgeschlagen: disk full");
    CHECK(sys_text("pump_1") == "pump_1");
    set_system_language("en");
}

TEST_CASE("system i18n: German needs a font with its letters, like Japanese")
{
    Runtime rt;
    Project p;
    REQUIRE(p.load((hmltest::source_dir() / "projects" / "demo" / "project.json").generic_string()));
    // (the demo's font, Noto Sans JP, has the letters of German)
    REQUIRE(font_file_has(system_language_sample("de")));
    set_font_file("");                                            // the built-in font: English letters only
    CHECK_FALSE(font_file_has(system_language_sample("de")));
    ui().unload_all();
    p.stop_logs();
    p.unload();
    set_system_language("en");
}

TEST_CASE("system i18n: Simplified Chinese")
{
    set_system_language("zh");
    CHECK(system_language() == "zh");
    CHECK(sys_text("Apply") == "\xE5\xBA\x94\xE7\x94\xA8");                          // 应用
    CHECK(sys_text("Driver: plc") == "\xE9\xA9\xB1\xE5\x8A\xA8\xEF\xBC\x9Aplc");    // 驱动：plc
    CHECK(sys_text("pump_1") == "pump_1");
    set_system_language("en");
    // the font that comes with the designer has what it needs
    Runtime rt;
    set_font_file((hmltest::source_dir() / "tools" / "designer" / "fonts" / "NotoSansSC-subset.otf").generic_string());
    CHECK(font_file_has(system_language_sample("zh")));
    set_font_file((hmltest::source_dir() / "tools" / "designer" / "fonts" / "NotoSans-subset.ttf").generic_string());
    CHECK_FALSE(font_file_has(system_language_sample("zh")));
    set_font_file("");
}

TEST_CASE("system i18n: the questions and messages an operator reads are in every language (quality review)")
{
    // (they were built from pieces with names and numbers in them, and stayed English on a Japanese device)
    const char* texts[] = {
        "A new runtime (the program of this device) arrived from %s, %.1f MB.", "Install it only if it was sent from that PC on purpose.",
        "The project '%s' arrived from %s.", "Install it only if you expect this.", "A new designer asks to send projects to this device:",
        "Accept it only if the designer shows the same fingerprint.", "Remove this designer? It cannot send projects any more.",
        "Delete this key?", "Replace the project with '%s'? The runtime restarts.", "0 to 86400 seconds", "mail is switched off", "All run",
        "Your changes are not applied yet: press Apply first (this used the settings as they were).",
    };
    for(const char* lang : { "ja", "de", "zh" }) {
        set_system_language(lang);
        for(const char* t : texts) { CAPTURE(lang); CAPTURE(t); CHECK(sys_text(t) != t); }
        CHECK(sys_text("Delete the user 'operator'?").find("operator") != std::string::npos);
        CHECK(sys_text("Delete the user 'operator'?") != "Delete the user 'operator'?");
        CHECK(sys_text("The password needs at least 6 characters.").find('6') != std::string::npos);
        CHECK(sys_text("The password needs at least 6 characters.") != "The password needs at least 6 characters.");
        // (a format keeps its conversions, in the same order)
        const std::string f = sys_text("The project '%s' arrived from %s.");
        CHECK(f.find("%s") != std::string::npos);
        CHECK(f.find("%s", f.find("%s") + 2) != std::string::npos);
    }
    set_system_language("en");
}

TEST_CASE("system i18n: what sys.export.status says about an export is in every language (review 5 P1)")
{
    for(const char* lang : { "ja", "de", "zh" }) {
        set_system_language(lang);
        for(const char* t : { "Data log", "Alarm log", "Operation log", "System log", "Alarm summary", "Upload", "Backup", "writing ...", "failed", "stopped", "%lld rows written" }) {
            CAPTURE(lang); CAPTURE(t);
            CHECK(sys_text(t) != t);
        }
        CHECK(sys_text("%lld rows written").find("%lld") != std::string::npos);
    }
    set_system_language("en");
}

TEST_CASE("system i18n: what an install changes about who may operate the device is asked in every language (review 5 SEC1)")
{
    // every change that widens access, as access_changes() writes it - with all of them at once
    const json now = json::parse(R"({ "users": { "list": [ { "name": "op", "level": 1, "pin": "1111" }, { "name": "admin", "level": 3, "pin": "9999", "card": "0401" } ],
        "system_level": 3, "card_max_level": 1, "auto_logout_s": 300, "max_failures": 5, "lock_s": 60 }, "system_access": { "hold": "none" } })");
    json next = now;
    next["users"]["list"][0] = { { "name", "op" }, { "level", 2 }, { "pin", "2222" }, { "card", "0402" } };
    next["users"]["list"][1]["card"] = "0403";
    next["users"]["list"].push_back({ { "name", "pwn" }, { "level", 3 }, { "pin", "0000" } });
    next["users"]["list"].push_back({ { "name", "pwn2" }, { "level", 3 }, { "pin", "0000" }, { "card", "0404" } });
    next["users"]["system_level"] = 1;
    next["users"]["card_max_level"] = 3;
    next["users"]["auto_logout_s"] = 900;
    next["users"]["max_failures"] = 50;
    next["users"]["lock_s"] = 5;
    next["system_access"]["hold"] = "top_left";
    json never = now, off = now;
    never["users"]["auto_logout_s"] = 0;
    off["users"]["enabled"] = false;
    std::vector<AccessChange> all = access_changes(ProjectAccess::of(now), ProjectAccess::of(next));
    for(const json* other : { &never, &off }) for(const AccessChange& c : access_changes(ProjectAccess::of(now), ProjectAccess::of(*other))) all.push_back(c);
    size_t wider = 0;
    for(const char* lang : { "ja", "de", "zh" }) {
        set_system_language(lang);
        CHECK(sys_text("! It changes who may operate this device:") != "! It changes who may operate this device:");
        wider = 0;
        for(const AccessChange& c : all) {
            if(!c.wider) continue;
            wider++;
            CAPTURE(lang);
            CAPTURE(c.text);
            CHECK(sys_text(c.text) != c.text);
        }
        CHECK(sys_text("... (+3 more)") != "... (+3 more)");
        // (names and numbers stay)
        CHECK(sys_text("Adds the user pwn (level 3)").find("pwn") != std::string::npos);
        CHECK(sys_text("System settings: from level 3 -> 1").find('1') != std::string::npos);
    }
    CHECK(wider >= 13);
    set_system_language("ja");
    CHECK(sys_text_lines(access_question(all, 2)).find("ほか") != std::string::npos);   // (the line that says how many more)
    set_system_language("en");
}

TEST_CASE("system i18n: the reason after \"... was received but not installed:\" is translated too; a name is not")
{
    // (the reasons of a runtime that could not be installed, and the network page's messages, stayed English)
    set_system_language("ja");
    CHECK(sys_text("A runtime was received but not installed: the runtime that was sent does not start on this device (built for another kind of device?)")
          == "ランタイムを受け取りましたが、入れ替えられませんでした: 送られたランタイムはこの装置で起動しません（別の種類の装置用ではありませんか）");
    CHECK(sys_text("A runtime was received but not installed: something new") == "ランタイムを受け取りましたが、入れ替えられませんでした: something new");
    CHECK(sys_text("device eth0 has no NetworkManager connection") == "ネットワーク機器 eth0 に NetworkManager の接続がありません");
    CHECK(sys_text("address is required for a static IP (e.g. 192.168.0.8/24)") == "固定 IP にはアドレスが必要です（例: 192.168.0.8/24）");
    set_system_language("de");
    CHECK(sys_text("no network device") == "Kein Netzwerkgerät");
    set_system_language("zh");
    CHECK(sys_text("A runtime was received but not installed: no network device") == "已接收运行时，但未安装：没有网络设备");
    set_system_language("en");
}

TEST_CASE("system i18n: what a project can do, as the device asks about it, is in the language of the system screens")
{
    // (review 3 U4: "Writes to: modbus_tcp ...: can write 7 of 7 value(s)" stayed English on a Japanese device)
    const ProjectCapabilities c = project_capabilities(json::parse(R"({
        "tags": [ { "name": "a", "type": "int" }, { "name": "b", "type": "int" } ],
        "drivers": [ { "type": "modbus_tcp", "host": "10.0.0.1", "map": [ { "tag": "a", "area": "holding", "addr": 0 }, { "tag": "b", "area": "holding", "addr": 1 } ] },
                     { "type": "opcua_server", "security": "none" } ],
        "scripts": [ { "name": "s", "trigger": "interval", "code": "tag.a = 1" } ] })"));
    set_system_language("ja");
    const std::string ja = sys_text_lines(c.brief());
    set_system_language("en");
    CHECK(ja.find("書き込む先: modbus_tcp 10.0.0.1: 2 個のうち 2 個の値を書き込める（a, b）") != std::string::npos);
    CHECK(ja.find("開くポート: ポート 4840 の OPC UA サーバー: ネットワークの誰でも値を読める（暗号なし。書き込みは断る）") != std::string::npos);
    CHECK(ja.find("ひとりでに動くもの: 1 本のスクリプトがひとりでに動き") != std::string::npos);
    CHECK(ja.find("Writes") == std::string::npos);
    const std::string en = c.brief();
    CHECK(std::count(ja.begin(), ja.end(), '\n') == std::count(en.begin(), en.end(), '\n'));
    CHECK(sys_text_lines(en) == en);                             // (English: as it is)
}

TEST_CASE("system i18n: the scripts and schedules that run by themselves are said in Japanese, inside the brackets too")
{
    // (#638: "auto_speed (every 500 ms)" and "08:00 (weekdays): writes auto_mode" stayed English)
    set_system_language("ja");
    CHECK(sys_text("2 script(s) run by themselves and can write any tag: auto_speed (every 500 ms), pump (every 200 ms)")
          == "2 本のスクリプトがひとりでに動き、どのタグにも書き込める: auto_speed（500 ms ごと）、pump（200 ms ごと）");
    CHECK(sys_text("5 script(s) run by themselves and can write any tag: init (startup), watch (tag), a (every 10 ms), b (every 20 ms) ...")
          == "5 本のスクリプトがひとりでに動き、どのタグにも書き込める: init（起動時）、watch（タグが変わったとき）、a（10 ms ごと）、b（20 ms ごと） …");
    CHECK(sys_text("schedule auto_on_shift_start at 08:00 (weekdays): writes auto_mode") == "スケジュール auto_on_shift_start（平日 08:00）: auto_mode に書き込む");
    CHECK(sys_text("schedule shift_end_sample at 17:00 (weekdays): calls data_log.sample") == "スケジュール shift_end_sample（平日 17:00）: data_log.sample を呼ぶ");
    CHECK(sys_text("schedule s at 06:30 (mon wed fri): writes a, runs the script b, runs a script")
          == "スケジュール s（月水金 06:30）: a に書き込む、スクリプト b を動かす、スクリプトを動かす");
    CHECK(sys_text("schedule x at 2026-12-24 18:00") == "スケジュール x（2026-12-24 18:00）");
    CHECK(sys_text("schedule y at 07:00 (daily)") == "スケジュール y（毎日 07:00）");
    CHECK(sys_text("schedule z at 07:00: calls alarm.ack") == "スケジュール z（07:00）: alarm.ack を呼ぶ");
    // what has no Japanese stays as it came, as before
    CHECK(sys_text("schedule q at 07:00 (Mon): goto") == "スケジュール q（07:00 (Mon): goto）");
    set_system_language("en");
}
