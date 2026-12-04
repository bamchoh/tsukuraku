// Review 4 (#410): a project is input, and so is what a PLC or an operator gives. Each test here walks every place of
// one kind - every key that names a file, every action that takes a file name, every CSV the runtime writes, every
// dump() of the runtime - so that the next one added is looked at too (each earlier fix had left a neighbour open).
#include <doctest.h>
#include "lvgl_fixture.hpp"

#include "alarm.hpp"
#include "alarm_stats.hpp"
#include "check.hpp"
#include "data_log.hpp"
#include "deploy_service.hpp"
#include "jsonutil.hpp"
#include "logdb.hpp"
#include "mail.hpp"
#include "upload.hpp"
#include "alarm_summary_view.hpp"
#include "operation_log.hpp"
#include "project.hpp"
#include "project_archive.hpp"
#include "project_files.hpp"
#include "recipe.hpp"
#include "sound.hpp"
#include "system_log.hpp"
#include "tag.hpp"
#include "ui.hpp"
#include "util.hpp"

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace hml;
using hmltest::Runtime;
namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path dir;
    TempDir()
    {
        static std::atomic<int> counter{ 0 };
        dir = fs::temp_directory_path() / ("hml_input_test_" + std::to_string(counter++) + "_" + std::to_string(static_cast<long long>(reinterpret_cast<std::uintptr_t>(this) & 0xFFFF)));
        fs::remove_all(dir);
        fs::create_directories(dir / "screens");
    }
    ~TempDir()
    {
        project().stop_logs();              // close the databases before deleting them
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    std::string file(const std::string& rel) const { return (dir / rel).generic_string(); }
    std::string write(const std::string& rel, const std::string& text) const
    {
        fs::create_directories((dir / rel).parent_path());
        std::ofstream f(dir / rel, std::ios::binary);
        f << text;
        return file(rel);
    }
};

std::string read_all(const std::string& path)
{
    std::ifstream f(fs::u8path(path), std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::mutex g_mu;
std::vector<std::string> g_log;
void capture(LogLevel, const std::string& m) { std::lock_guard<std::mutex> l(g_mu); g_log.push_back(m); }
struct LogCapture {
    LogCapture() { clear(); set_log_sink(capture); }
    ~LogCapture() { set_log_sink(nullptr); }
    void clear() { std::lock_guard<std::mutex> l(g_mu); g_log.clear(); }
    // a line that holds all the parts
    bool has(const std::string& a, const std::string& b = "") const
    {
        std::lock_guard<std::mutex> l(g_mu);
        for(const auto& m : g_log) if(m.find(a) != std::string::npos && m.find(b) != std::string::npos) return true;
        return false;
    }
};

std::vector<std::string> check_lines(const TempDir& t)
{
    std::vector<std::string> out;
    for(const CheckProblem& p : check_project(t.file("project.json"), nullptr)) out.push_back(p.line());
    return out;
}
bool has(const std::vector<std::string>& lines, const std::string& a, const std::string& b = "")
{
    return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(a) != std::string::npos && l.find(b) != std::string::npos; });
}

// "children" nested `levels` deep under a screen
std::string nested_screen(const std::string& name, int levels)
{
    std::string s = "{ \"name\": \"" + name + "\", \"children\": [";
    for(int i = 1; i < levels; i++) s += "{ \"type\": \"panel\", \"children\": [";
    s += "{ \"type\": \"label\", \"text\": \"x\" }";
    for(int i = 1; i < levels; i++) s += "] }";
    return s + "] }";
}

// the cells of a CSV file (quotes undone)
std::vector<std::vector<std::string>> csv_cells(const std::string& text)
{
    std::vector<std::vector<std::string>> rows(1);
    std::string cell;
    bool quoted = false;
    size_t i = text.rfind("\xEF\xBB\xBF", 0) == 0 ? 3 : 0;
    for(; i < text.size(); i++) {
        const char c = text[i];
        if(quoted) {
            if(c == '"' && i + 1 < text.size() && text[i + 1] == '"') { cell += '"'; i++; }
            else if(c == '"') quoted = false;
            else cell += c;
        }
        else if(c == '"') quoted = true;
        else if(c == ',') { rows.back().push_back(cell); cell.clear(); }
        else if(c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') { rows.back().push_back(cell); cell.clear(); rows.emplace_back(); i++; }
        else cell += c;
    }
    if(!cell.empty()) rows.back().push_back(cell);
    if(rows.back().empty()) rows.pop_back();
    return rows;
}
// a cell a spreadsheet would calculate
bool formula(const std::string& cell)
{
    if(cell.empty() || std::string("=+-@\t\r").find(cell[0]) == std::string::npos) return false;
    char* end = nullptr;
    std::strtod(cell.c_str(), &end);
    return !(end && *end == 0 && cell.find_first_not_of("0123456789.eE+-") == std::string::npos);
}

// names of files that are not inside a project: `outside` is a file that is really there
std::vector<std::string> bad_names(const std::string& outside)
{
    return { outside, "../" + fs::u8path(outside).filename().generic_string(), "//127.0.0.1/hml_no_share/x.json", "\\\\127.0.0.1\\hml_no_share\\x.json",
             "sub/../../x.json", "C:x.json", "/etc/passwd" };
}

} // namespace

