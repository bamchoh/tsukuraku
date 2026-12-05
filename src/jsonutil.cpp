#include "jsonutil.hpp"
#include "util.hpp"
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

namespace hml {

bool children_deeper_than(const json& w, int limit)
{
    if(!w.is_object()) return false;
    const json* ch = jget(w, "children");
    if(!ch || !ch->is_array() || ch->empty()) return false;
    if(limit <= 0) return true;
    for(const json& c : *ch) if(children_deeper_than(c, limit - 1)) return true;
    return false;
}

size_t count_widgets(const json& w, size_t stop_after)
{
    size_t n = 0;
    std::vector<const json*> todo{ &w };                 // (no call per level: a file may nest as deep as it likes)
    while(!todo.empty() && n <= stop_after) {
        const json* x = todo.back();
        todo.pop_back();
        const json* ch = jget(*x, "children");
        if(!ch || !ch->is_array()) continue;
        n += ch->size();
        for(const json& c : *ch) if(c.is_object() && todo.size() <= stop_after) todo.push_back(&c);
    }
    return n;
}

nlohmann::json read_overlay(const std::string& path)
{
    namespace fs = std::filesystem;
    if(path.empty()) return json::object();
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if(!f) return json::object();
    std::stringstream ss;
    ss << f.rdbuf();
    f.close();
    const std::string text = ss.str();
    json j = parse_json_bounded(text, 16u * 1024 * 1024, true);
    if(j.is_object()) return j;
    std::time_t now = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&now));
    const std::string keep = path + ".damaged-" + stamp;
    std::error_code ec;
    if(!fs::exists(fs::u8path(keep), ec)) fs::copy_file(fs::u8path(path), fs::u8path(keep), ec);
    HML_ERROR("%s cannot be read (%s): kept as %s; the settings in it are not used, what is changed now is written anew",
              path.c_str(), text.empty() ? "empty" : "not JSON / not an object", keep.c_str());
    return json::object();
}

const json* jget(const json& o, const char* key)
{
    if(!o.is_object()) return nullptr;
    auto it = o.find(key);
    return it == o.end() ? nullptr : &*it;
}

const json* jget(const json* o, const char* key)
{
    return o ? jget(*o, key) : nullptr;
}

std::string jstr(const json& o, const char* key, const std::string& dflt)
{
    const json* v = jget(o, key);
    return (v && v->is_string()) ? v->get<std::string>() : dflt;
}

std::optional<std::string> jstr_opt(const json& o, const char* key)
{
    const json* v = jget(o, key);
    if(v && v->is_string()) return v->get<std::string>();
    return std::nullopt;
}

double jnum(const json& o, const char* key, double dflt)
{
    const json* v = jget(o, key);
    return v ? jscalar_to_number(*v, dflt) : dflt;
}

bool jbool(const json& o, const char* key, bool dflt)
{
    const json* v = jget(o, key);
    if(!v) return dflt;
    if(v->is_boolean()) return v->get<bool>();
    if(v->is_number()) return v->get<double>() != 0;
    if(v->is_string()) return iequals(v->get_ref<const std::string&>(), "true");
    return dflt;
}

bool jhas(const json& o, const char* key)
{
    return jget(o, key) != nullptr;
}

std::string jscalar_to_string(const json& v)
{
    if(v.is_string()) return v.get<std::string>();
    if(v.is_boolean()) return v.get<bool>() ? "true" : "false";
    if(v.is_number_integer()) return std::to_string(v.get<int64_t>());
    if(v.is_number()) return number_text(v.get<double>());
    return "";
}

double jscalar_to_number(const json& v, double dflt)
{
    if(v.is_number()) return v.get<double>();
    if(v.is_boolean()) return v.get<bool>() ? 1 : 0;
    if(v.is_string()) return std::atof(v.get_ref<const std::string&>().c_str());
    return dflt;
}

} // namespace hml
