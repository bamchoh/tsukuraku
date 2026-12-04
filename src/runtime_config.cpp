#include "runtime_config.hpp"
#include "active_project.hpp"
#include "jsonutil.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#ifndef _WIN32
#  include <unistd.h>
#endif

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace hml {

RuntimeConfig parse_runtime_config(const std::string& text, const std::string& dir)
{
    RuntimeConfig c;
    json j;
    if(const std::string deep = json_depth_problem(text, kMaxPeerJsonDepth); !deep.empty()) { c.problems.push_back("not JSON: " + deep); return c; }
    try { j = json::parse(text, nullptr, true, true); }                 // (comments allowed)
    catch(const json::exception& e) { c.problems.push_back(std::string("not JSON: ") + e.what()); return c; }
    if(!j.is_object()) { c.problems.push_back("not a JSON object { ... }"); return c; }
    for(auto it = j.begin(); it != j.end(); ++it) {
        const std::string& k = it.key();
        const json& v = it.value();
        if(k == "project") {
            if(!v.is_string() || v.get<std::string>().empty()) { c.problems.push_back("\"project\" is the path of a project.json"); continue; }
            fs::path p = fs::u8path(v.get<std::string>());
            if(p.is_relative() && !dir.empty()) p = fs::u8path(dir) / p;
            c.project = p.lexically_normal().u8string();
        }
        else if(k == "env") {
            if(!v.is_object()) { c.problems.push_back("\"env\" is an object { \"NAME\": \"value\" }"); continue; }
            for(auto e = v.begin(); e != v.end(); ++e) {
                const json& ev = e.value();
                if(e.key().empty() || e.key().find('=') != std::string::npos) { c.problems.push_back("env: \"" + e.key() + "\" is not a name"); continue; }
                if(ev.is_string()) c.env.emplace_back(e.key(), ev.get<std::string>());
                else if(ev.is_number() || ev.is_boolean()) c.env.emplace_back(e.key(), ev.is_boolean() ? (ev.get<bool>() ? "1" : "0") : ev.dump());
                else c.problems.push_back("env: \"" + e.key() + "\" is a text, a number or true / false");
            }
        }
        else if(k == "args") {
            if(!v.is_array()) { c.problems.push_back("\"args\" is a list [ \"--stats\", \"10\" ]"); continue; }
            for(const json& a : v) {
                if(a.is_string()) c.args.push_back(a.get<std::string>());
                else if(a.is_number()) c.args.push_back(a.dump());
                else c.problems.push_back("args: " + a.dump() + " is not a text");
            }
        }
        else c.problems.push_back("unknown key \"" + k + "\" (project, env, args)");
    }
    return c;
}

RuntimeConfig load_runtime_config(const std::string& exe_dir)
{
    std::vector<fs::path> where;
    if(const char* e = std::getenv("HML_CONFIG"); e && *e) where.push_back(fs::u8path(e));
    else {
        if(!exe_dir.empty()) where.push_back(fs::u8path(exe_dir) / "hml_runtime.json");
        where.push_back(fs::current_path() / "hml_runtime.json");
    }
    for(const fs::path& p : where) {
        std::error_code ec;
        if(!fs::is_regular_file(p, ec)) {
            if(std::getenv("HML_CONFIG")) { RuntimeConfig c; c.path = p.u8string(); c.problems.push_back("HML_CONFIG: no such file"); return c; }
            continue;
        }
        std::ifstream f(p, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        RuntimeConfig c = parse_runtime_config(ss.str(), fs::absolute(p, ec).parent_path().u8string());
        c.path = p.u8string();
        return c;
    }
    return {};
}

std::vector<std::string> apply_runtime_env(const RuntimeConfig& cfg)
{
    std::vector<std::string> kept;
    for(const auto& [name, value] : cfg.env) {
        if(const char* now = std::getenv(name.c_str()); now) { kept.push_back(name); continue; }
#ifdef _WIN32
        _putenv_s(name.c_str(), value.c_str());
#else
        setenv(name.c_str(), value.c_str(), 0);
#endif
    }
    return kept;
}

void set_env(const std::string& name, const std::string& value)
{
#ifdef _WIN32
    _putenv_s(name.c_str(), value.c_str());
#else
    setenv(name.c_str(), value.c_str(), 1);
#endif
}

std::string find_default_project(const std::string& home, std::string* from, std::vector<std::string>* looked)
{
    const fs::path dir = fs::u8path(home);
    std::error_code ec;
    if(looked) looked->push_back((dir / "active_project").u8string() + " (what the designer deployed)");
    const std::string active = resolve_active_project(home, "");
    if(!active.empty()) { if(from) *from = "active_project"; return active; }
    const fs::path projects = dir / "projects";
    if(looked) looked->push_back((projects / "<name>" / "project.json").u8string() + " (one project only)");
    std::vector<fs::path> found;
    if(fs::is_directory(projects, ec))
        for(const auto& e : fs::directory_iterator(projects, ec))
            if(e.is_directory(ec) && fs::is_regular_file(e.path() / "project.json", ec)) found.push_back(e.path() / "project.json");
    if(found.size() == 1) { if(from) *from = "the only project in " + projects.u8string(); return found[0].generic_u8string(); }
    if(found.size() > 1 && looked) looked->back() += ": there are " + std::to_string(found.size()) + " - name one in active_project or hml_runtime.json";
    return "";
}

std::vector<EnvDefault> default_env(const std::string& run_user, const std::string& x11_dir)
{
    std::vector<EnvDefault> out;
#if !defined(_WIN32)
    std::error_code ec;
    if(!std::getenv("XDG_RUNTIME_DIR")) {
        const fs::path d = fs::u8path(run_user) / std::to_string(static_cast<unsigned>(getuid()));
        if(fs::is_directory(d, ec)) out.push_back({ "XDG_RUNTIME_DIR", d.u8string(), "the folder of this user's session" });
    }
    if(!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) {
        const fs::path x0 = fs::u8path(x11_dir) / "X0";
        if(fs::exists(x0, ec)) out.push_back({ "DISPLAY", ":0", "an X server (or XWayland) is running: " + x0.u8string() });
    }
#else
    (void)run_user;
    (void)x11_dir;
#endif
    return out;
}

} // namespace hml