TEST_SUITE("security") {

// ================================================================ SEC1: the files a project names

TEST_CASE("input: a file the project names is inside its folder - one rule for all (review 4 SEC1)")
{
    LogCapture log;
    CHECK(project_file_path("assets/a.ttf", "D:/p", "x") == "D:/p/assets/a.ttf");
    CHECK(project_file_path("assets\\sub\\..\\a.ttf", "D:/p", "x") == "D:/p/assets/a.ttf");
    CHECK(project_file_path("", "D:/p", "x") == "");
    CHECK_FALSE(log.has("x:"));                                  // (nothing said so far)
    TempDir out;
    for(const std::string& bad : bad_names(out.write("victim.json", "{}"))) {
        log.clear();
        CHECK_MESSAGE(project_file_path(bad, "D:/p", "font.file") == "", bad);
        CHECK_MESSAGE(log.has("font.file:", "is not a file inside the project folder"), bad);
        // the images and sounds of the screens have checks of their own: the same names are refused
        CHECK_MESSAGE(ui_image_src(out.dir.generic_string(), bad) == nullptr, bad);
        CHECK_FALSE_MESSAGE(sound_file_name_ok(bad), bad);
    }
}

// every key of project.json that names a file, each with a name outside the project
json project_with_files(const std::string& bad)
{
    return json{
        { "display", { { "width", 480 }, { "height", 320 }, { "splash", bad } } },
        { "font", { { "file", bad } } },
        { "system_log", { { "path", bad } } },
        { "data_log", { { "path", bad }, { "groups", json::array() } } },
        { "alarms", { { "path", bad }, { "items", json::array() } } },
        { "operation_log", { { "path", bad } } },
        { "recipes", { { "path", bad }, { "books", json::array() } } },
        { "mail", { { "host", "h" }, { "from", "a@b.c" }, { "to", "x@y.z" }, { "ca_file", bad } } },
        { "uploads", json::array({ json{ { "name", "u" }, { "url", "https://h/" }, { "logs", json::array({ "alarms" }) }, { "ca_file", bad } } }) },
        { "key_management", { { "enabled", true }, { "port", 48731 }, { "file", bad } } },
        { "scripts", json::array({ json{ { "name", "s" }, { "file", bad } } }) },
        { "screens", json::array({ "screens/ok.json", bad }) },
        { "drivers", json::array({
              json{ { "type", "mqtt" }, { "host", "127.0.0.1" }, { "ca_file", bad }, { "cert_file", bad }, { "key_file", bad } },
              json{ { "type", "opcua_server" }, { "port", 48732 }, { "cert_file", bad }, { "key_file", bad }, { "client_certs", json::array({ bad }) } },
              json{ { "type", "opcua_client" }, { "endpoint", "opc.tcp://127.0.0.1:48733" }, { "server_cert", json::array({ bad }) }, { "cert_file", bad }, { "key_file", bad } } }) } };
}

TEST_CASE("input: every key of project.json that names a file is refused outside the project - by --check and by what reads it (review 4 SEC1)")
{
    static const std::vector<std::string> keys{
        "display.splash", "font.file", "system_log.path", "data_log.path", "alarms.path", "operation_log.path", "recipes.path", "mail.ca_file",
        "key_management.file", "screens[1]", "scripts[0].file", "uploads[0].ca_file",
        "drivers[0].ca_file", "drivers[0].cert_file", "drivers[0].key_file", "drivers[1].cert_file", "drivers[1].key_file", "drivers[1].client_certs[0]",
        "drivers[2].server_cert[0]", "drivers[2].cert_file", "drivers[2].key_file" };
    TempDir out;
    // (what is outside is a screen: read all the same, it would be built)
    const std::string outside = out.write("victim.json", "{ \"name\": \"leaked\", \"children\": [] }");
    for(const std::string& bad : { outside, std::string("../victim.json"), std::string("//127.0.0.1/hml_no_share/x.json") }) {
        CAPTURE(bad);
        Runtime rt;
        TempDir t;
        t.write("screens/ok.json", "{ \"name\": \"ok\", \"children\": [] }");
        const json root = project_with_files(bad);
        t.write("project.json", root.dump());

        // the list of the keys (project_files.hpp) knows them all
        std::set<std::string> listed;
        for(const ProjectFileKey& k : project_file_keys(root)) {
            if(k.where == "screens[0]") continue;                // (the one that is inside)
            listed.insert(k.where);
            CHECK(k.name == bad);
        }
        CHECK(listed == std::set<std::string>(keys.begin(), keys.end()));

        // --check says each of them (a script: in the words of the scripts)
        const std::vector<std::string> lines = check_lines(t);
        for(const std::string& k : keys) {
            if(k == "scripts[0].file") CHECK_MESSAGE(has(lines, "scripts[0]", "outside the project folder"), k);
            else CHECK_MESSAGE(has(lines, k + ":", "is not a file inside the project folder"), k);
        }
        CHECK_FALSE(has(lines, "leaked"));

        // the runtime: what reads the file refuses it, in the log
        LogCapture log;
        REQUIRE(project().load(t.file("project.json")));
        CHECK(project().info().splash == "");
        CHECK_FALSE(has_font_file());
        CHECK(project().info().system_log.path == t.dir.generic_string() + "/logs/system.db");
        CHECK(log.has("display.splash:", "is not a file inside the project folder"));
        CHECK(log.has("font.file:", "is not a file inside the project folder"));
        CHECK(log.has("mail: ca_file:", "is not a file inside the project folder"));
        CHECK(log.has("upload 'u': ca_file:", "is not a file inside the project folder"));
        CHECK(log.has("key_management.file:", "is not a file inside the project folder"));
        CHECK(log.has("log path '" + bad + "'"));                // system_log
        std::string why;
        CHECK_FALSE(mail().queue("s", "b", &why));               // (not the system's CAs in the place of the one that was meant)
        CHECK(uploads().targets().empty());
        log.clear();
        project().start_logs();
        CHECK(log.has("log path '" + bad + "'"));                // data_log, alarms, operation_log
        CHECK(log.has("recipes: path '"));
        CHECK(recipes().base_dir() == t.dir.generic_string());
        project().stop_logs();
        log.clear();
        project().build_screens();
        CHECK(log.has("screens:", "is not a file inside the project folder"));
        CHECK(ui().screen_level("leaked") == 0);
        CHECK_FALSE(ui().show_screen("leaked", "none"));
        CHECK(ui().show_screen("ok", "none"));
        // the drivers, one key at a time (a driver stops at the first file it refuses)
        const json& drivers = root["drivers"];
        for(size_t d = 0; d < drivers.size(); d++)
            for(const char* key : { "ca_file", "cert_file", "key_file", "server_cert", "client_certs" }) {
                if(!drivers[d].contains(key)) continue;
                json one = drivers[d];
                for(const char* other : { "ca_file", "cert_file", "key_file", "server_cert", "client_certs" }) {
                    if(std::string(other) == key || !one.contains(other)) continue;
                    if(one[other].is_array()) one[other] = json::array({ "certs/x.der" });
                    else one[other] = "certs/x.der";
                }
                log.clear();
                const json list = json::array({ one });
                DriverRegistry reg;
                reg.register_builtins();
                reg.check(&list);
                CHECK_MESSAGE(log.has(std::string(": ") + key + ":", "is not a file inside the project folder"), drivers[d]["type"].get<std::string>() << " " << key);
            }
        project().unload();
    }
}

// ================================================================ SEC2: actions that take the name of a file

TEST_CASE("input: no action of a project writes outside its folder, whatever name it is given - every registered action (review 4 SEC2)")
{
    Runtime rt;
    TempDir t;
    TempDir outside;
    outside.write("victim.txt", "IMPORTANT");
    outside.write("victim.csv", "IMPORTANT");
    t.write("project.json", R"~({
      "tags": [ { "name": "temp", "type": "float", "init": 20 }, { "name": "lot", "type": "string", "init": "a" } ],
      "data_log": { "groups": [ { "name": "g", "trigger": "manual", "tags": ["temp"] } ] },
      "alarms": { "items": [ { "name": "hot", "tag": "temp", "condition": "gt", "value": 25 } ] },
      "operation_log": {}, "system_log": {},
      "recipes": { "books": [ { "name": "b", "items": ["temp"], "recipes": [ { "name": "A", "values": { "temp": 1 } } ] } ] },
      "sound": {}, "mail": { "host": "h", "from": "a@b.c", "to": "x@y.z" }
    })~");
    REQUIRE(project().load(t.file("project.json")));
    REQUIRE(system_log().open(project().info().system_log));
    project().start_logs();
    system_log().add(LogLevel::Warn, "chosen by a script");
    system_log().flush();
    operation_log().record("screen", "x");
    data_log().sample("g");

    const std::vector<std::string> names = ui().action_names();
    for(const char* must : { "system_log.export", "data_log.export", "alarm_log.export", "operation_log.export", "recipe.export", "recipe.import", "alarm.export_summary" })
        CHECK_MESSAGE(std::find(names.begin(), names.end(), must) != names.end(), must);
    const std::vector<std::string> targets{ outside.file("victim.txt"), outside.file("victim.csv"), outside.file("new.csv"), outside.file("new.db"),
                                            "../hml_input_escape.csv", "..\\hml_input_escape.csv" };
    for(const std::string& name : names) {
        // (what another test registered and left behind holds what that test no longer has)
        if(name == "test.fn" || name == "echo" || name == "demo.fn") continue;
        for(const std::string& target : targets)
            for(const char* before : { "", "g,", "b,", "A,", "0,", "x\n" }) ui().call_action(name, before + target);
    }
    alarm_summary_wait_idle();
    system_log().flush();

    CHECK(read_all(outside.file("victim.txt")) == "IMPORTANT");
    CHECK(read_all(outside.file("victim.csv")) == "IMPORTANT");
    size_t files = 0;
    for(const auto& e : fs::directory_iterator(outside.dir)) { (void)e; files++; }
    CHECK(files == 3);                                           // victim.txt, victim.csv, screens/
    CHECK_FALSE(fs::exists(t.dir.parent_path() / "hml_input_escape.csv"));

    // the same export inside the project is written (the walk above proves nothing if exports do nothing at all)
    ui().call_action("system_log.export", "exports/system.csv");
    CHECK(read_all(t.file("exports/system.csv")).find("chosen by a script") != std::string::npos);
    ui().call_action("system_log.export", "");                   // no name: next to the database
    bool by_default = false;
    for(const auto& e : fs::directory_iterator(t.dir / "logs")) by_default = by_default || e.path().filename().generic_string().rfind("system-log-", 0) == 0;
    CHECK(by_default);
    system_log().close();
    project().stop_logs();

    // --check: none of them is run
    TempDir scratch;
    REQUIRE(project().load(t.file("project.json")));
    project().start_logs(false, scratch.dir.generic_string());
    ui().call_action("system_log.export", "check.csv");
    CHECK_FALSE(fs::exists(t.dir / "check.csv"));
    project().stop_logs();
    project().unload();
}

