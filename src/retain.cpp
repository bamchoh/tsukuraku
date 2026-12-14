// Retained tags (#794): see retain.hpp.
#include "retain.hpp"

#include "json_safe.hpp"
#include "util.hpp"

namespace hml {

namespace {
constexpr size_t kRetainFileMax = 4 * 1024 * 1024;   // (a file larger than this is not read: not one of ours)
}

void Retain::load(const std::string& file)
{
    names_.clear();
    kept_.clear();
    written_.clear();
    file_ = file;
    if(file_.empty()) return;
    std::string err;
    const auto text = read_file(file_, kRetainFileMax, &err);
    if(!text) return;                                                  // (none yet: every tag from its "init")
    std::string problem;
    const json doc = parse_json_text(*text, &problem, false);
    const json* list = doc.is_object() ? jget(doc, "tags") : nullptr;
    if(!list || !list->is_object()) {
        HML_WARN("retained tags: '%s' cannot be read (%s): the tags start from their \"init\"", file_.c_str(),
                 problem.empty() ? "no \"tags\"" : problem.c_str());
        return;
    }
    for(auto it = list->begin(); it != list->end(); ++it)
        if(it.value().is_object()) kept_[it.key()] = { jstr(it.value(), "type", ""), jstr(it.value(), "value", "") };
    written_ = *text;
}

bool Retain::initial(const std::string& name, TagType type, Value& v) const
{
    if(!retained(name)) return false;
    const auto k = kept_.find(name);
    if(k == kept_.end() || k->second.first != type_name(type)) return false;   // (a tag whose type changed: from "init")
    if(type == TagType::String) { v = Value::string(k->second.second); return true; }
    const auto parsed = Value::parse(type, k->second.second);
    if(!parsed) return false;
    v = *parsed;
    return true;
}

std::string Retain::snapshot() const
{
    json list = json::object();
    for(const auto& [name, on] : names_) {
        const Tag* t = tags().find(name);
        if(!on || !t || t->fed()) continue;                          // (a tag of a device: the device keeps it)
        list[name] = json{ { "type", type_name(t->type()) }, { "value", t->get().format() } };
    }
    return json_text(json{ { "version", 1 }, { "tags", list } }, 1) + "\n";
}

void Retain::poll(uint32_t now_ms)
{
    if(!saving_ || names_.empty() || file_.empty()) return;
    if(static_cast<uint32_t>(now_ms - last_save_ms_) < kRetainSaveMs) return;
    last_save_ms_ = now_ms;
    save_now();
}

void Retain::save_now()
{
    if(!saving_ || names_.empty() || file_.empty()) return;
    const std::string text = snapshot();
    if(text == written_) return;
    std::string err;
    if(write_file_atomic(file_, text, &err)) { written_ = text; warned_ = false; return; }
    if(!warned_) HML_ERROR("retained tags: '%s' cannot be written: %s", file_.c_str(), err.c_str());
    warned_ = true;
}

void Retain::clear()
{
    names_.clear();
    kept_.clear();
    written_.clear();
    file_.clear();
}

Retain& retain()
{
    static Retain instance;
    return instance;
}

} // namespace hml
