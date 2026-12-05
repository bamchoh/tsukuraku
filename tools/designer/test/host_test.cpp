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

    // ---- files are replaced in one step, a Save is a set (review 5, FR3: a kill during Save left project.json or a
    // screen empty or cut). What a kill leaves at each step is made by save_files(..., stop_after) and looked at.
    {
        std::error_code ec;
        const fs::path dir = fs::temp_directory_path() / ("hml_host_save_" + std::to_string(static_cast<long long>(std::time(nullptr))));
        fs::remove_all(dir, ec);
        fs::create_directories(dir / "screens", ec);
        bool ok = false;
        auto text = [&](const char* rel) { return read_text(dir / upath(rel), &ok); };
        auto leftovers = [&] {
            std::string names;
            for(auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                const std::string n = ustr(it->path().filename());
                if(n.find(".hmlsave") != std::string::npos || n.find(".tmp") != std::string::npos) names += n + " ";
            }
            return names;
        };
        using Files = std::vector<std::pair<std::string, std::string>>;
        const Files v1{ { "project.json", "{ \"v\": 1 }\n" }, { "screens/a.json", "{ \"a\": 1 }\n" }, { "screens/b.json", "{ \"b\": 1 }\n" } };
        const Files v2{ { "project.json", "{ \"v\": 2 }\n" }, { "screens/a.json", "{ \"a\": 2 }\n" }, { "screens/b.json", "{ \"b\": 1 }\n" }, { "screens/sub/c.json", "{ \"c\": 2 }\n" } };
        auto is = [&](const Files& v) { for(const auto& [rel, t] : v) if(text(rel.c_str()) != t) return false; return true; };

        // one file
        check(write_text(dir / "one.txt", "first") && text("one.txt") == "first", "write_text makes a file");
        check(write_text(dir / "one.txt", "second, longer") && text("one.txt") == "second, longer", "write_text replaces a file");
        check(write_text(dir / "one.txt", "") && text("one.txt").empty() && ok, "write_text: an empty text is an empty file");
        check(leftovers().empty(), "write_text leaves no temporary file: " + leftovers());
        fs::remove(dir / "one.txt", ec);

        // a Save
        int n = -1;
        check(save_files(dir, v1, &n).empty() && n == 3 && is(v1), "a first Save writes every file");
        check(leftovers().empty(), "nothing is left beside the files: " + leftovers());
        const auto t_b = fs::last_write_time(dir / "screens" / "b.json", ec);
        check(save_files(dir, v1, &n).empty() && n == 0, "a Save of the same content writes nothing");
        check(save_files(dir, v2, &n).empty() && n == 3 && is(v2), "a Save writes the files that changed (a new folder is made)");
        check(fs::last_write_time(dir / "screens" / "b.json", ec) == t_b, "a file whose content is the same is not touched");
        check(leftovers().empty(), "nothing is left beside the files: " + leftovers());
        fs::remove_all(dir / "screens" / "sub", ec);
        check(save_files(dir, v1, &n).empty() && is(v1), "back to the first version");

        // a kill while the new files are being written: the set is the old one
        check(save_files(dir, v2, &n, 1) == "stopped" && is(v1), "stopped before the note: every file is still the old one, whole");
        check(!leftovers().empty(), "(the new files lie beside the old ones)");
        check(finish_interrupted_save(dir) == "discarded" && is(v1) && leftovers().empty(), "the next designer drops them: the old set, nothing left: " + leftovers());
        check(!fs::exists(dir / "screens" / "sub" / "c.json", ec), "a file of the stopped Save did not appear");
        check(finish_interrupted_save(dir).empty(), "nothing to do the second time");

        // a kill after everything was written, before / while the files take their places: the set becomes the new one
        check(save_files(dir, v2, &n, 2) == "stopped" && is(v1), "stopped after the note: the files are still the old ones");
        check(finish_interrupted_save(dir) == "completed" && is(v2) && leftovers().empty(), "the next designer completes the Save: the new set: " + leftovers());
        check(save_files(dir, v1, &n).empty() && is(v1), "back to the first version");
        fs::remove_all(dir / "screens" / "sub", ec);
        check(save_files(dir, v2, &n, 3) == "stopped" && !is(v1) && !is(v2), "stopped after the first file took its place: half of each");
        check(text("project.json") == v1[0].second, "project.json is the last to change");
        check(finish_interrupted_save(dir) == "completed" && is(v2) && leftovers().empty(), "completed: the new set");
        // ... and a Save that finds it completes it first, then writes its own
        check(save_files(dir, v1, &n).empty(), "back to the first version");
        fs::remove_all(dir / "screens" / "sub", ec);
        check(save_files(dir, v2, &n, 3) == "stopped", "stopped again");
        const Files v3{ { "project.json", "{ \"v\": 3 }\n" } };
        check(save_files(dir, v3, &n).empty() && text("project.json") == v3[0].second && text("screens/a.json") == v2[1].second && text("screens/sub/c.json") == v2[3].second && leftovers().empty(),
              "a Save after a stopped one: the stopped one is completed, then this one");
        // a project file's working folder: dropped in any case (the file is unpacked over it)
        check(save_files(dir, v1, &n, 2) == "stopped" && finish_interrupted_save(dir, false) == "discarded" && text("project.json") == v3[0].second && leftovers().empty(), "not completed when asked to drop");
        // a note that is damaged completes nothing
        check(save_files(dir, v1, &n, 2) == "stopped" && write_text(dir / ".hmlsave", "{ cut"), "a damaged note");
        check(finish_interrupted_save(dir) == "discarded" && text("project.json") == v3[0].second && leftovers().empty(), "a damaged note: the files stay as they are");
        // a note that names a file outside the folder does not move anything there
        check(write_text(dir / ".hmlsave", "{\"files\":[\"../outside.json\"]}") && write_text(fs::path(ustr(dir) + "/../outside.json.hmlsave"), "x"), "a note that points outside");
        finish_interrupted_save(dir);
        check(!fs::exists(dir.parent_path() / "outside.json", ec), "no file outside the project's folder is replaced");
        fs::remove(dir.parent_path() / "outside.json.hmlsave", ec);

        // a file that cannot be written: nothing is changed, the message names it
        check(save_files(dir, v1, &n).empty() && is(v1), "the first version again");
        fs::permissions(dir / "screens" / "a.json", fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove, ec);
        std::string e = save_files(dir, v2, &n);
        check(e.find("a.json") != std::string::npos && e.find("nothing was changed") != std::string::npos && is(v1) && leftovers().empty(), "a read-only file: nothing is written: " + e);
        fs::permissions(dir / "screens" / "a.json", fs::perms::owner_write, fs::perm_options::add, ec);
        e = save_files(dir, Files{ { "project.json", "{ \"v\": 9 }\n" }, { "project.json/x.json", "x" } }, &n);
        check(!e.empty() && text("project.json") == v1[0].second && leftovers().empty(), "a file that cannot be made: nothing is written: " + e);

        // the form of the file stays: its mark at the start, its line ends
        check(keep_form("{\r\n  \"a\": 1\r\n}\r\n", "{\n  \"b\": 2\n}\n") == "{\r\n  \"b\": 2\r\n}\r\n", "CR LF line ends are kept");
        check(keep_form("\xEF\xBB\xBF{\n}\n", "{\n  \"b\": 2\n}\n") == "\xEF\xBB\xBF{\n  \"b\": 2\n}\n", "the UTF-8 mark is kept");
        check(keep_form("{\n}\n", "{\n  \"b\": 2\n}\n") == "{\n  \"b\": 2\n}\n" && keep_form("", "x\n") == "x\n" && keep_form("one line", "x\n") == "x\n", "a plain file stays plain");
        check(write_text(dir / "project.json", "\xEF\xBB\xBF{\r\n  \"v\": 1\r\n}\r\n"), "a project.json with the mark and CR LF");
        check(save_files(dir, Files{ { "project.json", "{\n  \"v\": 1\n}\n" } }, &n).empty() && n == 0, "the same content in that form: nothing to write");
        check(save_files(dir, Files{ { "project.json", "{\n  \"v\": 2\n}\n" } }, &n).empty() && n == 1 && text("project.json") == "\xEF\xBB\xBF{\r\n  \"v\": 2\r\n}\r\n", "saved in the form the file had");

        // ---- a Save that is half done: one file of several is held by another program (review 5, D-U2). The host
        // says so ("half"), so that the designer does not take the files it wrote itself for a change from outside;
        // and the Save after it writes what it is given - the project as it is then - not what the note was about.
#ifdef _WIN32
        {
            const Files a{ { "project.json", "{\n  \"v\": 10\n}\n" }, { "screens/a.json", "{\n  \"a\": 10\n}\n" } };
            const Files b{ { "project.json", "{\n  \"v\": 11\n}\n" }, { "screens/a.json", "{\n  \"a\": 11\n}\n" } };
            const Files c{ { "project.json", "{\n  \"v\": 12\n}\n" }, { "screens/a.json", "{\n  \"a\": 12\n}\n" } };
            bool half = true;
            fs::remove(dir / "project.json", ec);                // (the one above has a mark and CR LF, which a Save keeps)
            check(save_files(dir, a, &n, 0, &half).empty() && !half, "a Save that works is not half done");
            // (as an editor or a scanner holds a file: it may be read and written, not replaced)
            HANDLE held = CreateFileW((dir / "screens" / "a.json").wstring().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            check(held != INVALID_HANDLE_VALUE, "the screen file is held by another program");
            const std::string said = save_files(dir, b, &n, 0, &half);
            check(!said.empty() && half && fs::exists(dir / ".hmlsave"), "one file is held: the Save says that it is half done, and its note stays: " + said);
            check(text("project.json") == b[0].second && text("screens/a.json") == a[1].second, "project.json is the new one, the screen the old one");
            check(!save_files(dir, c, &n, 0, &half).empty() && half && text("screens/a.json") == a[1].second, "still held: still half done");
            CloseHandle(held);
            const std::string then = save_files(dir, c, &n, 0, &half);
            check(then.empty() && !half && text("project.json") == c[0].second && text("screens/a.json") == c[1].second && leftovers().empty(),
                  "the file is free again: the Save writes the project as it is now: " + then + " " + leftovers());
            // one file alone that cannot be replaced: nothing is half done (nothing else was changed)
            held = CreateFileW((dir / "project.json").wstring().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            check(!save_files(dir, Files{ { "project.json", "{\n  \"v\": 13\n}\n" } }, &n, 0, &half).empty() && !half && text("project.json") == c[0].second && leftovers().empty(), "one file alone: not written, not half done");
            CloseHandle(held);
        }
#endif
        fs::remove_all(dir, ec);
    }

    // ---- the names of the copies of unsaved work (review 5, D-U10): what the page gives as a name is joined to the
    // folder of the copies - a name of a copy and nothing else
    for(const char* good : { "0123456789abcdef.json", "ffffffffffffffff.later.json" })
        check(copy_id_ok(good), std::string("a copy: ") + good);
    for(const char* bad : { "", "x.json", "0123456789abcdef", "0123456789ABCDEF.json", "0123456789abcdef.json.x", "0123456789abcdef.txt", "../../settings.json", "..\\settings.json",
                            "0123456789abcde/.json", "0123456789abcdef.later.json/..", "0123456789abcdef/../../x.json", "0123456789abcdeg.json" })
        check(!copy_id_ok(bad), std::string("no copy: ") + bad);
#ifdef _WIN32
    check(too_long(fs::path(std::wstring(L"C:\\") + std::wstring(300, L'a'))).find("too long") != std::string::npos && too_long("C:\\short\\project.json").empty(), "a path Windows does not take is said to be too long");
#endif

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