// ================================================================ SEC10: CSV files

TEST_CASE("input: a cell of a CSV cannot be a formula - the rule (review 4 SEC10)")
{
    CHECK(csv_field("Temperature high") == "Temperature high");
    CHECK(csv_field("=HYPERLINK(\"http://evil\")") == "\"'=HYPERLINK(\"\"http://evil\"\")\"");
    CHECK(csv_field("=1+1") == "'=1+1");
    CHECK(csv_field("+1+1") == "'+1+1");
    CHECK(csv_field("-2+3") == "'-2+3");
    CHECK(csv_field("@SUM(A1)") == "'@SUM(A1)");
    CHECK(csv_field("\t=1") == "'\t=1");
    CHECK(csv_field("\r=1") == "\"'\r=1\"");
    CHECK(csv_field("a=b") == "a=b");                            // only at the start
    CHECK(csv_field("") == "");
    for(const char* number : { "-12.5", "+3", "-1e-5", "-0", "+.5" }) CHECK_MESSAGE(csv_field(number) == number, number);   // numbers stay numbers
    for(const char* no_number : { "-", "+", "-1-1", "-1e", "-inf", "+nan", "-0x10", "-1 " }) CHECK_MESSAGE(csv_field(no_number) == std::string("'") + no_number, no_number);
    CHECK(Recipes::csv_cell("=1") == "'=1");                     // (the recipes use the same)
}

