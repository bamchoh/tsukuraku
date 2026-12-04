// Tests of the designer host's checks that need no window (host/util.cpp): the command line of a program it
// starts, the folder a deploy goes into, which document is the designer's page, the files of a project that is opened
// or saved, the keys an earlier version left next to the program. Run by ctest (label small).
#include "../host/host.hpp"

using namespace designer_host;

namespace {
int g_failed = 0;
void check(bool ok, const std::string& what)
{
    if(ok) return;
    g_failed++;
    std::printf("FAILED: %s\n", what.c_str());
}
}

int main()
{
    // ---- deploy: the folder on the target (review 4, SEC27)
    for(const char* good : { ".", "hml", "hml/line-1", "/opt/hml", "a.b/c_d", "a/..b/c", "a/b../c", "..." })
        check(remote_dir_ok(good), std::string("remote folder allowed: ") + good);
    for(const char* bad : { "", "..", "../x", "hml/..", "hml/../..", "hml/../../etc", "/opt/../etc", "a/../b", "-rf", "hml;id", "hml x", "$(id)", "a\\..\\b", "~/x" })
        check(!remote_dir_ok(bad), std::string("remote folder refused: ") + bad);

    // ---- deploy over SSH: a runtime that was sent is checked, the one before is kept, the new one is on trial (review 4,
    // SEC31; what the functions do is run by tests/ssh_runtime_swap.sh on Linux - here: they are in the host, as one line)
    {
        const RuntimeSwap swap = runtime_swap_commands();
        check(swap.functions.find('\n') == std::string::npos && swap.functions.find('\r') == std::string::npos, "the functions of the swap are one line");
        check(swap.functions.find('#') == std::string::npos, "no comment in the line (it would end the command)");
        check(swap.functions.find('"') == std::string::npos, "no double quote in the line (it is one argument of ssh)");
        check(swap.functions.size() > 2 && swap.functions.compare(swap.functions.size() - 2, 2, "; ") == 0, "the line ends with '; ': the deploy's own command follows");
        for(const std::string name : { swap.before, swap.after })
            check(!name.empty() && swap.functions.find(name + "() {") != std::string::npos, "the function is defined: " + name);
        for(const char* part : { "hml_runtime.new --help", "hml_runtime.prev", "hml_runtime.trial", "mv -f hml_runtime.new hml_runtime" })
            check(swap.functions.find(part) != std::string::npos, std::string("the swap has: ") + part);
    }

    // ---- which document is the designer's page (review 4, SEC4)
    const std::string page = file_url(upath("C:/Program Files/Tsukuraku #1/100%/designer/index.html"));
    check(page == "file:///C:/Program%20Files/Tsukuraku%20%231/100%25/designer/index.html", "file_url: " + page);
    check(file_url(upath("/opt/tsukuraku/designer/index.html")) == "file:///opt/tsukuraku/designer/index.html", "file_url of a path that starts with /");
    for(const std::string same : { page, page + "#top", page + "?x=1", page + "?x=1#top",
                                   std::string("file:///C:/Program Files/Tsukuraku %231/100%25/designer/index.html"),
                                   std::string("FILE:///C:/Program%20Files/Tsukuraku%20%231/100%25/designer/index.html"),
                                   std::string("file:///C:\\Program%20Files\\Tsukuraku%20%231\\100%25\\designer\\index.html") })
        check(same_page(same, page), "the designer's page: " + same);
#ifdef _WIN32
    check(same_page("file:///c:/program%20files/tsukuraku%20%231/100%25/DESIGNER/Index.html", page), "the designer's page in another case of letters (Windows)");
#endif
    for(const std::string other : { std::string(), std::string("about:blank"), std::string("file:///"), std::string("file:///C:/Users/x/Downloads/evil.html"),
                                    std::string("file:///C:/Program%20Files/Tsukuraku%20%231/100%25/designer/evil.html"),
                                    std::string("file:///C:/Program%20Files/Tsukuraku%20%231/100%25/designer/index.html/x"),
                                    std::string("file:///C:/Program%20Files/Tsukuraku%20%231/100%25/designer/index.html.html"),
                                    std::string("file:///C:/Program%20Files/Tsukuraku%20/designer/index.html"),
                                    std::string("file://server/C:/Program%20Files/Tsukuraku%20%231/100%25/designer/index.html"),
                                    std::string("https://example.com/C:/Program%20Files/Tsukuraku%20%231/100%25/designer/index.html"),
                                    std::string("https://example.com/#file:///C:/Program%20Files/Tsukuraku%20%231/100%25/designer/index.html"),
                                    std::string("data:text/html,<script>hml_info()</script>"),
                                    std::string("javascript:file:///C:/Program%20Files/Tsukuraku%20%231/100%25/designer/index.html") })
        check(!same_page(other, page), "not the designer's page: " + other);
    check(!same_page("", ""), "nothing is no page");

    // ---- a project that is opened: no screen file outside its folder (review 4, SEC28: these checks had no test)
    auto proj = [](const std::string& screen) { return json{ { "screens", json::array({ "screens/main.json", screen }) } }; };
    for(const char* good : { "screens/a.json", "a.json", "screens/sub/b.json", "screens/a b.json", "screens/..a.json", "SCREENS/A.JSON" })
        check(screens_outside(proj(good)).empty(), std::string("screen file allowed: ") + good);
    for(const char* bad : { "../a.json", "screens/../../a.json", "/etc/passwd", "C:/Users/x/a.json", "c:a.json", "\\\\server\\share\\a.json", "//server/share/a.json",
                            "screens\\..\\..\\a.json", "", "screens/a.json.", "screens/a.json ", "screens/a.json::$DATA" })
        check(!screens_outside(proj(bad)).empty(), std::string("screen file refused: [") + bad + "]");
    check(screens_outside(proj("../a.json")).find("\"../a.json\"") != std::string::npos, "the message names the file");
    check(screens_outside(json::object()).empty() && screens_outside(json{ { "screens", "x" } }).empty() && screens_outside(json::array()).empty(), "a project without a list of screens");
    check(screens_outside(json{ { "screens", json::array({ json{ { "name", "inline" } }, 5 }) } }).empty(), "screens written in project.json itself are no files");

    // ---- files that are saved: all of them inside the project, or none is written
    auto files = [](const std::string& rel) { return json::array({ json{ { "rel", "project.json" }, { "text", "{}" } }, json{ { "rel", rel }, { "text", "x" } } }); };
    for(const char* good : { "screens/a.json", "assets/logo.png", "a/b/c/d.json", "scripts/s.lua" })
        check(files_outside(files(good)).empty(), std::string("file to save allowed: ") + good);
    for(const char* bad : { "../a.json", "a/../../b.json", "/tmp/x", "C:/Windows/x.json", "C:\\Windows\\x.json", "\\\\server\\share\\x", "..", "", "a/./../../x",
                            "project.json.", "a/b.json:stream" })
        check(!files_outside(files(bad)).empty(), std::string("file to save refused: [") + bad + "]");
    check(!files_outside(json::array({ json{ { "rel", 5 }, { "text", "x" } } })).empty(), "a name that is not a text is refused");
    check(!files_outside(json::array({ json{ { "rel", "a.json" }, { "text", 5 } } })).empty(), "a content that is not a text is refused");
    check(files_outside(json::array({ json{ { "rel", "../x" } }, "nonsense" })).empty(), "an entry without a content is not written at all (skipped)");
    check(files_outside(files("../a.json")).find("\"../a.json\" is not a file inside the project") != std::string::npos, "the message names the file");

    // ---- keys/ next to the program (earlier versions, or planted): nothing of it is taken over - not a
    // known_devices.json (SEC28), not the identity (#423: a planted pair became the engineer's identity)
    {
        std::error_code ec;
        const fs::path base = fs::temp_directory_path() / ("hml_host_test_" + std::to_string(static_cast<long long>(std::time(nullptr))));
        const fs::path old = base / "program" / "keys", mine = base / "user" / "keys";
        fs::remove_all(base, ec);
        fs::create_directories(old, ec);
        fs::create_directories(mine, ec);
        check(keys_beside_program(old, mine).empty(), "no keys next to the program: nothing to say");
        check(write_text(old / "designer.crt", "CERT") && write_text(old / "designer.key", "KEY"), "a planted identity is written");
        check(write_text(old / "known_devices.json", "{ \"10.0.0.66:4856\": \"SHA256:planted\" }"), "a planted list of devices is written");
        check(write_text(mine / "known_devices.json", "{ \"10.0.0.5:4856\": \"SHA256:confirmed\" }"), "the user's own list is written");
        // the user has no identity yet (this is when it was taken over)
        std::string note = keys_beside_program(old, mine);
        check(!fs::exists(mine / "designer.key", ec) && !fs::exists(mine / "designer.crt", ec), "the identity next to the program does not become the user's");
        check(note.find("are not used") != std::string::npos, "the user is told: " + note);
        check(note.find(ustr(old)) != std::string::npos && note.find(ustr(mine)) != std::string::npos, "the note names both folders (how to take them on purpose)");
        bool ok = false;
        check(read_text(old / "designer.key", &ok) == "KEY" && ok, "the pair stays where it is (it may be the user's own, of an earlier version)");
        const std::string known = read_text(mine / "known_devices.json", &ok);
        check(known.find("planted") == std::string::npos, "a device listed next to the program is not trusted: " + known);
        check(known.find("SHA256:confirmed") != std::string::npos, "the devices the user confirmed stay");
        check(!fs::exists(old / "known_devices.json", ec), "the planted list is removed");
        // the designer has made its own identity: the pair next to the program still is not it, and is still said
        check(write_text(mine / "designer.crt", "MYCERT") && write_text(mine / "designer.key", "MYKEY"), "the user's own identity");
        check(!keys_beside_program(old, mine).empty(), "said as long as the files lie there");
        check(read_text(mine / "designer.key", &ok) == "MYKEY", "the user's identity is not replaced");
        // the user copied the old pair on purpose: it is the user's identity now, nothing to say
        check(write_text(mine / "designer.crt", "CERT") && write_text(mine / "designer.key", "KEY"), "copied by hand");
        check(keys_beside_program(old, mine).empty(), "the same pair on both sides: no note");
        // a list alone and no list of the user's: none appears
        fs::remove(mine / "known_devices.json", ec);
        check(write_text(old / "known_devices.json", "{ \"10.0.0.66:4856\": \"SHA256:planted\" }"), "a planted list again");
        keys_beside_program(old, mine);
        check(!fs::exists(mine / "known_devices.json", ec), "no list of devices appears from next to the program");
        check(!fs::exists(old / "known_devices.json", ec), "the planted list is removed");
        fs::remove_all(base, ec);
    }

#ifdef _WIN32
    // ---- the command line of a program: what the program reads back is what was given (review 4, SEC27)
    const std::vector<std::string> args{ "plain", "", "two words", "C:\\dir with space\\", "C:\\dir\\", "\\\\server\\share\\", "a\"b", "a\\\"b", "a\\\\\"b\\\\",
                                         "\"", "\\", "\\\\", "x\" --exit-after 1 \"", "end\\\" --project \"C:\\other", "日本語 フォルダ\\", "%PATH%", "a\tb" };
    std::wstring line = quote_arg("C:\\Program Files\\x\\prog.exe");
    for(const auto& a : args) line += L" " + quote_arg(a);
    int n = 0;
    LPWSTR* back = CommandLineToArgvW(line.c_str(), &n);
    check(back && n == static_cast<int>(args.size()) + 1, "the command line has as many arguments as were given: " + std::to_string(n));
    if(back) {
        check(narrow(back[0]) == "C:\\Program Files\\x\\prog.exe", "the program's own path");
        for(int i = 1; i < n && i <= static_cast<int>(args.size()); i++)
            check(narrow(back[i]) == args[static_cast<size_t>(i) - 1], "argument " + std::to_string(i) + ": [" + narrow(back[i]) + "] for [" + args[static_cast<size_t>(i) - 1] + "]");
        LocalFree(back);
    }
#endif

    std::printf(g_failed ? "%d check(s) failed\n" : "host checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
