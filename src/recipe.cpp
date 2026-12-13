#include "recipe.hpp"
#include "driver.hpp"
#include "texts.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include "logdb.hpp"
#include "operation_log.hpp"
#include "project_archive.hpp"
#include "project_files.hpp"
#include "system_i18n.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "util.hpp"
#include "write_tag.hpp"

namespace hml {
namespace {


Driver* driver_named(const std::string& name)
{
    if(name.empty()) return nullptr;
    for(Driver* d : drivers().all()) if(d->name() == name) return d;
    return nullptr;
}

void set_sys_tag(const std::string& name, const std::string& value)
{
    Tag* t = tags().find(name);
    if(!t) t = tags().create(name, TagType::String, nullptr, false, 0, 0);
    if(t) t->set(Value::string(value), nullptr);
}

json value_json(const Value& v)
{
    if(v.is_string()) return v.str;
    if(v.type == TagType::Bool) return v.num != 0;
    if(v.type == TagType::Int) return static_cast<long long>(std::llround(v.num));
    return v.num;
}

// a value from the project / the device file, as the tag's type
std::optional<Value> value_from_json(const json& j, TagType type)
{
    if(type == TagType::String) {
        if(j.is_string()) return Value::string(j.get<std::string>());
        if(j.is_number()) return Value::string(Value::number(j.get<double>()).format());
        return std::nullopt;
    }
    if(j.is_boolean()) return Value::number(j.get<bool>() ? 1 : 0, type);
    if(j.is_number()) return Value::number(j.get<double>(), type);
    if(j.is_string()) return Value::parse(type, j.get<std::string>());
    return std::nullopt;
}

bool same(const Value& a, const Value& b)
{
    if(a.is_string() || b.is_string()) return a.format() == b.format();
    return std::fabs(a.num - b.num) <= 1e-6 * std::max(1.0, std::fabs(b.num));
}

// RFC 4180-ish: fields separated by commas, "..." with "" for a quote
std::vector<std::vector<std::string>> parse_csv(const std::string& text)
{
    std::vector<std::vector<std::string>> rows;
    std::vector<std::string> row;
    std::string cell;
    bool quoted = false, any = false;
    size_t i = text.rfind("\xEF\xBB\xBF", 0) == 0 ? 3 : 0;
    for(; i < text.size(); i++) {
        char c = text[i];
        if(quoted) {
            if(c == '"' && i + 1 < text.size() && text[i + 1] == '"') { cell += '"'; i++; }
            else if(c == '"') quoted = false;
            else cell += c;
            continue;
        }
        if(c == '"') { quoted = true; any = true; }
        else if(c == ',') { row.push_back(cell); cell.clear(); any = true; }
        else if(c == '\r') continue;
        else if(c == '\n') { if(any || !cell.empty()) { row.push_back(cell); rows.push_back(row); } row.clear(); cell.clear(); any = false; }
        else { cell += c; any = true; }
    }
    if(any || !cell.empty()) { row.push_back(cell); rows.push_back(row); }
    return rows;
}

} // namespace

// ================================================================ load

void Recipes::clear()
{
    books_.clear();
    level_ = 0;
    verify_ = Verify{};
    gen_++;
}

// What sys.recipe.status says, by key of "recipes.messages" (a project can put these in its own
// language, or "@ID" of texts so that they follow the language shown).
const std::map<std::string, std::string>& recipe_default_messages()
{
    static const std::map<std::string, std::string> m{
        { "written", "'{name}' written" },
        { "written_checking", "'{name}' written, checking ..." },
        { "checked", "'{name}' written and checked" },
        { "differs", "'{name}': the PLC holds other values: {values}" },
        { "not_checked", "'{name}' NOT checked: {error} - not confirmed: {values}" },
        { "saved", "'{name}' saved" },
        { "deleted", "'{name}' deleted" },
        { "not_written", "recipe '{name}' not written: {error}" },
        { "not_saved", "recipe '{name}' not saved: {error}" },
        { "not_deleted", "recipe '{name}' not deleted: {error}" },
        { "no_recipe", "no recipe '{name}' in '{book}'" },
        { "unknown_book", "unknown recipe book '{book}'" },
        { "bad_name", "a recipe name is 1 to 32 characters" },
        { "too_many", "at most {count} recipes per book" },
    };
    return m;
}

std::string Recipes::say(const char* key, const std::map<std::string, std::string>& fill) const
{
    auto it = messages_.find(key);
    std::string t = it != messages_.end() ? texts().resolve(it->second) : recipe_default_messages().at(key);
    for(const auto& [k, v] : fill) {
        const std::string mark = "{" + k + "}";
        for(size_t at = t.find(mark); at != std::string::npos; at = t.find(mark, at + v.size())) t.replace(at, mark.size(), v);
    }
    return t;
}

int Recipes::load(const json* section, const std::string& base_dir)
{
    clear();
    base_dir_ = base_dir;
    set_sys_tag("sys.recipe.status", "");
    if(!section || !section->is_object()) return 0;
    level_ = std::max(0, static_cast<int>(jnum(*section, "level", 0)));
    verify_ms_ = static_cast<uint32_t>(std::clamp(jnum(*section, "verify_ms", 2000), 0.0, 60000.0));
    messages_.clear();
    if(const json* m = jget(*section, "messages"); m && m->is_object()) {
        for(auto it = m->begin(); it != m->end(); ++it) {
            if(!it.value().is_string()) continue;
            if(recipe_default_messages().count(it.key())) messages_[it.key()] = it.value().get<std::string>();
            else HML_WARN("recipes: messages: unknown key '%s'", it.key().c_str());
        }
    }
    // (inside the project: "../" would make saving a recipe write anywhere the runtime may)
    std::string rel = jstr(*section, "path", "recipes");
    if(!project_rel_path(rel, &rel)) { HML_WARN("recipes: path '%s' is not a folder inside the project: 'recipes' is used", jstr(*section, "path", "").c_str()); rel = "recipes"; }
    dir_ = base_dir + "/" + rel;
    const json* list = jget(*section, "books");
    if(!list || !list->is_array()) return 0;
    for(const json& bj : *list) {
        RecipeBook b;
        b.name = jstr(bj, "name", "");
        if(!valid_name(b.name) || b.name.find_first_of("/\\:*?\"<>|.") != std::string::npos) {
            HML_WARN("recipes: book name '%s' skipped (1-32 characters, no / \\ : * ? \" < > | .)", b.name.c_str());
            continue;
        }
        if(book(b.name)) { HML_WARN("recipes: book '%s' defined twice, keeping the first", b.name.c_str()); continue; }
        if(const json* items = jget(bj, "items"); items && items->is_array()) {
            for(const json& it : *items) {
                std::string tn = it.is_string() ? it.get<std::string>() : jstr(it, "tag", "");
                if(!tags().find(tn)) { HML_WARN("recipes: book '%s': unknown tag '%s'", b.name.c_str(), tn.c_str()); continue; }
                if(std::find(b.items.begin(), b.items.end(), tn) != b.items.end() || b.items.size() >= kMaxItems) continue;
                b.items.push_back(tn);
                if(it.is_object()) {
                    if(auto l = jstr_opt(it, "label"); l && !l->empty()) b.labels[tn] = *l;
                    if(auto u = jstr_opt(it, "unit"); u && !u->empty()) b.units[tn] = *u;
                }
            }
        }
        b.file = dir_ + "/" + b.name + ".json";
        // the device's copy, if there is one; else the recipes of the project
        json rlist;
        std::string err;
        if(auto text = read_file(b.file, kMaxFileBytes, &err)) {
            json dev = parse_json_bounded(*text, kMaxFileBytes);
            if(dev.is_object() && jhas(dev, "recipes")) rlist = dev["recipes"];
            else {
                // (the recipes saved on this device: silently replaced by the project's, and the next save wrote over them)
                std::time_t now = std::time(nullptr);
                char stamp[32];
                std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", std::localtime(&now));
                const std::string keep = b.file + ".damaged-" + stamp;
                std::error_code ec;
                std::filesystem::copy_file(std::filesystem::u8path(b.file), std::filesystem::u8path(keep), std::filesystem::copy_options::skip_existing, ec);
                HML_ERROR("recipes: '%s' cannot be read (damaged?): kept as %s; the project's recipes are shown", b.file.c_str(), keep.c_str());
                damaged_ += (damaged_.empty() ? "" : ", ") + b.name;
            }
        }
        else if(std::filesystem::exists(std::filesystem::u8path(b.file))) HML_WARN("recipes: %s", err.c_str());
        if(rlist.is_null()) if(const json* r = jget(bj, "recipes")) rlist = *r;
        if(rlist.is_array()) {
            for(const json& rj : rlist) {
                Recipe r;
                r.name = jstr(rj, "name", "");
                if(!valid_name(r.name) || std::any_of(b.recipes.begin(), b.recipes.end(), [&](const Recipe& x) { return x.name == r.name; })) continue;
                if(const json* vals = jget(rj, "values"); vals && vals->is_object()) {
                    for(const std::string& item : b.items) {
                        const json* v = jget(*vals, item.c_str());
                        if(!v) continue;
                        if(auto val = value_from_json(*v, tags().find(item)->type())) r.values[item] = *val;
                    }
                }
                b.recipes.push_back(std::move(r));
                if(b.recipes.size() >= kMaxRecipes) break;
            }
        }
        b.selected = b.recipes.empty() ? "" : b.recipes.front().name;
        books_.push_back(std::move(b));
        update_tags(books_.back());
    }
    HML_INFO("recipes: %d book(s)", static_cast<int>(books_.size()));
    // (said where an operator sees it: the table showed the factory recipes as if nothing had happened)
    if(!damaged_.empty()) fail("the recipes saved on this device could not be read (" + damaged_ + "): the project's recipes are shown; the file was kept as .damaged");
    damaged_.clear();
    return static_cast<int>(books_.size());
}

std::vector<std::string> Recipes::books() const
{
    std::vector<std::string> out;
    for(const auto& b : books_) out.push_back(b.name);
    return out;
}

const RecipeBook* Recipes::book(const std::string& name) const
{
    for(const auto& b : books_) if(b.name == name) return &b;
    return nullptr;
}
RecipeBook* Recipes::book_mut(const std::string& name) { return const_cast<RecipeBook*>(book(name)); }

const Recipe* Recipes::recipe(const std::string& bk, const std::string& name) const
{
    const RecipeBook* b = book(bk);
    if(!b) return nullptr;
    for(const auto& r : b->recipes) if(r.name == name) return &r;
    return nullptr;
}

bool Recipes::valid_name(const std::string& name)
{
    if(name.empty() || name.size() > 32) return false;
    for(unsigned char c : name) if(c < 0x20 || c == 0x7f) return false;
    return name.front() != ' ' && name.back() != ' ';
}

uint32_t Recipes::now() const { return now_fn_ ? now_fn_() : millis(); }
std::string Recipes::fail(const std::string& msg) { set_sys_tag("sys.recipe.status", msg); HML_WARN("recipes: %s", msg.c_str()); return msg; }
std::string Recipes::ok(const std::string& msg) { set_sys_tag("sys.recipe.status", msg); gen_++; return ""; }
void Recipes::update_tags(const RecipeBook& b)
{
    set_sys_tag("sys.recipe." + b.name + ".selected", b.selected);
    set_sys_tag("sys.recipe." + b.name + ".written", b.written);
}

bool Recipes::persist(RecipeBook& b, std::string* err)
{
    json out = { { "version", 1 }, { "book", b.name }, { "recipes", json::array() } };
    for(const Recipe& r : b.recipes) {
        json vals = json::object();
        for(const auto& [k, v] : r.values) vals[k] = value_json(v);
        out["recipes"].push_back({ { "name", r.name }, { "values", vals } });
    }
    return write_file_atomic(b.file, out.dump(2, ' ', false, json::error_handler_t::replace), err);
}

// ================================================================ operations

std::string Recipes::check_value(const std::string& item, const Value& v) const
{
    Tag* t = tags().find(item);
    if(!t) return "unknown tag '" + item + "'";
    if(t->type() == TagType::String) return v.str.size() > 256 ? "'" + item + "': text too long (256 at most)" : "";
    if(v.is_string() || !std::isfinite(v.num)) return "'" + item + "': not a number";
    if(t->type() == TagType::Bool && v.num != 0 && v.num != 1) return "'" + item + "': 0 or 1";
    // (12.7 for a whole-number tag was written - and saved - as 13, and the table said "saved": review 4, SAF17.
    // The checks of every writer of what comes from outside: Tag::fit)
    std::string why;
    if(t->fit(v, &why) != ValueFit::Ok) return "'" + item + "': " + why;
    return "";
}

std::string Recipes::select(const std::string& bk, const std::string& name)
{
    RecipeBook* b = book_mut(bk);
    if(!b) return fail(say("unknown_book", { { "book", bk } }));
    if(!recipe(bk, name)) return fail(say("no_recipe", { { "name", name }, { "book", bk } }));
    b->selected = name;
    update_tags(*b);
    gen_++;
    return "";
}

std::string Recipes::write(const std::string& bk, const std::string& name0)
{
    RecipeBook* b = book_mut(bk);
    if(!b) return fail(say("unknown_book", { { "book", bk } }));
    const std::string name = name0.empty() ? b->selected : name0;
    const Recipe* r = recipe(bk, name);
    if(!r) return fail(say("no_recipe", { { "name", name }, { "book", bk } }));
    // all or nothing: every value is checked before anything is written
    for(const auto& [item, v] : r->values) {
        std::string e = check_value(item, v);
        if(!e.empty()) return fail(say("not_written", { { "name", name }, { "error", e } }));
    }
    // ... and would be written now, each as a write of its own would be (write_tag.hpp, steps 2 - 5): a tag of the
    // runtime, a row of the PLC that does not write it or is outside "write_ranges" - the others were written and the
    // PLC held a mix (#452). With the PLC away the values went into the tags - the screen showed them as written - and
    // nowhere else.
    // (connected, the device not read on it yet: "not read yet", not "not connected" - #483)
    std::string away, unread;
    for(const auto& [item, v] : r->values) {
        const WriteResult c = write_check(*tags().find(item), WriteInput::exact(v), { WriteFrom::Recipe });
        if(c.step == WriteStep::Link) {
            std::string& list = c.problem == WriteProblem::NotReadYet ? unread : away;
            list += (list.empty() ? "" : ", ") + item;
        }
        else if(!c.ok()) return fail(say("not_written", { { "name", name }, { "error", "'" + item + "': " + c.why } }));
    }
    if(!away.empty()) return fail(say("not_written", { { "name", name }, { "error", "the PLC is not connected (" + away + ")" } }));
    if(!unread.empty()) return fail(say("not_written", { { "name", name }, { "error", "the PLC is connected but not read yet (" + unread + ")" } }));
    verify_ = Verify{};
    for(const std::string& item : b->items) {
        auto it = r->values.find(item);
        if(it == r->values.end()) continue;
        Tag* t = tags().find(item);
        const WriteResult w = write_tag(*t, WriteInput::exact(it->second), { WriteFrom::Recipe });
        // (the value written - a tag its device reads shows it only once it is read: #483)
        verify_.expected[item] = w.ok() ? w.value : t->get();
        // the connections this value goes out on and comes back by, as they are now: the check only believes what was
        // read after this (the tag's device: a write goes to it and it reads the value back)
        if(Driver* d = driver_named(t->device_driver()); d && d->link_state() >= 0 && !verify_.links.count(d->name()))
            verify_.links[d->name()] = { d->link_epoch(), d->link_polls(), false };
    }
    b->selected = name;
    // "written" (in use) only when it is known to be so: at once when nothing goes to a device or nothing is checked,
    // else when the check has read the values back. Until then no recipe is in use - the device may hold a mix.
    const bool checked_later = verify_ms_ > 0 && !verify_.links.empty();
    b->written = checked_later ? "" : name;
    update_tags(*b);
    operation_log().record("recipe", bk, "", "write " + name);
    if(verify_ms_ > 0) {
        verify_.active = true; verify_.due = now() + verify_ms_; verify_.book = bk; verify_.name = name;
        verify_.give_up = verify_.due + std::max<uint32_t>(verify_ms_, kVerifyWaitMs);
    }
    return ok(say(verify_ms_ > 0 ? "written_checking" : "written", { { "name", name } }));
}

// The check after a write. It compared the tags with what was written - and with the connection lost in the middle of
// the write the tags hold exactly what the HMI put into them: "written and checked", while the PLC had two of five
// values (review 4 SAF5). A value counts only when the driver has read it from the device after the write: the
// connection is up, and two complete rounds of reading were made since the write (or since the connection came back -
// what is read then is the device's again, and a value that did not arrive shows as a difference). Else: not checked -
// said at once, and the check is made when the connection is back (late): then the status names the values that
// did not arrive, or says "checked".
void Recipes::poll()
{
    if(!verify_.active && !verify_.late) return;
    for(auto& [name, l] : verify_.links)
        if(Driver* d = driver_named(name); d && d->link_epoch() != l.epoch) { l.epoch = d->link_epoch(); l.polls = d->link_polls(); l.lost = true; }
    if(verify_.active && static_cast<int32_t>(now() - verify_.due) < 0) return;
    std::vector<std::string> wrong, unread;
    bool away = false, lost = false;
    for(const auto& [item, v] : verify_.expected) {
        Tag* t = tags().find(item);
        if(!t) continue;
        bool read_all = true;
        if(auto l = verify_.links.find(t->device_driver()); l != verify_.links.end()) {
            Driver* d = driver_named(l->first);
            const bool up = d && d->link_state() == 1;
            // (a driver that does not read in rounds - OPC UA, MQTT - is believed while its connection never dropped)
            const bool read = up && !t->device_refused() && (d->link_polls_cyclically() ? d->link_polls() >= l->second.polls + 2 : !l->second.lost);
            if(!read) {
                read_all = false;
                away = away || !up || !d->link_polls_cyclically();
                lost = lost || !up || l->second.lost;
            }
        }
        if(!read_all) { unread.push_back(item); continue; }
        if(!same(t->get(), v)) wrong.push_back(item + " = " + t->get().format() + " (not " + v.format() + ")");
    }
    if(verify_.late) {
        if(!unread.empty()) return;                              // (still away)
        verify_.late = false;
    }
    // connected, the rounds are not through yet (a slow line, many tags): a little longer
    else if(!unread.empty() && !away && static_cast<int32_t>(now() - verify_.give_up) < 0) return;
    verify_.active = false;
    auto list = [](const std::vector<std::string>& names) {
        std::string out;
        for(size_t i = 0; i < names.size() && i < 5; i++) out += (i ? ", " : "") + names[i];
        if(names.size() > 5) out += vformat(" and %d more", static_cast<int>(names.size() - 5));
        return out;
    };
    RecipeBook* b = book_mut(verify_.book);
    // the result goes into the operation log too: the status is gone with the next button, and a recipe the PLC took
    // only in part leaves a mix that is looked for afterwards (#724). Every value, not the first five.
    auto all = [](const std::vector<std::string>& names) {
        std::string out;
        for(const std::string& n : names) out += (out.empty() ? "" : ", ") + n;
        return out;
    };
    auto record = [&](const std::string& what) { operation_log().record("recipe", verify_.book, "", "write " + verify_.name + ": " + what); };
    if(!unread.empty()) {
        if(!wrong.empty()) unread.insert(unread.end(), wrong.begin(), wrong.end());
        fail(say("not_checked", { { "name", verify_.name }, { "error", sys_text(lost ? "connection lost" : "no answer from the device") }, { "values", list(unread) } }));
        record(std::string("NOT checked (") + (lost ? "connection lost" : "no answer from the device") + ") - not confirmed: " + all(unread));
        gen_++;
        verify_.late = true;                                     // (looked at again when the values can be read)
        return;
    }
    if(wrong.empty()) {
        if(b && b->written != verify_.name) { b->written = verify_.name; update_tags(*b); }
        ok(say("checked", { { "name", verify_.name } }));
        record("checked");
        return;
    }
    fail(say("differs", { { "name", verify_.name }, { "values", list(wrong) } }));
    record("the PLC holds other values: " + all(wrong));
    gen_++;
}

std::string Recipes::save(const std::string& bk, const std::string& name, const std::map<std::string, Value>& values)
{
    RecipeBook* b = book_mut(bk);
    if(!b) return fail(say("unknown_book", { { "book", bk } }));
    if(!valid_name(name)) return fail(say("bad_name", {}));
    std::map<std::string, Value> vals;
    for(const auto& [item, v] : values) {
        if(std::find(b->items.begin(), b->items.end(), item) == b->items.end()) continue;
        std::string e = check_value(item, v);
        if(!e.empty()) return fail(say("not_saved", { { "name", name }, { "error", e } }));
        vals[item] = v;
    }
    std::vector<Recipe> before = b->recipes;
    auto it = std::find_if(b->recipes.begin(), b->recipes.end(), [&](const Recipe& r) { return r.name == name; });
    if(it != b->recipes.end()) it->values = vals;
    else {
        if(b->recipes.size() >= kMaxRecipes) return fail(say("too_many", { { "count", std::to_string(kMaxRecipes) } }));
        b->recipes.push_back({ name, vals });
    }
    std::string err;
    if(!persist(*b, &err)) { b->recipes = before; return fail(say("not_saved", { { "name", name }, { "error", err } })); }
    b->selected = name;
    update_tags(*b);
    operation_log().record("recipe", bk, "", "save " + name);
    return ok(say("saved", { { "name", name } }));
}

std::string Recipes::save_current(const std::string& bk, const std::string& name)
{
    const RecipeBook* b = book(bk);
    if(!b) return fail(say("unknown_book", { { "book", bk } }));
    std::map<std::string, Value> vals;
    for(const std::string& item : b->items) vals[item] = tags().find(item)->get();
    return save(bk, name, vals);
}

std::string Recipes::set_value(const std::string& bk, const std::string& name, const std::string& item, const std::string& text)
{
    const Recipe* r = recipe(bk, name);
    if(!r) return fail(say("no_recipe", { { "name", name }, { "book", bk } }));
    Tag* t = tags().find(item);
    if(!t) return fail("unknown tag '" + item + "'");
    auto v = Value::parse(t->type(), text);
    if(!v) return fail("'" + item + "': '" + text + "' is not a " + (t->type() == TagType::String ? "text" : "number"));
    std::map<std::string, Value> vals = r->values;
    vals[item] = *v;
    return save(bk, name, vals);
}

std::string Recipes::remove(const std::string& bk, const std::string& name0)
{
    RecipeBook* b = book_mut(bk);
    if(!b) return fail(say("unknown_book", { { "book", bk } }));
    const std::string name = name0.empty() ? b->selected : name0;
    auto it = std::find_if(b->recipes.begin(), b->recipes.end(), [&](const Recipe& r) { return r.name == name; });
    if(it == b->recipes.end()) return fail(say("no_recipe", { { "name", name }, { "book", bk } }));
    std::vector<Recipe> before = b->recipes;
    b->recipes.erase(it);
    std::string err;
    if(!persist(*b, &err)) { b->recipes = before; return fail(say("not_deleted", { { "name", name }, { "error", err } })); }
    if(b->selected == name) b->selected = b->recipes.empty() ? "" : b->recipes.front().name;
    update_tags(*b);
    operation_log().record("recipe", bk, "", "delete " + name);
    return ok(say("deleted", { { "name", name } }));
}

// ================================================================ CSV

// (a spreadsheet takes =, +, -, @ at the start of a cell as a formula: csv_field of util.hpp, as every export)
std::string Recipes::csv_cell(const std::string& s) { return csv_field(s); }

int64_t Recipes::export_csv(const std::string& bk, std::string path)
{
    const RecipeBook* b = book(bk);
    if(!b) { fail(say("unknown_book", { { "book", bk } })); return -1; }
    std::string out = "\xEF\xBB\xBF" + csv_cell("name");
    for(const std::string& item : b->items) out += "," + csv_cell(item);
    out += "\r\n";
    for(const Recipe& r : b->recipes) {
        out += csv_cell(r.name);
        for(const std::string& item : b->items) {
            auto it = r.values.find(item);
            out += "," + (it == r.values.end() ? std::string() : csv_cell(it->second.format()));
        }
        out += "\r\n";
    }
    if(path.empty()) path = dir_ + "/" + b->name + "-" + LogDb::format_time(LogDb::now_ms()).substr(0, 10) + ".csv";
    std::string err;
    if(!write_file_atomic(path, out, &err)) { fail("export failed: " + err); return -1; }
    operation_log().record("recipe", bk, "", "export");
    ok(vformat("%d recipe(s) exported", static_cast<int>(b->recipes.size())));
    return static_cast<int64_t>(b->recipes.size());
}

int64_t Recipes::import_csv(const std::string& bk, const std::string& path, std::string* err_out)
{
    auto bad = [&](const std::string& msg) { if(err_out) *err_out = msg; fail("import failed: " + msg); return int64_t(-1); };
    RecipeBook* b = book_mut(bk);
    if(!b) return bad("unknown recipe book '" + bk + "'");
    std::string err;
    auto text = read_file(path, kMaxFileBytes, &err);
    if(!text) return bad(err);
    auto rows = parse_csv(*text);
    if(rows.empty() || rows[0].empty() || rows[0][0] != "name") return bad("the first row must be: name,<tag>,<tag>...");
    std::vector<std::string> cols(rows[0].begin() + 1, rows[0].end());
    for(const std::string& c : cols) if(std::find(b->items.begin(), b->items.end(), c) == b->items.end()) return bad("column '" + c + "' is not an item of '" + bk + "'");
    std::vector<Recipe> list;
    for(size_t ri = 1; ri < rows.size(); ri++) {
        const auto& row = rows[ri];
        Recipe r;
        r.name = row[0];
        if(!r.name.empty() && r.name[0] == '\'') r.name.erase(0, 1);                 // (written by export_csv)
        if(!valid_name(r.name)) return bad(vformat("row %d: a recipe name is 1 to 32 characters", static_cast<int>(ri + 1)));
        if(std::any_of(list.begin(), list.end(), [&](const Recipe& x) { return x.name == r.name; })) return bad("recipe '" + r.name + "' is in the file twice");
        if(row.size() > cols.size() + 1) return bad(vformat("row %d has more cells than the first row", static_cast<int>(ri + 1)));
        for(size_t ci = 0; ci + 1 < row.size(); ci++) {
            std::string cell = row[ci + 1];
            if(cell.empty()) continue;
            if(cell[0] == '\'') cell.erase(0, 1);
            Tag* t = tags().find(cols[ci]);
            auto v = Value::parse(t->type(), cell);
            if(!v) return bad("recipe '" + r.name + "', '" + cols[ci] + "': '" + cell + "' is not a " + (t->type() == TagType::String ? "text" : "number"));
            std::string e = check_value(cols[ci], *v);
            if(!e.empty()) return bad("recipe '" + r.name + "': " + e);
            r.values[cols[ci]] = *v;
        }
        list.push_back(std::move(r));
        if(list.size() > kMaxRecipes) return bad(vformat("at most %d recipes per book", static_cast<int>(kMaxRecipes)));
    }
    std::vector<Recipe> before = b->recipes;
    b->recipes = list;
    if(!persist(*b, &err)) { b->recipes = before; return bad(err); }
    if(!recipe(bk, b->selected)) b->selected = b->recipes.empty() ? "" : b->recipes.front().name;
    update_tags(*b);
    operation_log().record("recipe", bk, "", "import " + std::to_string(list.size()));
    ok(vformat("%d recipe(s) imported", static_cast<int>(list.size())));
    return static_cast<int64_t>(list.size());
}

Recipes& recipes()
{
    static Recipes instance;
    return instance;
}

// ================================================================ actions

namespace {
// "book,rest" -> book, rest
std::pair<std::string, std::string> split_arg(const std::string& arg)
{
    size_t c = arg.find(',');
    return { arg.substr(0, c), c == std::string::npos ? "" : arg.substr(c + 1) };
}
} // namespace

bool recipe_allowed()
{
    const int level = recipes().level();
    if(users().allowed(level)) return true;
    users().request_login(level);
    return false;
}

namespace {
bool allowed() { return recipe_allowed(); }
} // namespace

void register_recipe_actions()
{
    ui().register_action("recipe.select", [](const std::string& arg) { auto [b, n] = split_arg(arg); recipes().select(b, n); });
    ui().register_action("recipe.write", [](const std::string& arg) { if(allowed()) { auto [b, n] = split_arg(arg); recipes().write(b, n); } });
    ui().register_action("recipe.save", [](const std::string& arg) { if(allowed()) { auto [b, n] = split_arg(arg); recipes().save_current(b, n); } });
    ui().register_action("recipe.delete", [](const std::string& arg) { if(allowed()) { auto [b, n] = split_arg(arg); recipes().remove(b, n); } });
    // (the file: project_files.hpp - a .csv in the project or on a USB drive, not any file of the device)
    auto file = [](const std::string& requested, std::string& out) {
        std::string why;
        out = project_csv_path(requested, recipes().base_dir(), &why);
        if(why.empty()) return true;
        HML_WARN("recipes: %s", why.c_str());
        security_note("project", "recipe file refused", "", why);
        return false;
    };
    ui().register_action("recipe.export", [file](const std::string& arg) { auto [b, f] = split_arg(arg); std::string p; if(file(f, p)) recipes().export_csv(b, p); });
    ui().register_action("recipe.import", [file](const std::string& arg) {
        if(!allowed()) return;
        auto [b, f] = split_arg(arg);
        std::string p;
        if(f.empty()) { HML_WARN("recipes: import needs a file"); return; }
        if(file(f, p)) recipes().import_csv(b, p);
    });
}

} // namespace hml