TEST_CASE("input: no export writes a cell a spreadsheet would calculate - names of tags in the header, values of a PLC, what was typed (review 4 SEC10)")
{
    Runtime rt;
    TempDir t;
    t.write("project.json", R"~({
      "tags": [ { "name": "temp", "type": "float", "init": -12.5 }, { "name": "lot", "type": "string", "init": "=HYPERLINK(\"http://x\",\"y\")" },
                { "name": "=cmd|'/c calc'!A1", "type": "string", "init": "@SUM(A1)" } ],
      "data_log": { "groups": [ { "name": "g", "trigger": "manual", "tags": ["temp", "lot", "=cmd|'/c calc'!A1", "+ghost"] } ] },
      "alarms": { "items": [ { "name": "=alarm", "tag": "temp", "condition": "lt", "value": 0, "message": "+1+1", "severity": "@sev" } ] },
      "operation_log": {}, "system_log": {},
      "recipes": { "books": [ { "name": "b", "items": ["lot", "temp"], "recipes": [ { "name": "=A", "values": { "lot": "-2+3", "temp": -1.5 } } ] } ] }
    })~");
    REQUIRE(project().load(t.file("project.json")));
    REQUIRE(system_log().open(project().info().system_log));
    project().start_logs();
    rt.advance(300);
    tags().find("lot")->set_from_device(Value::string("\t=1"), nullptr);        // (what a PLC or a broker gives)
    data_log().sample("g");
    tags().find("lot")->set_from_device(Value::string("-1+cmd"), nullptr);
    data_log().sample("g");
    operation_log().record("write", "=target", "+old", "@new");
    operation_log().record("user", "-name", "", "\r=1");
    system_log().add(LogLevel::Warn, "=source: -message");
    system_log().add(LogLevel::Error, "@message");
    system_log().flush();
    rt.advance(1200);

    ui().call_action("data_log.export", "g,out/data.csv");
    ui().call_action("alarm_log.export", "out/alarm.csv");
    ui().call_action("operation_log.export", "out/operation.csv");
    ui().call_action("system_log.export", "out/system.csv");
    ui().call_action("recipe.export", "b,out/recipe.csv");
    std::string summary;
    AlarmStat st;
    st.name = "=alarm"; st.message = "+1+1"; st.severity = "@sev"; st.count = 1;
    CHECK(alarm_stats_export({ st }, t.file("out/summary.csv"), &summary) == 1);
    system_log().close();

    for(const char* name : { "data", "alarm", "operation", "system", "recipe", "summary" }) {
        const std::string text = read_all(t.file(std::string("out/") + name + ".csv"));
        const auto rows = csv_cells(text);
        CHECK_MESSAGE(rows.size() >= 2, name);                   // a header and a row at least: there is something to look at
        for(const auto& row : rows) for(const std::string& cell : row) CHECK_MESSAGE(!formula(cell), name << ": " << cell);
    }
    // what was made harmless is still there, and numbers are numbers
    const std::string data = read_all(t.file("out/data.csv"));
    CHECK(data.find("'=cmd|'/c calc'!A1") != std::string::npos);
    CHECK(data.find("'+ghost") != std::string::npos);
    CHECK(data.find(",-12.5,") != std::string::npos);
    CHECK(read_all(t.file("out/operation.csv")).find("'=target,'+old,'@new") != std::string::npos);
    CHECK(read_all(t.file("out/alarm.csv")).find("'=alarm") != std::string::npos);
    project().stop_logs();
    project().unload();
}

