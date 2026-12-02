#include "runtime_config.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace hml {

RuntimeConfig parse_runtime_config(const std::string& text, const std::string& dir)
{
    RuntimeConfig c;
    json j;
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

} // namespace hml
