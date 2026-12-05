// HML Designer host: a native window with the OS web view (WebView2 on Windows, WebKitGTK on
// Linux) showing renderer/index.html, plus the few native services the page needs:
// file dialogs, reading / writing the project files, running hml_runtime for previews,
// deploying a project to a target over SSH.
//
// Every page -> host call is a function bound as window.hml_*(...) returning a Promise.
// Arguments arrive as a JSON array, results are JSON objects.
//
// This file: start-up - the command line (deploying or sending a key without the window), finding
// the page and what ships with the designer, making the window. The rest of the host is in the
// files listed in host.hpp.
#include "host.hpp"

using namespace designer_host;

namespace {

int app_main(const std::vector<std::string>& args)
{
    Host h;
    h.exe = exe_dir();
    bool debug = false;
    std::string renderer_override, deploy_project;
    bool deploy_check = false;
    std::string send_key_host;
    int send_key_port = 4855;
    json deploy_opts = json::object();
    for(size_t i = 1; i < args.size(); i++) {
        auto opt = [&](const char* flag, const char* key) {
            if(args[i] != flag || i + 1 >= args.size()) return false;
            deploy_opts[key] = args[++i];
            return true;
        };
        if(args[i] == "--debug") debug = true;
        else if(args[i] == "--deploy" && i + 1 < args.size()) deploy_project = ustr(fs::absolute(upath(args[++i])));
        else if(opt("--host", "host") || opt("--user", "user") || opt("--port", "port") || opt("--key", "key") ||
                opt("--remote-dir", "remoteDir") || opt("--runtime", "runtime")) {}
        else if(args[i] == "--no-restart") deploy_opts["restart"] = false;
        else if(args[i] == "--data-dir" && i + 1 < args.size()) h.data_dir_arg = fs::absolute(upath(args[++i]));
        else if(args[i] == "--direct") deploy_opts["method"] = "direct";
        else if(args[i] == "--direct-port" && i + 1 < args.size()) deploy_opts["directPort"] = std::atoi(args[++i].c_str());
        else if(args[i] == "--trust" && i + 1 < args.size()) deploy_opts["trust"] = args[++i];
        else if(args[i] == "--clear-local") deploy_opts["clearLocal"] = true;
        else if(args[i] == "--no-activate") deploy_opts["activate"] = false;
        else if(args[i] == "--check") deploy_check = true;
        else if(args[i] == "--send-key" && i + 1 < args.size()) send_key_host = args[++i];
        else if(args[i] == "--key-port" && i + 1 < args.size()) send_key_port = std::atoi(args[++i].c_str());
        else if(args[i] == "--renderer" && i + 1 < args.size()) renderer_override = args[++i];
        else if(!args[i].empty() && args[i][0] != '-') h.argv_project = ustr(fs::absolute(upath(args[i])));
    }
#ifdef _DEBUG
    debug = true;
#endif

    // hml_designer --send-key <host> [--key <private key>] [--key-port <n>]: offer the public key
    // to a target whose screen is in key management mode (System > Keys) and wait for the answer.
    if(!send_key_host.empty()) {
        json info = h.key_info(deploy_opts);
        if(!info.value("ok", false)) { std::fprintf(stdout, "error: %s\n", info.value("error", std::string()).c_str()); return 1; }
        if(info.value("created", false)) std::fprintf(stdout, "created a new key: %s\n", info.value("key", std::string()).c_str());
        std::fprintf(stdout, "sending %s to %s port %d\naccept it on the target's screen if the fingerprint there is the same\n",
                     info.value("fingerprint", std::string()).c_str(), send_key_host.c_str(), send_key_port);
        std::fflush(stdout);
        json r = h.key_send(json{ { "host", send_key_host }, { "keyPort", send_key_port }, { "pub", info["pub"] }, { "fingerprint", info["fingerprint"] } });
        std::fprintf(stdout, "%s\n", r.value("ok", false) ? r.value("result", std::string()).c_str() : ("error: " + r.value("error", std::string())).c_str());
        std::fflush(stdout);
        return r.value("ok", false) ? 0 : 1;
    }

    // hml_designer --deploy <project.json> [--host <h> --user <u> --port <n> --key <file>
    //   --remote-dir <dir> --runtime <file> --no-restart --no-activate --clear-local]: deploy without opening
    //   the window. With --check nothing is sent: the state of the target is printed.
    // Options left out come from what the Deploy dialog last used for this project.
    if(!deploy_project.empty()) {
        h.settings_path = config_dir() / "settings.json";
        h.load_settings();
        json o = json::object();
        if(h.settings.contains("deploy") && h.settings["deploy"].is_object()) {
            const json& all = h.settings["deploy"];
            for(auto& [k, v] : all.items()) if(v.is_object() && ustr(upath(k)) == deploy_project) o = v;   // ("*" = last used: not a default here)
            if(!(o.contains("sendRuntime") && o["sendRuntime"].is_boolean() && o["sendRuntime"].get<bool>())) o.erase("runtime");
        }
        for(auto& [k, v] : deploy_opts.items()) o[k] = v;
        o["project"] = deploy_project;
        if(hml::is_project_archive(deploy_project)) {              // a project file: deploy its unpacked copy under the file's name
            fs::path work = hml::archive_work_dir(upath(deploy_project));
            std::string e;
            if(!hml::unpack_project(upath(deploy_project), work, &e)) { std::fprintf(stdout, "error: %s\n", e.c_str()); return 1; }
            o["project"] = ustr(work / "project.json");
            o["name"] = target_name(upath(deploy_project));
        }
        if(!deploy_opts.contains("clearLocal")) o.erase("clearLocal");     // never from a remembered tick
        // --direct: to the runtime itself, no SSH (--direct-port <n>, --data-dir <folder> for this
        // designer's keys). A device seen for the first time is only named: run again with
        // --trust <its fingerprint> once it is the same as on the device's screen (System > Deploy).
        if(o.value("method", std::string()) == "direct") {
            json i = h.direct_info(o);
            if(!i.value("ok", false)) { std::fprintf(stdout, "error: %s\n", i.value("error", std::string()).c_str()); return 1; }
            std::fprintf(stdout, "this designer: %s\nthe device:    %s\n", i.value("mine", std::string()).c_str(), i.value("device", std::string()).c_str());
            const std::string trust = o.value("trust", std::string());
            if(!trust.empty() && trust != i.value("device", std::string())) { std::fprintf(stdout, "error: --trust does not match the device\n"); return 1; }
            if(i.value("changed", false) && trust.empty()) {
                std::fprintf(stdout, "error: this is not the device that was confirmed before at this address (reinstalled, or another device).\n"
                                     "Compare the fingerprint with the device's screen (System > Deploy) and run again with --trust <fingerprint>\n");
                return 1;
            }
            if(!i.value("known", false) && trust.empty()) {
                std::fprintf(stdout, "the device is not known yet. Compare its fingerprint with the device's screen (System > Deploy)\n"
                                     "and run again with --trust <fingerprint>\n");
                return 1;
            }
            std::fprintf(stdout, "%s\n", i.value("known", false) ? "the device is the one that was confirmed before" : "the device is confirmed with --trust");
            std::fflush(stdout);
            if(deploy_check) return 0;
            json r = h.direct_deploy(o);
            std::string text = r.value("log", std::string());
            if(!r.value("ok", false)) text += "error: " + r.value("error", std::string("failed")) + "\n";
            std::fputs(text.c_str(), stdout);
            std::fflush(stdout);
            return r.value("ok", false) ? 0 : 1;
        }
        if(deploy_check) {                                                 // --check: look only, print the result as JSON
            json c = h.check(o);
            std::fputs((c.dump(2, ' ', false, json::error_handler_t::replace) + "\n").c_str(), stdout);
            std::fflush(stdout);
            return c.value("ok", false) ? 0 : 1;
        }
        json r = h.deploy(o);
        std::string text = r.value("log", std::string());
        if(!r.value("ok", false)) text += "error: " + r.value("error", std::string("failed")) + "\n";
        std::fputs(text.c_str(), stdout);
        std::fflush(stdout);
        return r.value("ok", false) ? 0 : 1;
    }

    std::error_code ec;
    std::vector<fs::path> candidates;
    if(!renderer_override.empty()) candidates.push_back(upath(renderer_override));
    candidates.push_back(h.exe / "designer");
#ifdef HML_DESIGNER_RENDERER_DIR
    candidates.push_back(upath(HML_DESIGNER_RENDERER_DIR));
#endif
    for(const auto& c : candidates) if(fs::exists(c / "index.html", ec)) { h.renderer = fs::absolute(c); break; }
    {
        std::vector<fs::path> skills{ exe_dir() / "skills" / "hml-screens" };
#ifdef HML_DESIGNER_SKILL_DIR
        skills.push_back(upath(HML_DESIGNER_SKILL_DIR));
#endif
        for(const auto& c : skills) if(fs::exists(c / "SKILL.md", ec)) { h.skill = fs::absolute(c); break; }
        std::vector<fs::path> font_dirs{ exe_dir() / "fonts" };
#ifdef HML_DESIGNER_FONTS_DIR
        font_dirs.push_back(upath(HML_DESIGNER_FONTS_DIR));
#endif
        for(const auto& c : font_dirs) if(fs::exists(c / "NotoSansJP-subset.otf", ec)) { h.fonts = fs::absolute(c); break; }
        h.font_dirs_europe = { exe_dir() / "fonts" };
#ifdef HML_DESIGNER_EUROPE_FONTS_DIR
        h.font_dirs_europe.push_back(upath(HML_DESIGNER_EUROPE_FONTS_DIR));
#endif
        std::vector<fs::path> icon_dirs{ exe_dir() / "icons" };
#ifdef HML_DESIGNER_ICONS_DIR
        icon_dirs.push_back(upath(HML_DESIGNER_ICONS_DIR));
#endif
        for(const auto& c : icon_dirs) if(fs::exists(c / "icons.txt", ec)) { h.icons = fs::absolute(c); break; }
    }
    if(h.renderer.empty()) {
        std::fprintf(stderr, "hml_designer: renderer/index.html not found (looked next to the executable in designer/)\n");
#ifdef _WIN32
        MessageBoxW(nullptr, L"designer/index.html not found next to hml_designer.exe", L"Tsukuraku Designer", MB_ICONERROR);
#endif
        return 1;
    }
    h.settings_path = config_dir() / "settings.json";
    h.load_settings();
    h.find_runtime();
#ifdef _WIN32
    // keep the WebView2 cache out of the program directory
    SetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", (config_dir() / "webview2").wstring().c_str());
#endif

    // The web view (WebView2 on Windows) is what shows the window. When it cannot be made - no runtime on this PC, or
    // it does not answer - the designer says so and what to do, and ends with 1 (it ended without a word, or stayed
    // for ever with a window nobody could see: review 5, D-U9).
    const bool japanese = ui_japanese(h.settings);
#ifdef _WIN32
    HHOOK offscreen = SetWindowsHookExW(WH_CBT, &offscreen_window, nullptr, GetCurrentThreadId());
    start_watchdog(japanese);
#endif
    std::unique_ptr<webview::webview> view;
    try {
        view = std::make_unique<webview::webview>(debug, nullptr);
    } catch(const std::exception& e) {
#ifdef _WIN32
        stop_watchdog();
        if(offscreen) UnhookWindowsHookEx(offscreen);
#endif
        return no_web_view(japanese, e.what());
    }
    webview::webview& w = *view;
#ifdef _WIN32
    stop_watchdog();
    if(offscreen) UnhookWindowsHookEx(offscreen);
#endif
    h.w = &w;
    w.set_title("Tsukuraku Designer");
    w.set_size(1400, 860, WEBVIEW_HINT_NONE);
    h.bind_all();
#ifdef _WIN32
    if(HWND hwnd = static_cast<HWND>(h.window())) {
        show_maximized(hwnd);
        g_close_w = &w;
        g_close_japanese = japanese;
        g_prev_proc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&close_guard_proc)));
    }
#endif
    h.page = file_url(h.renderer / "index.html");
    lock_page(w, h.page);
    w.navigate(h.page);
    w.run();
    return 0;
}

} // namespace

#ifdef _WIN32
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::string> args;
    for(int i = 0; i < argc; i++) args.push_back(narrow(argv[i]));
    LocalFree(argv);
    return app_main(args);
}
#else
int main(int argc, char** argv)
{
    std::vector<std::string> args(argv, argv + argc);
    return app_main(args);
}
#endif