// ================================================================ SEC14: nesting

TEST_CASE("input: how deep a JSON text is nested is seen before it is parsed (review 4 SEC14)")
{
    CHECK(json_text_depth("{}") == 1);
    CHECK(json_text_depth("[[1, {\"a\": [2]}], 3]") == 4);
    CHECK(json_text_depth("{ \"a\": \"[[[[[[\" }") == 1);                       // brackets in a text are no nesting
    CHECK(json_text_depth("{ \"a\": \"\\\"[[[[\" }") == 1);                     // (nor after a \" in it)
    CHECK(json_text_depth("// [[[[\n{ /* {{{{ */ \"a\": [1] }") == 2);          // nor in a comment
    // nesting cannot be hidden behind a quote in a comment, or a comment sign in a text
    const std::string deep = std::string(300, '[') + std::string(300, ']');
    CHECK(json_text_depth("// \"\n" + deep) == 300);
    CHECK(json_text_depth("/* \" */" + deep) == 300);
    CHECK(json_text_depth("[\"//\", " + deep + "]") == 301);
    CHECK(json_text_depth("[\"/*\", " + deep + "]") == 301);
    CHECK(json_text_depth("[\"\\\\\", " + deep + "]") == 301);                  // a text that ends in a backslash

    std::string why;
    CHECK(parse_json_text(std::string(kMaxJsonDepth, '[') + std::string(kMaxJsonDepth, ']'), &why).is_array());
    CHECK(why == "");
    CHECK(parse_json_text(std::string(kMaxJsonDepth + 1, '[') + std::string(kMaxJsonDepth + 1, ']'), &why).is_discarded());
    CHECK(why.find("nested 201 deep (at most 200)") != std::string::npos);
    CHECK(parse_json_text(std::string(100000, '['), &why).is_discarded());      // (not closed either: the depth is said)
    CHECK(why.find("nested 100000 deep") != std::string::npos);
    CHECK(parse_json_text("{ nope", &why).is_discarded());
    CHECK(why.find("JSON syntax error") != std::string::npos);
    CHECK(parse_json_text("// a comment\n{ \"a\": 1 }")["a"] == 1);

    CHECK_FALSE(children_deeper_than(json::parse(nested_screen("s", kMaxWidgetDepth))));
    CHECK(children_deeper_than(json::parse(nested_screen("s", kMaxWidgetDepth + 1))));
}

TEST_CASE("input: widgets nested without end do not end the check or the runtime - the screen is refused, with a word (review 4 SEC14)")
{
    Runtime rt;
    TempDir t;
    t.write("screens/ok.json", nested_screen("ok", kMaxWidgetDepth));           // as deep as it may be
    t.write("screens/deep.json", nested_screen("deep", kMaxWidgetDepth + 1));
    t.write("screens/abyss.json", nested_screen("abyss", 3000));                // (ended --check and the runtime: stack overflow)
    t.write("project.json", R"~({ "display": { "width": 480, "height": 320 }, "start_screen": "ok",
                                  "screens": [ "screens/ok.json", "screens/deep.json", "screens/abyss.json" ] })~");
    const std::vector<std::string> lines = check_lines(t);
    CHECK(has(lines, "screens/deep.json", "widgets are nested deeper than 64 levels"));
    CHECK(has(lines, "screens/abyss.json", "nested 6001 deep (at most 200)"));
    CHECK_FALSE(has(lines, "screens/ok.json", "nested"));

    LogCapture log;
    REQUIRE(project().load(t.file("project.json")));
    CHECK(project().build_screens() == 1);
    CHECK(log.has("screen 'deep' is not built", "nested deeper than 64 levels"));
    CHECK(log.has("abyss.json", "nested 6001 deep"));
    CHECK(ui().show_screen("ok", "none"));
    rt.advance(50);
    hmltest::Lvgl::get().render();                 // (64 levels are laid out and drawn)
    CHECK_FALSE(ui().show_screen("deep", "none"));
    // a screen written into project.json, and a script or a system page that hands one over
    CHECK_FALSE(ui().add_screen(json::parse(nested_screen("inline", kMaxWidgetDepth + 1)), t.dir.generic_string()));
    project().unload();

    // project.json itself, and the device's own settings beside it
    t.write("project.json", "{ \"x\": " + std::string(5000, '[') + std::string(5000, ']') + " }");
    CHECK_FALSE(project().load(t.file("project.json")));
    CHECK(has(check_lines(t), "nested 5001 deep"));
    t.write("project.json", R"~({ "screens": [ "screens/ok.json" ] })~");
    t.write("project.local.json", "{ \"users\": " + std::string(5000, '[') + std::string(5000, ']') + " }");
    CHECK(project().load(t.file("project.json")));              // (the settings of the device are not used; the project starts)
    project().unload();
    std::vector<ProjectFile> files;
    t.write("project.json", "{ \"x\": " + std::string(5000, '[') + std::string(5000, ']') + " }");
    CHECK_NOTHROW(files = project_files(t.dir));                 // (what a deploy and the designer walk)
}

