// HML Designer host: the JS bridge. Every page -> host call is a function bound as
// window.hml_*(...) returning a Promise (Host::bind_all). Arguments arrive as a JSON array,
// results are JSON objects. The calls that take long run on a worker thread (*_async) and
// resolve the promise on the UI thread.
#include "host.hpp"

namespace designer_host {

void Host::check_async(const std::string& id, const json& opts)
{
    std::thread([this, id, opts] {
        std::string dump = check(opts).dump(-1, ' ', false, json::error_handler_t::replace);
        w->dispatch([this, id, dump] { w->resolve(id, 0, dump); });
    }).detach();
}

void Host::compare_async(const std::string& id, const json& opts)
{
    std::thread([this, id, opts] {
        std::string dump = compare_render(opts).dump(-1, ' ', false, json::error_handler_t::replace);
        w->dispatch([this, id, dump] { w->resolve(id, 0, dump); });
    }).detach();
}

void Host::capabilities_async(const std::string& id, const std::string& project)
{
    std::thread([this, id, project] {
        std::string dump = capabilities(project).dump(-1, ' ', false, json::error_handler_t::replace);
        w->dispatch([this, id, dump] { w->resolve(id, 0, dump); });
    }).detach();
}

void Host::usability_async(const std::string& id, const std::string& project)
{
    const unsigned gen = ++usability_gen;
    std::thread([this, id, project, gen] {
        std::string dump = usability(project, gen).dump(-1, ' ', false, json::error_handler_t::replace);
        w->dispatch([this, id, dump] { w->resolve(id, 0, dump); });
    }).detach();
}

void Host::direct_async(const std::string& id, const json& opts, bool info_only)
{
    std::thread([this, id, opts, info_only] {
        std::string dump = (info_only ? direct_info(opts) : direct_deploy(opts)).dump(-1, ' ', false, json::error_handler_t::replace);
        w->dispatch([this, id, dump] { w->resolve(id, 0, dump); });
    }).detach();
}

void Host::deploy_async(const std::string& id, const json& opts)
{
    std::thread([this, id, opts] {
        std::string dump = deploy(opts).dump(-1, ' ', false, json::error_handler_t::replace);
        w->dispatch([this, id, dump] { w->resolve(id, 0, dump); });
    }).detach();
}

void Host::bind_all()
{
    auto args_of = [](const std::string& req) { json a = json::parse(req, nullptr, false); return a.is_array() ? a : json::array(); };
    auto str = [](const json& a, size_t i) { return (i < a.size() && a[i].is_string()) ? a[i].get<std::string>() : std::string(); };

    // Every function is bound through this: it works for the designer's own page only. A document that got into
    // the window some other way (see lock_page in window.cpp: none should) is given the functions by the web view
    // like any page, and gets a refusal from each of them.
    struct Guarded {
        Host* h;
        static std::string refusal() { return err("refused: this is not the designer's page").dump(-1, ' ', false, json::error_handler_t::replace); }
        void bind(const std::string& name, std::function<std::string(const std::string&)> fn) const
        {
            Host* host = h;
            host->w->bind(name, [host, fn](const std::string& req) -> std::string {
                if(!host->page_is_ours()) return refusal();
                return fn(req);
            });
        }
        void bind(const std::string& name, std::function<void(const std::string&, const std::string&, void*)> fn, void* arg) const
        {
            Host* host = h;
            host->w->bind(name, [host, fn](const std::string& id, const std::string& req, void* a) {
                if(!host->page_is_ours()) { host->w->resolve(id, 0, refusal()); return; }
                fn(id, req, a);
            }, arg);
        }
    };
    const Guarded g{ this };

    g.bind("hml_info", [this, args_of](const std::string&) { return info().dump(-1, ' ', false, json::error_handler_t::replace); });
    // the close button (see close_guard_proc): the page is alive / the page says close
    g.bind("hml_closeAck", [this](const std::string&) {
#ifdef _WIN32
        g_close_waiting = false;
        if(HWND hwnd = static_cast<HWND>(window())) KillTimer(hwnd, kCloseTimer);
#endif
        return std::string("{\"ok\":true}");
    });
    g.bind("hml_quit", [this](const std::string&) {
#ifdef _WIN32
        g_close_allowed = true;
        if(HWND hwnd = static_cast<HWND>(window())) PostMessageW(hwnd, WM_CLOSE, 0, 0);
#else
        w->terminate();
#endif
        return std::string("{\"ok\":true}");
    });
    g.bind("hml_readProject", [this, args_of, str](const std::string& req) {
        json a = args_of(req);
        return read_project(str(a, 0), a.size() > 1 && a[1].is_boolean() && a[1].get<bool>()).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_projectStamp", [this, args_of, str](const std::string& req) {
        json a = args_of(req);
        return project_stamp(str(a, 0), a.size() > 1 ? a[1] : json::array()).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_openFolder", [this, args_of, str](const std::string& req) { return open_folder(str(args_of(req), 0)).dump(-1, ' ', false, json::error_handler_t::replace); });
    g.bind("hml_addFont", [this, args_of, str](const std::string& req) { return add_font(str(args_of(req), 0), str(args_of(req), 1)).dump(-1, ' ', false, json::error_handler_t::replace); });
    g.bind("hml_addIcons", [this, args_of, str](const std::string& req) { return add_icons(str(args_of(req), 0)).dump(-1, ' ', false, json::error_handler_t::replace); });
    g.bind("hml_installSkill", [this](const std::string&) { return install_skill().dump(-1, ' ', false, json::error_handler_t::replace); });
    g.bind("hml_writeFiles", [this, args_of, str](const std::string& req) {
        json a = args_of(req);
        return write_files(str(a, 0), a.size() > 1 && a[1].is_array() ? a[1] : json::array()).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_recovery", [this, args_of, str](const std::string& req) {
        json a = args_of(req);
        return recovery(str(a, 0), str(a, 1), str(a, 2)).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_projectLock", [this, args_of, str](const std::string& req) { return project_lock(str(args_of(req), 0)).dump(-1, ' ', false, json::error_handler_t::replace); });
    g.bind("hml_openDialog", [this, args_of, str](const std::string& req) {
        json a = args_of(req);
        std::string kind = str(a, 0), dir = str(a, 1), p;
        // the title in the designer's language (the page translates it: a Japanese designer showed "Open a project")
        const std::string given = str(a, 2);
        auto title = [&](const char* english) { return given.empty() ? std::string(english) : given; };
        if(kind == "runtime") p = open_file_dialog(window(), title("Locate hml_runtime"), "Executables", "*.exe", dir);
        else if(kind == "key") {                          // SSH private key: start in ~/.ssh
            if(dir.empty()) {
#ifdef _WIN32
                const char* home = std::getenv("USERPROFILE");
#else
                const char* home = std::getenv("HOME");
#endif
                if(home) dir = ustr(upath(home) / ".ssh");
            }
            p = open_file_dialog(window(), title("Choose the SSH private key"), "All files", "*", dir);
        }
        else if(kind == "targetRuntime") p = open_file_dialog(window(), title("Choose the hml_runtime built for the target (Linux)"), "All files", "*", dir);
        else p = open_file_dialog(window(), title("Open a project"), "Tsukuraku project (*.hmlproj, project.json)", "*.hmlproj;*.json", dir);
        if(kind == "runtime" && !p.empty()) { settings["runtime"] = p; save_settings(); find_runtime(); }
        return json(p).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_saveDialog", [this, args_of, str](const std::string& req) {
        json a = args_of(req);
        return json(save_file_dialog(window(), str(a, 2).empty() ? std::string("Save the project") : str(a, 2), str(a, 0).empty() ? "project.hmlproj" : str(a, 0), str(a, 1))).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_pickImage", [this, args_of, str](const std::string& req) { return pick_image(str(args_of(req), 0)).dump(-1, ' ', false, json::error_handler_t::replace); });
    g.bind("hml_launch", [this, args_of, str](const std::string& req) { return launch(str(args_of(req), 0)).dump(-1, ' ', false, json::error_handler_t::replace); });
    g.bind("hml_runLog", [this, args_of](const std::string& req) {
        json a = args_of(req);
        const size_t from = (a.size() > 0 && a[0].is_number()) ? static_cast<size_t>(std::max(0.0, a[0].get<double>())) : 0;
        return run_log(from).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_runStop", [this](const std::string&) { return run_stop().dump(-1, ' ', false, json::error_handler_t::replace); });
    g.bind("hml_setTitle", [this, args_of, str](const std::string& req) { w->set_title(str(args_of(req), 0)); return std::string("true"); });
    g.bind("hml_settings", [this, args_of](const std::string& req) {
        json a = args_of(req);
        if(a.size() > 0 && a[0].is_object()) { for(auto& [k, v] : a[0].items()) settings[k] = v; save_settings(); }
        return settings.dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_deploy", [this, args_of](const std::string& id, const std::string& req, void*) {
        json a = args_of(req);
        deploy_async(id, a.size() > 0 && a[0].is_object() ? a[0] : json::object());
    }, nullptr);
    g.bind("hml_capabilities", [this, args_of, str](const std::string& id, const std::string& req, void*) {
        capabilities_async(id, str(args_of(req), 0));
    }, nullptr);
    g.bind("hml_usability", [this, args_of, str](const std::string& id, const std::string& req, void*) {
        usability_async(id, str(args_of(req), 0));
    }, nullptr);
    g.bind("hml_directInfo", [this, args_of](const std::string& id, const std::string& req, void*) {
        json a = args_of(req);
        direct_async(id, a.size() > 0 && a[0].is_object() ? a[0] : json::object(), true);
    }, nullptr);
    g.bind("hml_directDeploy", [this, args_of](const std::string& id, const std::string& req, void*) {
        json a = args_of(req);
        direct_async(id, a.size() > 0 && a[0].is_object() ? a[0] : json::object(), false);
    }, nullptr);
    g.bind("hml_keyInfo", [this, args_of](const std::string& id, const std::string& req, void*) {
        json a = args_of(req);
        json opts = a.size() > 0 && a[0].is_object() ? a[0] : json::object();
        std::thread([this, id, opts] {
            std::string dump = key_info(opts).dump(-1, ' ', false, json::error_handler_t::replace);
            w->dispatch([this, id, dump] { w->resolve(id, 0, dump); });
        }).detach();
    }, nullptr);
    g.bind("hml_keySend", [this, args_of](const std::string& id, const std::string& req, void*) {
        json a = args_of(req);
        json opts = a.size() > 0 && a[0].is_object() ? a[0] : json::object();
        std::thread([this, id, opts] {
            std::string dump = key_send(opts).dump(-1, ' ', false, json::error_handler_t::replace);
            w->dispatch([this, id, dump] { w->resolve(id, 0, dump); });
        }).detach();
    }, nullptr);
    g.bind("hml_archiveDir", [this, args_of, str](const std::string& req) {
        json a = args_of(req);
        return archive_dir(str(a, 0), a.size() > 1 && a[1].is_boolean() && a[1].get<bool>()).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_packProject", [this, args_of, str](const std::string& req) {
        json a = args_of(req);
        return pack_project(str(a, 0), str(a, 1)).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_copyProjectFiles", [this, args_of, str](const std::string& req) {
        json a = args_of(req);
        return copy_project_files(str(a, 0), str(a, 1)).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_folderInfo", [this, args_of, str](const std::string& req) {
        // what else is in the folder a project is about to be saved into
        json a = args_of(req);
        std::vector<std::string> other = foreign_entries(upath(str(a, 0)));
        json names = json::array();
        for(size_t i = 0; i < other.size() && i < 5; i++) names.push_back(other[i]);
        return json{ { "ok", true }, { "others", other.size() }, { "names", names } }.dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_serialPorts", [this, args_of](const std::string& id, const std::string& req, void*) {
        json a = args_of(req);
        json opts = a.size() > 0 && a[0].is_object() ? a[0] : json::object();
        std::thread([this, id, opts] {
            std::string dump = serial_ports(opts).dump(-1, ' ', false, json::error_handler_t::replace);
            w->dispatch([this, id, dump] { w->resolve(id, 0, dump); });
        }).detach();
    }, nullptr);
    g.bind("hml_localSettings", [this, args_of, str](const std::string& req) {
        json a = args_of(req);
        return local_settings(str(a, 0), a.size() > 1 && a[1].is_object() ? &a[1] : nullptr).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_deployCheck", [this, args_of](const std::string& id, const std::string& req, void*) {
        json a = args_of(req);
        check_async(id, a.size() > 0 && a[0].is_object() ? a[0] : json::object());
    }, nullptr);
    g.bind("hml_compare", [this, args_of](const std::string& id, const std::string& req, void*) {
        json a = args_of(req);
        compare_async(id, a.size() > 0 && a[0].is_object() ? a[0] : json::object());
    }, nullptr);
    g.bind("hml_saveRecord", [this, args_of, str](const std::string& req) {
        json a = args_of(req);
        return save_record(str(a, 0), str(a, 1)).dump(-1, ' ', false, json::error_handler_t::replace);
    });
    g.bind("hml_preview", [this, args_of, str](const std::string& id, const std::string& req, void*) {
        json a = args_of(req);
        std::vector<std::string> sets;                        // ["tag=value", ...]: the values tried in the designer
        if(a.size() > 2 && a[2].is_array()) for(const json& s : a[2]) if(s.is_string()) sets.push_back(s.get<std::string>());
        preview_async(id, str(a, 0), str(a, 1), sets);
    }, nullptr);
}

} // namespace designer_host
