#include "project_files.hpp"
#include "os/fs.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <functional>
#include "operation_log.hpp"
#include "project_archive.hpp"
#include "transfer.hpp"
#include "util.hpp"

namespace fs = std::filesystem;

namespace hml {

namespace {
bool inside(const fs::path& p, const fs::path& root)
{
    const std::string a = p.generic_u8string(), b = root.generic_u8string();
    if(b.empty() || a.size() <= b.size()) return false;
    if(os::paths_ignore_case) {
        auto lower = [](std::string s) { for(char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
        if(lower(a.substr(0, b.size())) != lower(b)) return false;
    } else if(a.compare(0, b.size(), b) != 0) return false;
    return b.back() == '/' || a[b.size()] == '/';
}
} // namespace

std::string project_csv_path(const std::string& requested, const std::string& project_dir, std::string* why)
{
    auto no = [&](const std::string& m) { if(why) *why = "\"" + requested + "\": " + m; return std::string(); };
    if(why) why->clear();
    std::string r = requested;
    while(!r.empty() && std::isspace(static_cast<unsigned char>(r.back()))) r.pop_back();
    while(!r.empty() && std::isspace(static_cast<unsigned char>(r.front()))) r.erase(0, 1);
    if(r.empty()) return "";
    std::string ext = r.size() >= 4 ? r.substr(r.size() - 4) : "";
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if(ext != ".csv") return no("only a .csv file (a project may not write or read other files)");
    std::string rel;
    if(project_rel_path(r, &rel)) return (fs::u8path(project_dir) / fs::u8path(rel)).u8string();
    std::error_code ec;
    const fs::path abs = fs::u8path(r);
    if(abs.is_absolute()) {
        const fs::path p = fs::weakly_canonical(abs, ec);
        std::error_code e1;
        const fs::path pd = fs::weakly_canonical(fs::u8path(project_dir), e1);
        if(!ec && !e1 && inside(p, pd)) return p.u8string();
        if(!ec)
            for(const std::string& loc : transfer_locations()) {
                std::error_code e2;
                const fs::path root = fs::weakly_canonical(fs::u8path(loc), e2);
                if(!e2 && inside(p, root)) return p.u8string();
            }
    }
    return no("only inside the project folder or on a USB drive");
}

bool project_export_target(const std::string& requested, const std::string& project_dir, const char* what, std::string& out)
{
    std::string why;
    out = project_csv_path(requested, project_dir, &why);
    if(why.empty()) return true;
    HML_WARN("%s: not exported: %s", what, why.c_str());
    security_note("project", std::string(what) + " export refused", "", why);
    return false;
}

std::string project_file_path(const std::string& name, const std::string& project_dir, const char* what)
{
    if(name.empty()) return "";
    std::string rel;
    if(!project_rel_path(name, &rel)) {
        HML_ERROR("%s: \"%s\" is not a file inside the project folder (no absolute path, no \"..\"): it is not used", what, name.c_str());
        return "";
    }
    return project_dir.empty() ? rel : project_dir + "/" + rel;
}

std::vector<ProjectFileKey> project_file_keys(const nlohmann::json& root)
{
    using json = nlohmann::json;
    std::vector<ProjectFileKey> out;
    if(!root.is_object()) return out;
    auto text = [&out](const std::string& where, const json& v) {
        if(v.is_string() && !v.get_ref<const std::string&>().empty()) out.push_back({ where, v.get<std::string>() });
    };
    // a name, or a list of names
    auto texts = [&](const std::string& where, const json& v) {
        if(v.is_array()) for(size_t i = 0; i < v.size(); i++) text(where + "[" + std::to_string(i) + "]", v[i]);
        else text(where, v);
    };
    auto key = [&](const char* section, const char* k) {
        auto s = root.find(section);
        if(s == root.end() || !s->is_object()) return;
        if(auto v = s->find(k); v != s->end()) text(std::string(section) + "." + k, *v);
    };
    key("display", "splash");
    key("font", "file");
    for(const char* log : { "system_log", "data_log", "alarms", "operation_log" }) key(log, "path");
    key("recipes", "path");
    key("mail", "ca_file");
    key("key_management", "file");
    auto each = [&](const char* list, const std::function<void(const std::string&, const json&)>& fn) {
        auto l = root.find(list);
        if(l == root.end() || !l->is_array()) return;
        for(size_t i = 0; i < l->size(); i++) fn(std::string(list) + "[" + std::to_string(i) + "]", (*l)[i]);
    };
    each("screens", [&](const std::string& w, const json& s) { text(w, s); });
    each("scripts", [&](const std::string& w, const json& s) { if(s.is_object() && s.contains("file")) text(w + ".file", s["file"]); });
    each("uploads", [&](const std::string& w, const json& u) { if(u.is_object() && u.contains("ca_file")) text(w + ".ca_file", u["ca_file"]); });
    each("drivers", [&](const std::string& w, const json& d) {
        if(!d.is_object()) return;
        for(const char* k : { "ca_file", "cert_file", "key_file", "server_cert", "client_certs" })
            if(auto v = d.find(k); v != d.end()) texts(w + "." + k, *v);
    });
    return out;
}

} // namespace hml