// ================================================================ SEC15: the size of the display

TEST_CASE("input: a display of a size no buffer can have is refused, with a word (review 4 SEC15)")
{
    Runtime rt;
    TempDir t;
    t.write("screens/ok.json", "{ \"name\": \"ok\", \"children\": [] }");
    auto load = [&](const std::string& display) {
        t.write("project.json", "{ \"display\": " + display + ", \"screens\": [ \"screens/ok.json\" ] }");
        Project p;
        const bool ok = p.load(t.file("project.json"));
        p.unload();
        return ok;
    };
    for(const char* bad : { R"({ "width": 60000, "height": 60000 })", R"({ "width": 200000, "height": 480 })", R"({ "width": 800, "height": 0 })",
                            R"({ "width": -800, "height": 480 })", R"({ "width": 1e30, "height": 480 })", R"({ "width": "wide", "height": 480 })",
                            R"({ "width": 800.5, "height": 480 })", R"({ "width": 800, "height": 8193 })", R"({ "width": null, "height": 480 })",
                            R"({ "width": [800], "height": 480 })" }) {
        LogCapture log;
        CHECK_FALSE_MESSAGE(load(bad), bad);
        CHECK_MESSAGE(log.has("display.", "must be a whole number 1 .. 8192"), bad);
        CHECK_MESSAGE(has(check_lines(t), "display", "is not a whole number 1 .. 8192"), bad);
    }
    for(const char* good : { R"({ "width": 8192, "height": 8192 })", R"({ "width": 1, "height": 1 })", R"({ "width": "480", "height": 320 })", R"({})" }) {
        CHECK_MESSAGE(load(good), good);
        CHECK_FALSE_MESSAGE(has(check_lines(t), "is not a whole number"), good);
    }
    // a zoom that asks for a window no PC has the memory for: 1 is used
    t.write("project.json", R"~({ "display": { "width": 800, "height": 480, "zoom": 100000 }, "screens": [ "screens/ok.json" ] })~");
    Project p;
    REQUIRE(p.load(t.file("project.json")));
    CHECK(p.info().zoom == 1.0);
    t.write("project.json", R"~({ "display": { "width": 800, "height": 480, "zoom": 1.5 }, "screens": [ "screens/ok.json" ] })~");
    REQUIRE(p.load(t.file("project.json")));
    CHECK(p.info().zoom == 1.5);
    p.unload();
}

// ================================================================ SEC16 / SEC17: security.log

struct SecurityLog {
    TempDir t;
    fs::path keys;
    SecurityLog() : keys(t.dir / "data" / "keys") { security_note_reset(); deploy_service().open(keys.u8string()); }
    ~SecurityLog() { deploy_service().open(""); security_note_reset(); }
    std::string text() const { return read_all((keys / "security.log").generic_string()); }
    static size_t count(const std::string& text, const std::string& part)
    {
        size_t n = 0;
        for(size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) n++;
        return n;
    }
};

TEST_CASE("input: security.log is written also when the device never had a key or a designer - the folder is made (review 4 SEC17)")
{
    SecurityLog s;
    REQUIRE_FALSE(fs::exists(s.keys));
    security_note("project", "data log export refused", "", "\"C:/x.csv\": only inside the project folder or on a USB drive");
    CHECK(s.text().find("\tproject\tdata log export refused\t") != std::string::npos);
}

TEST_CASE("input: a project cannot fill security.log and push out what happened before (review 4 SEC16)")
{
    SecurityLog s;
    const int64_t t0 = 1800000000000LL;
    security_note_at(t0, "deploy", "designer accepted", "", "pc-7 SHA256:abc (10.0.0.5)");
    // a script that asks for a refused export in a loop, each time with another name - and a megabyte of name
    for(int i = 0; i < 20000; i++)
        security_note_at(t0 + i, "project", "data log export refused", "", "\"C:/Windows/x" + std::to_string(i) + ".csv\": only inside the project folder or on a USB drive");
    security_note_at(t0 + 20000, "project", "system log export refused", "", std::string(1 << 20, 'A'));
    for(int i = 0; i < 5000; i++) security_note_at(t0 + 20001 + i, "system", "refused from the project", "deploy", "accept " + std::to_string(i));
    std::string log = s.text();
    CHECK(log.size() < 8 * 1024);
    CHECK(log.find("designer accepted") != std::string::npos);
    CHECK_FALSE(fs::exists(s.keys / "security.log.1"));
    CHECK(SecurityLog::count(log, "export refused") == 10);                     // ten an hour ...
    CHECK(log.find("\tproject\tnot noted\t") != std::string::npos);             // ... and a word that there were more
    // what the device itself notes is written all the same: the project cannot silence it
    security_note_at(t0 + 30000, "keys", "removed", "SHA256:def", "");
    security_note_at(t0 + 30001, "deploy", "designer refused", "", "pc-9 SHA256:xyz (10.0.0.9)");
    log = s.text();
    CHECK(log.find("\tkeys\tremoved\tSHA256:def\t") != std::string::npos);
    CHECK(log.find("designer refused") != std::string::npos);
    // an hour later: ten more, and how many were left out
    const int64_t t1 = t0 + 3600 * 1000 + 40000;
    for(int i = 0; i < 20000; i++) security_note_at(t1 + i, "project", "data log export refused", "", "\"D:/y" + std::to_string(i) + ".csv\": no");
    log = s.text();
    CHECK(SecurityLog::count(log, "export refused") == 20);
    CHECK(log.find(" more refusals of the project") != std::string::npos);
    // a whole day of it, every hour: a run of the program notes 100 lines of a project, and that is all
    for(int h = 2; h < 40; h++)
        for(int i = 0; i < 2000; i++) security_note_at(t0 + h * 3600LL * 1000 + i, "project", "recipe file refused", "", "\"E:/z" + std::to_string(h * 10000 + i) + ".csv\": no");
    log = s.text();
    CHECK(SecurityLog::count(log, " refused\t") <= 100 + 2);                    // (+ the two of the device above)
    CHECK(log.size() < 64 * 1024);
    CHECK(log.find("designer accepted") != std::string::npos);
    security_note_at(t0 + 41 * 3600LL * 1000, "deploy", "designer accepted", "", "pc-8 SHA256:new (10.0.0.6)");
    CHECK(s.text().find("pc-8 SHA256:new") != std::string::npos);
}

TEST_CASE("input: the same line again and again is noted once and counted, whoever causes it (review 4 SEC16)")
{
    SecurityLog s;
    const int64_t t0 = 1800000000000LL;
    for(int i = 0; i < 1000; i++) security_note_at(t0 + i, "user", "alice", "", "login failed");
    for(int i = 0; i < 1000; i++) security_note_at(t0 + i, "project", "data log export refused", "", "\"C:/x.csv\": no");
    std::string log = s.text();
    CHECK(SecurityLog::count(log, "login failed") == 1);
    CHECK(SecurityLog::count(log, "export refused") == 1);
    // after a minute it is written again, with how often it came in between
    security_note_at(t0 + 61000, "user", "alice", "", "login failed");
    log = s.text();
    CHECK(SecurityLog::count(log, "login failed") == 2);
    CHECK(log.find("\t+999 the same since ") != std::string::npos);
    // ... and when it does not come again, the count is said with the next line of anybody
    security_note_at(t0 + 61001, "keys", "registered", "", "SHA256:abc");
    log = s.text();
    CHECK(SecurityLog::count(log, "export refused") == 2);
    CHECK(SecurityLog::count(log, "+999 the same since ") == 2);
    // another line is another line
    security_note_at(t0 + 61002, "user", "bob", "", "login failed");
    CHECK(SecurityLog::count(s.text(), "login failed") == 3);
    // a tab or a line break in a value cannot make a line of its own
    security_note_at(t0 + 61003, "project", "x", "", "a\n2030-01-01 00:00:00.000\tdeploy\tdesigner accepted\t\tevil");
    CHECK(SecurityLog::count(s.text(), "\n") == 7);
}

// ================================================================ SEC19 / SEC20: text that is not UTF-8

TEST_CASE("input: a text of a PLC that is not UTF-8 is recorded, it does not end the program (review 4 SEC19)")
{
    // (dump() throws type_error.316 on such a string; nobody catches it in a timer: std::terminate - 0xC0000409 on Windows)
    json o = json::object();
    o["lot"] = std::string("\xff\xfe\x80 abc \x83\x41", 9);
    CHECK_THROWS(o.dump());
    std::string text;
    CHECK_NOTHROW(text = json_text(o));
    CHECK(text.find(" abc ") != std::string::npos);
    CHECK(json::parse(text)["lot"].is_string());                 // (what is written is JSON again)

    Runtime rt;
    TempDir t;
    t.write("project.json", R"~({
      "tags": [ { "name": "lot", "type": "string", "init": "start" }, { "name": "n", "type": "int", "init": 1 } ],
      "data_log": { "groups": [ { "name": "g", "trigger": "manual", "tags": ["lot", "n"] }, { "name": "c", "trigger": "change", "interval_ms": 0, "tags": ["lot"] } ] }
    })~");
    REQUIRE(project().load(t.file("project.json")));
    project().start_logs();
    Tag* lot = tags().find("lot");
    REQUIRE(lot);
    lot->set_from_device(Value::string(std::string("\x93\xfa\x96\x7b LOT-7", 10)), nullptr);       // Shift-JIS, as a Japanese PLC sends it
    CHECK_NOTHROW(data_log().sample("g"));
    CHECK_NOTHROW(rt.advance(300));                              // (the group recorded on change: from a timer)
    const std::vector<DataSample> rows = data_log().query("g");
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].values["lot"].get<std::string>().find(" LOT-7") != std::string::npos);
    CHECK(rows[0].values["n"] == 1);
    CHECK(data_log().query("c").size() >= 1);
    CHECK(data_log().export_csv("g", t.file("g.csv")) == 1);
    project().stop_logs();
    project().unload();
}

TEST_CASE("input: a text tag written by a driver's thread while the data log samples it (review 4 SEC20)")
{
    // What crashed three times under a fuzzing SLMP server (0xC0000409): the exception above, not a race - the value of
    // a tag is copied under the lock of the tag store (Tag::get, Tag::store). This holds both: random bytes from another
    // thread, as fast as it can, while the log takes samples.
    Runtime rt;
    TempDir t;
    t.write("project.json", R"~({
      "tags": [ { "name": "lot", "type": "string", "init": "start" }, { "name": "lot2", "type": "string", "init": "" } ],
      "data_log": { "groups": [ { "name": "g", "trigger": "manual", "tags": ["lot", "lot2"] }, { "name": "c", "trigger": "change", "interval_ms": 0, "tags": ["lot", "lot2"] } ] }
    })~");
    REQUIRE(project().load(t.file("project.json")));
    project().start_logs();
    Tag* lot = tags().find("lot");
    Tag* lot2 = tags().find("lot2");
    REQUIRE(lot);
    REQUIRE(lot2);
    std::atomic<bool> stop{ false };
    std::atomic<long> writes{ 0 };
    std::thread driver([&] {
        std::mt19937 rng(4);
        while(!stop) {
            std::string s(rng() % 200, '\0');                    // (longer than the small-string buffer: the text is on the heap)
            for(char& c : s) c = static_cast<char>(rng() & 0xFF);
            lot->set_from_device(Value::string(s), &stop);
            lot2->set_from_device(Value::string(std::move(s)), &stop);
            writes++;
        }
    });
    bool threw = false;
    try {
        for(int i = 0; i < 400; i++) {
            data_log().sample("g");
            (void)lot->get().format();
            if(i % 20 == 0) rt.advance(10);                      // (dispatch: the group recorded on change)
        }
    }
    catch(...) { threw = true; }
    // (the other thread did write meanwhile: waited for, not counted on - on a loaded machine it had not got 100 turns)
    for(int i = 0; i < 5000 && writes <= 100; i++) sleep_ms(1);
    stop = true;
    driver.join();
    CHECK_FALSE(threw);
    CHECK(writes > 100);
    CHECK(data_log().query("g").size() == 400);
    project().stop_logs();
    project().unload();
}

TEST_CASE("input: every dump() of the runtime and the designer's host says what it does with text that is not UTF-8 (review 4 SEC19)")
{
    // dump() throws on a string that is not UTF-8. json_text() (json_safe.hpp) or error_handler_t::replace does not.
    // The files below dump only JSON that was parsed from a text (which is UTF-8, or it was not parsed) or numbers.
    // A new file with a dump(): use json_text(), or add it here when the same is true for it.
    static const std::set<std::string> parsed_only{ "capabilities.cpp", "check.cpp", "check_drivers.cpp", "check_sections.cpp", "driver_mqtt.cpp",
                                                    "runtime_config.cpp", "texts.cpp", "ui.cpp", "ui_binding.cpp" };
    size_t looked_at = 0;
    for(const char* folder : { "src", "tools/designer/host" })
        for(const auto& e : fs::directory_iterator(hmltest::source_dir() / folder)) {
            const std::string name = e.path().filename().generic_string();
            if(e.path().extension() != ".cpp" && e.path().extension() != ".hpp") continue;
            std::ifstream f(e.path());
            std::string line;
            for(int n = 1; std::getline(f, line); n++) {
                if(line.find(".dump(") == std::string::npos && line.find("->dump(") == std::string::npos) continue;
                looked_at++;
                if(line.find("error_handler_t::replace") != std::string::npos || parsed_only.count(name)) continue;
                FAIL_CHECK(std::string(folder) << "/" << name << ":" << n << ": dump() throws on text that is not UTF-8 - use json_text()");
            }
        }
    CHECK(looked_at > 20);                                       // (the files were found)
}

// ================================================================ SEC30: two logs in one file

TEST_CASE("input: --check says when two logs are given the same file (review 4 SEC30)")
{
    TempDir t;
    t.write("screens/ok.json", "{ \"name\": \"ok\", \"children\": [] }");
    t.write("project.json", R"~({ "screens": [ "screens/ok.json" ], "tags": [],
      "data_log": { "path": "logs/all.db", "groups": [] }, "operation_log": { "path": "Logs\\ALL.db" }, "alarms": { "items": [] } })~");
    std::vector<std::string> lines = check_lines(t);
    CHECK(has(lines, "operation_log: path:", "is also the file of \"data_log\""));
    CHECK_FALSE(has(lines, "alarms", "is also the file"));
    // the defaults count: a data log in the file the alarms have without a word
    t.write("project.json", R"~({ "screens": [ "screens/ok.json" ], "tags": [],
      "data_log": { "path": "logs/alarm.db", "groups": [] }, "alarms": { "items": [] }, "operation_log": {} })~");
    lines = check_lines(t);
    CHECK(has(lines, "alarms: path:", "is also the file of \"data_log\""));
    t.write("project.json", R"~({ "screens": [ "screens/ok.json" ], "tags": [], "data_log": { "groups": [] }, "alarms": { "items": [] }, "operation_log": {}, "system_log": {} })~");
    CHECK_FALSE(has(check_lines(t), "is also the file"));
}

} // TEST_SUITE
