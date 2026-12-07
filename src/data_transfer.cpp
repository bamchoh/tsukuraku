#include "data_transfer.hpp"
#include "project.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>

#include <lvgl.h>

#include "driver.hpp"
#include "system_i18n.hpp"
#include "system_settings.hpp"
#include "tag.hpp"
#include "ui.hpp"
#include "util.hpp"
#include "write_tag.hpp"

namespace hml {

const char* transfer_state_text(TransferState s)
{
    switch(s) {
        case TransferState::Ok:             return "ok";
        case TransferState::Disabled:       return "off";
        case TransferState::Ring:           return "ring: not run";
        case TransferState::NoTag:          return "unknown tag";
        case TransferState::SourceOffline:  return "source offline";
        case TransferState::SourceWait:     return "source: reading";
        case TransferState::DestOffline:    return "destination offline";
        case TransferState::DestWait:       return "destination: reading";
        case TransferState::ConditionFalse: return "condition not met";
        case TransferState::BadValue:       return "not a number";
        case TransferState::OutOfRange:     return "out of range";
        case TransferState::NotWritable:    return "destination: not writable";
    }
    return "?";
}

// ================================================================ parsing

namespace {

bool parse_when(const json& w, TransferCond& c, std::string* err)
{
    auto fail = [&](const char* why) { if(err) *err = why; return false; };
    if(w.is_string()) {
        c.tag = w.get<std::string>();
        if(c.tag.empty()) return fail("\"when\" names no tag");
        c.op = TransferCond::Op::Truthy;
        return true;
    }
    if(!w.is_object()) return fail("\"when\" is a tag, or { \"tag\": ..., \"eq\": ... }");
    c.tag = jstr(w, "tag", "");
    if(c.tag.empty()) return fail("\"when\" names no tag");
    static const std::pair<const char*, TransferCond::Op> ops[] = { { "eq", TransferCond::Op::Eq }, { "ne", TransferCond::Op::Ne }, { "gt", TransferCond::Op::Gt },
                                                                     { "lt", TransferCond::Op::Lt }, { "ge", TransferCond::Op::Ge }, { "le", TransferCond::Op::Le } };
    int found = 0;
    for(const auto& [key, op] : ops) {
        const json* v = jget(w, key);
        if(!v) continue;
        found++;
        c.op = op;
        if(v->is_number()) c.number = v->get<double>();
        else if(v->is_boolean()) c.number = v->get<bool>() ? 1 : 0;
        else if(v->is_string()) { c.text = v->get<std::string>(); c.is_text = true; }
        else if(v->is_object() && jget(*v, "tag") && (*v)["tag"].is_string() && !(*v)["tag"].get<std::string>().empty()) c.other_tag = (*v)["tag"].get<std::string>();
        else return fail("\"when\": the value to compare with is a number, a text or { \"tag\": ... }");
    }
    if(found > 1) return fail("\"when\" has more than one comparison");
    if(found == 0) c.op = TransferCond::Op::Truthy;
    for(auto it = w.begin(); it != w.end(); ++it) {
        const std::string& k = it.key();
        if(k != "tag" && k != "eq" && k != "ne" && k != "gt" && k != "lt" && k != "ge" && k != "le") return fail("\"when\" has a key that is no comparison (eq ne gt lt ge le)");
    }
    return true;
}

// a number out of a text: all of it, or nothing
bool text_number(const std::string& s, double& out)
{
    const char* b = s.c_str();
    while(*b == ' ' || *b == '\t') b++;
    if(!*b) return false;
    char* end = nullptr;
    const double v = std::strtod(b, &end);
    while(*end == ' ' || *end == '\t') end++;
    if(end == b || *end) return false;
    out = v;
    return true;
}

} // namespace

bool transfer_parse(const json& j, TransferItem& out, std::string* err)
{
    auto fail = [&](const std::string& why) { if(err) *err = why; return false; };
    if(!j.is_object()) return fail("a transfer is { \"name\": ..., \"from\": <tag>, \"to\": <tag> }");
    TransferItem t;
    t.name = jstr(j, "name", "");
    if(t.name.empty()) return fail("no \"name\"");
    if(t.name.size() > 64) return fail("the name is longer than 64 characters");
    const json* f = jget(j, "from");
    const json* to = jget(j, "to");
    if(!f || !f->is_string() || f->get<std::string>().empty()) return fail("\"from\" is the tag the value is taken from");
    if(!to || !to->is_string() || to->get<std::string>().empty()) return fail("\"to\" is the tag the value is written to");
    t.from = f->get<std::string>();
    t.to = to->get<std::string>();
    if(t.from == t.to) return fail("\"from\" and \"to\" are the same tag");
    if(t.to.rfind("sys.", 0) == 0) return fail("\"to\" is a tag of the runtime (sys.*): a transfer does not write those");
    const std::string trig = jstr(j, "trigger", "change");
    if(trig == "cyclic") t.cyclic = true;
    else if(trig != "change") return fail("\"trigger\" is \"change\" or \"cyclic\"");
    if(const json* e = jget(j, "every_ms")) {
        if(!e->is_number() || !(e->get<double>() >= 100) || e->get<double>() > 86400000.0) return fail("\"every_ms\" is 100 to 86400000");
        t.every_ms = static_cast<uint32_t>(e->get<double>());
    }
    for(const char* key : { "scale", "offset" })
        if(const json* v = jget(j, key)) {
            if(!v->is_number() || !std::isfinite(v->get<double>())) return fail(std::string("\"") + key + "\" is a number");
            (std::string(key) == "scale" ? t.scale : t.offset) = v->get<double>();
        }
    const std::string oor = jstr(j, "out_of_range", "skip");
    if(oor == "clamp") t.clamp = true;
    else if(oor != "skip") return fail("\"out_of_range\" is \"skip\" or \"clamp\"");
    if(const json* e = jget(j, "enabled")) {
        if(!e->is_boolean()) return fail("\"enabled\" is true or false");
        t.enabled = e->get<bool>();
    }
    if(const json* w = jget(j, "when")) {
        std::string why;
        if(!parse_when(*w, t.when, &why)) return fail(why);
    }
    out = std::move(t);
    return true;
}

std::vector<std::string> transfer_rings(const std::vector<TransferItem>& items)
{
    // tag -> the tags it is written to
    std::map<std::string, std::vector<std::string>> next;
    for(const TransferItem& t : items) next[t.from].push_back(t.to);
    std::vector<std::string> out;
    for(const TransferItem& t : items) {
        // from "to", following the transfers: is "from" reached?
        std::set<std::string> seen;
        std::vector<std::string> todo{ t.to };
        bool ring = false;
        while(!todo.empty() && !ring) {
            const std::string tag = todo.back();
            todo.pop_back();
            if(tag == t.from) { ring = true; break; }
            if(!seen.insert(tag).second) continue;
            auto it = next.find(tag);
            if(it != next.end()) for(const std::string& n : it->second) todo.push_back(n);
        }
        if(ring) out.push_back(t.name);
    }
    return out;
}

namespace {
// The default "access" of a map row as the drivers take it: an OPC UA node, a Modbus input register / discrete input are
// read only (the type in any case, as plc_driver_type takes it)
const char* row_default_access(const std::string& type, const json& row)
{
    const std::string area = jstr(row, "area", "holding");
    const bool ro = iequals(type, "opcua_client") ||
                    (type.size() >= 6 && iequals(type.substr(0, 6), "modbus") &&
                     (iequals(area, "input") || iequals(area, "ir") || iequals(area, "discrete") || iequals(area, "di")));
    return ro ? "ro" : "rw";
}
} // namespace

std::vector<std::pair<std::string, std::string>> transfer_tag_drivers(const json* drivers, bool mqtt_too)
{
    // Only the drivers that talk to a device holding the value, by their "map" rows. An MQTT driver's "publish" /
    // "subscribe" and the OPC UA server are left out on purpose: they pass a tag on to others (telemetry, outside
    // access) and do not hold its value - a PLC tag that is also published belongs to the PLC, and a tag of the HMI
    // that is only published stays a tag of the HMI (written freely, never greyed while the broker is away). A sim has
    // no connection to lose.
    struct Owner { std::string tag, driver; bool writes; };
    std::vector<Owner> found;                               // (one per tag, in the order of the project)
    std::map<std::string, size_t> index;                    // tag -> its place in found
    if(!drivers || !drivers->is_array()) return {};
    const std::vector<std::string> names = driver_names(drivers);       // (the names the runtime gives them: two of one name are x, x#2)
    for(size_t di = 0; di < drivers->size(); di++) {
        const json& d = (*drivers)[di];
        if(!d.is_object() || !jbool(d, "enabled", true)) continue;
        const std::string type = jstr(d, "type", "");
        if(!plc_driver_type(type)) continue;
        const json* map = jget(d, "map");
        if(!map || !map->is_array()) continue;
        const std::string& name = names[di];
        for(const json& row : *map) {
            if(!row.is_object() || !row.contains("tag") || !row["tag"].is_string()) continue;
            // (the default "access" as the drivers take it: an OPC UA node, a Modbus input register / discrete input are read only)
            const bool writes = map_access(row, row_default_access(type, row)) != "ro";
            const std::string tag = row["tag"].get<std::string>();
            // a tag in the maps of two devices: its device is the one that writes it (where a button's value goes), else
            // the first one (two that write it: --check says "also written by")
            auto [at, fresh] = index.emplace(tag, found.size());
            if(fresh) found.push_back({ tag, name, writes });
            else if(writes && !found[at->second].writes) found[at->second] = { tag, name, writes };
        }
    }
    // (a transfer also waits for the broker of a tag that has no device: an MQTT driver's value comes over that connection)
    if(mqtt_too)
        for(size_t di = 0; di < drivers->size(); di++) {
            const json& d = (*drivers)[di];
            if(!d.is_object() || !jbool(d, "enabled", true) || jstr(d, "type", "") != "mqtt") continue;
            const std::string& name = names[di];
            for(const char* key : { "subscribe", "publish" }) {
                const json* rows = jget(d, key);
                if(!rows || !rows->is_array()) continue;
                for(const json& row : *rows) {
                    const json* tag = row.is_string() ? &row : row.is_object() ? jget(row, "tag") : nullptr;
                    if(tag && tag->is_string() && index.emplace(tag->get<std::string>(), found.size()).second) found.push_back({ tag->get<std::string>(), name, false });
                }
            }
        }
    std::vector<std::pair<std::string, std::string>> out;
    out.reserve(found.size());
    for(Owner& o : found) out.emplace_back(std::move(o.tag), std::move(o.driver));
    return out;
}

std::vector<std::pair<std::string, std::vector<std::string>>> tag_feed_drivers(const json* drivers, std::set<std::string>* written_only)
{
    // Where a tag's VALUE comes from - not where a write goes (transfer_tag_drivers): every driver that reads it into the
    // tag. A PLC-type driver by a "map" row that reads (ro / rw), an MQTT driver by a "subscribe" entry (a tag or a field
    // of a message). Not an MQTT "publish" and not the OPC UA server: they pass the tag on, the value is not theirs.
    std::vector<std::pair<std::string, std::vector<std::string>>> out;
    std::map<std::string, size_t> index;                    // tag -> its place in out
    if(!drivers || !drivers->is_array()) return out;
    auto feeds = [&](const std::string& tag, const std::string& driver) {
        auto [at, fresh] = index.emplace(tag, out.size());
        if(fresh) out.push_back({ tag, {} });
        std::vector<std::string>& d = out[at->second].second;
        if(std::find(d.begin(), d.end(), driver) == d.end()) d.push_back(driver);
    };
    const std::vector<std::string> names = driver_names(drivers);
    for(size_t di = 0; di < drivers->size(); di++) {
        const json& d = (*drivers)[di];
        if(!d.is_object() || !jbool(d, "enabled", true)) continue;
        const std::string type = jstr(d, "type", "");
        if(plc_driver_type(type)) {
            const std::string& name = names[di];
            const json* map = jget(d, "map");
            if(!map || !map->is_array()) continue;
            for(const json& row : *map) {
                if(!row.is_object() || !row.contains("tag") || !row["tag"].is_string()) continue;
                if(map_access(row, row_default_access(type, row)) != "wo") feeds(row["tag"].get<std::string>(), name);
            }
        }
        else if(iequals(type, "mqtt")) {
            const std::string& name = names[di];
            const json* rows = jget(d, "subscribe");
            if(!rows || !rows->is_array()) continue;
            for(const json& row : *rows) {
                if(row.is_string()) { feeds(row.get<std::string>(), name); continue; }
                if(!row.is_object()) continue;
                if(const json* f = jget(row, "fields"); f && f->is_object()) {
                    for(auto it = f->begin(); it != f->end(); ++it) if(it.value().is_string()) feeds(it.value().get<std::string>(), name);
                }
                else if(const json* t = jget(row, "tag"); t && t->is_string()) feeds(t->get<std::string>(), name);
            }
        }
    }
    // a tag a PLC only writes ("wo"): what it shows is what the HMI asked of that PLC - while the PLC is away it is not
    // known to hold it (greyed, as before #453). A tag only published has no writer: it stays the HMI's, never stale.
    for(const auto& [tag, writer] : transfer_tag_drivers(drivers))
        if(index.emplace(tag, out.size()).second) {
            out.push_back({ tag, { writer } });
            if(written_only) written_only->insert(tag);
        }
    return out;
}

// ================================================================ running

namespace {

// one end of a transfer: its tag, its driver, and whether what the tag holds was read after the
// last (re)connection
struct End {
    Tag*     tag = nullptr;
    Driver*  driver = nullptr;
    uint64_t ready_epoch = 0;           // the connection for which the values are known to be new
    bool     ready = false;
    uint64_t seen_epoch = 0, polls_then = 0;
    uint32_t since = 0;
    bool     waiting = false, updated = false;

    enum Now { Up, Offline, Wait };
    Now look(uint32_t now)
    {
        if(!driver) return Up;
        const int st = driver->link_state();
        if(st < 0) return Up;
        if(st == 0) { ready = false; waiting = false; return Offline; }
        const uint64_t epoch = driver->link_epoch();
        if(ready && epoch == ready_epoch) return Up;
        if(!waiting || epoch != seen_epoch) {           // a (new) connection: from here on we wait for a fresh read
            waiting = true;
            ready = false;
            seen_epoch = epoch;
            polls_then = driver->link_polls();
            since = now;
            updated = false;
        }
        // read in cycles: a whole round was finished since (it began after the connection came);
        // else: a value came from the device, or time passed
        const bool fresh = driver->link_polls_cyclically() ? driver->link_polls() > polls_then : (updated || now - since >= kTransferSettleMs);
        if(!fresh) return Wait;
        waiting = false;
        ready = true;
        ready_epoch = epoch;
        return Up;
    }
};

struct Running {
    End  src, dst;
    // the other drivers that feed the source tag (a tag read by two devices): the source is up when ALL of them are -
    // as the display greys the tag when any of them is away (tag_feed_offline; review 6, Q2-9: only the first counted)
    std::vector<End> src_more;
    Tag* when_tag = nullptr;
    Tag* when_other = nullptr;
    bool ring = false;
    bool pending = true;                // something to write as soon as it can be
    bool was_blocked = true;
    uint32_t last = 0;
    bool wrote_once = false;
    TransferState problem = TransferState::Ok;      // a value that could not be written (until the next one)
};

bool cond_holds(const TransferCond& c, const Running& r)
{
    if(c.op == TransferCond::Op::None) return true;
    if(!r.when_tag) return false;
    const Value v = r.when_tag->get();
    if(c.op == TransferCond::Op::Truthy) return v.truthy();
    if(c.is_text && c.other_tag.empty()) {
        const std::string s = v.is_string() ? v.str : v.format();
        double a = 0, b = 0;
        if(!v.is_string() && text_number(c.text, b)) { a = v.as_number(); }           // "eq": "3" on a number
        else {
            const int cmp = s.compare(c.text);
            switch(c.op) {
                case TransferCond::Op::Eq: return cmp == 0;
                case TransferCond::Op::Ne: return cmp != 0;
                case TransferCond::Op::Gt: return cmp > 0;
                case TransferCond::Op::Lt: return cmp < 0;
                case TransferCond::Op::Ge: return cmp >= 0;
                case TransferCond::Op::Le: return cmp <= 0;
                default: return false;
            }
        }
        switch(c.op) {
            case TransferCond::Op::Eq: return a == b;
            case TransferCond::Op::Ne: return a != b;
            case TransferCond::Op::Gt: return a > b;
            case TransferCond::Op::Lt: return a < b;
            case TransferCond::Op::Ge: return a >= b;
            case TransferCond::Op::Le: return a <= b;
            default: return false;
        }
    }
    double b = c.number;
    if(!c.other_tag.empty()) {
        if(!r.when_other) return false;
        b = r.when_other->get().as_number();
    }
    const double a = v.as_number();
    if(std::isnan(a) || std::isnan(b)) return false;
    switch(c.op) {
        case TransferCond::Op::Eq: return a == b;
        case TransferCond::Op::Ne: return a != b;
        case TransferCond::Op::Gt: return a > b;
        case TransferCond::Op::Lt: return a < b;
        case TransferCond::Op::Ge: return a >= b;
        case TransferCond::Op::Le: return a <= b;
        default: return false;
    }
}

} // namespace

struct Transfers::Impl {
    std::vector<TransferItem> items;
    std::vector<Running> run;
    lv_timer_t* timer = nullptr;
    std::string summary;                // the last line written to the log
    uint32_t summary_at = 0;

    // what to write, or why not
    TransferState value_for(const TransferItem& t, const Running& r, Value& out) const
    {
        const Value v = r.src.tag->get();
        const TagType dt = r.dst.tag->type();
        if(dt == TagType::String) {
            if(v.is_string()) { out = v; return TransferState::Ok; }
            const double n = v.num * t.scale + t.offset;
            if(!std::isfinite(n)) return TransferState::BadValue;
            out = Value::string(Value::number(n, t.scale == 1 && t.offset == 0 ? v.type : TagType::Float).format());
            return TransferState::Ok;
        }
        double n = 0;
        if(v.is_string()) { if(!text_number(v.str, n)) return TransferState::BadValue; }
        else n = v.num;
        if(!std::isfinite(n)) return TransferState::BadValue;
        n = n * t.scale + t.offset;
        if(!std::isfinite(n)) return TransferState::BadValue;
        if(dt == TagType::Bool) { out = Value::number(n != 0 ? 1 : 0, TagType::Bool); return TransferState::Ok; }
        // (a text that is a fraction, for an int tag: not a value for it - "12.7" was written as 13. A float tag is
        // rounded, as a transfer between a REAL and an INT is meant: Tag::fit says what a text may be)
        if(dt == TagType::Int && v.is_string() && r.dst.tag->fit(Value::number(n)) == ValueFit::NotWhole) return TransferState::BadValue;
        if(dt == TagType::Int) n = std::round(n);
        // the limits of the destination tag; an integer has those of what a double holds exactly
        double lo = dt == TagType::Int ? -9007199254740992.0 : -1e308, hi = -lo, tmin = 0, tmax = 0;
        if(r.dst.tag->limits(tmin, tmax)) { lo = std::max(lo, tmin); hi = std::min(hi, tmax); }
        if(n < lo || n > hi) {
            if(!t.clamp) return TransferState::OutOfRange;
            n = std::clamp(n, lo, hi);
        }
        out = Value::number(n, dt);
        return TransferState::Ok;
    }
};

Transfers::Transfers() : impl_(std::make_unique<Impl>()) {}
Transfers::~Transfers() = default;

void Transfers::clear()
{
    Impl& m = *impl_;
    tags().unsubscribe_group(SubGroup::Transfer);
    if(m.timer && lv_is_initialized()) lv_timer_delete(m.timer);
    m.timer = nullptr;
    m.items.clear();
    m.run.clear();
    m.summary.clear();
}

int Transfers::load(const json* section, const json* drivers_cfg, DriverRegistry& registry)
{
    clear();
    Impl& m = *impl_;
    if(!section) return 0;
    if(!section->is_array()) { HML_WARN("transfers: a list is needed"); return 0; }
    std::set<std::string> names;
    for(const json& j : *section) {
        if(m.items.size() >= kTransferMax) { HML_WARN("transfers: more than %zu, the rest is left out", kTransferMax); break; }
        TransferItem t;
        std::string err;
        if(!transfer_parse(j, t, &err)) { HML_WARN("transfers: an entry is left out: %s", err.c_str()); continue; }
        if(!names.insert(t.name).second) { HML_WARN("transfers: '%s' is defined twice: the second is left out", t.name.c_str()); continue; }
        m.items.push_back(std::move(t));
    }
    // the drivers the tags belong to
    std::map<std::string, Driver*> by_name;
    for(Driver* d : registry.all()) by_name[d->name()] = d;
    // the destination: the driver a write of it goes to; the source: the drivers its value comes from (every one that
    // feeds it, as the display - a tag fed by two is unusual), else as the destination (a tag only published: its broker)
    std::map<std::string, std::string> owner;
    std::map<std::string, std::vector<std::string>> feeder;
    for(const auto& [tag, drv] : transfer_tag_drivers(drivers_cfg, true)) owner.emplace(tag, drv);
    for(const auto& [tag, drvs] : tag_feed_drivers(drivers_cfg)) feeder.emplace(tag, drvs);
    const std::vector<std::string> rings = transfer_rings(m.items);
    m.run.resize(m.items.size());
    for(size_t i = 0; i < m.items.size(); i++) {
        TransferItem& t = m.items[i];
        Running& r = m.run[i];
        r.src.tag = tags().find(t.from);
        r.dst.tag = tags().find(t.to);
        if(!r.src.tag) HML_WARN("transfer '%s': unknown tag '%s'", t.name.c_str(), t.from.c_str());
        if(!r.dst.tag) HML_WARN("transfer '%s': unknown tag '%s'", t.name.c_str(), t.to.c_str());
        auto drv = [&](const std::string& tag, std::string& name_out, bool source) -> Driver* {
            const std::string* name = nullptr;
            if(auto f = feeder.find(tag); source && f != feeder.end() && !f->second.empty()) name = &f->second.front();
            else if(auto o = owner.find(tag); o != owner.end()) name = &o->second;
            if(!name) return nullptr;
            name_out = *name;
            auto d = by_name.find(*name);
            return d == by_name.end() ? nullptr : d->second;
        };
        r.src.driver = drv(t.from, t.from_driver, true);
        if(auto f = feeder.find(t.from); f != feeder.end())
            for(size_t k = 1; k < f->second.size(); k++) {
                End e;
                if(auto d = by_name.find(f->second[k]); d != by_name.end()) e.driver = d->second;
                r.src_more.push_back(e);
            }
        r.dst.driver = drv(t.to, t.to_driver, false);
        r.ring = std::find(rings.begin(), rings.end(), t.name) != rings.end();
        if(r.ring) HML_WARN("transfer '%s' (%s -> %s) is part of a ring of transfers: it is not run", t.name.c_str(), t.from.c_str(), t.to.c_str());
        if(t.when.op != TransferCond::Op::None) {
            r.when_tag = tags().find(t.when.tag);
            if(!r.when_tag) HML_WARN("transfer '%s': unknown tag '%s' in \"when\" (it never runs)", t.name.c_str(), t.when.tag.c_str());
            if(!t.when.other_tag.empty()) {
                r.when_other = tags().find(t.when.other_tag);
                if(!r.when_other) HML_WARN("transfer '%s': unknown tag '%s' in \"when\" (it never runs)", t.name.c_str(), t.when.other_tag.c_str());
            }
        }
        if(r.src.tag) r.src.tag->subscribe(SubGroup::Transfer, [this, i](Tag&, const Value&, const void* source) {
            if(i >= impl_->run.size()) return;
            Running& rr = impl_->run[i];
            rr.pending = true;
            rr.problem = TransferState::Ok;
            if(source == rr.src.driver) rr.src.updated = true;
            for(End& e : rr.src_more) if(source == e.driver) e.updated = true;
        });
        if(r.dst.tag) r.dst.tag->subscribe(SubGroup::Transfer, [this, i](Tag&, const Value&, const void* source) {
            if(i >= impl_->run.size()) return;
            Running& rr = impl_->run[i];
            if(source == rr.dst.driver) rr.dst.updated = true;
        });
    }
    if(!m.items.empty()) HML_INFO("transfers: %zu defined", m.items.size());
    start();
    return static_cast<int>(m.items.size());
}

void Transfers::start()
{
    Impl& m = *impl_;
    if(m.timer || m.items.empty() || !lv_is_initialized()) return;
    m.timer = lv_timer_create([](lv_timer_t* t) { static_cast<Transfers*>(lv_timer_get_user_data(t))->poll(millis()); }, 100, this);
}

size_t Transfers::count() const { return impl_->items.size(); }
const std::vector<TransferItem>& Transfers::items() const { return impl_->items; }

int Transfers::poll(uint32_t now)
{
    Impl& m = *impl_;
    int written = 0;
    for(size_t i = 0; i < m.items.size(); i++) {
        TransferItem& t = m.items[i];
        Running& r = m.run[i];
        auto blocked = [&](TransferState s) { t.state = s; r.was_blocked = true; };
        if(!t.enabled) { blocked(TransferState::Disabled); continue; }
        if(r.ring) { blocked(TransferState::Ring); continue; }
        if(!r.src.tag || !r.dst.tag) { blocked(TransferState::NoTag); continue; }
        // both ends are looked at every time: each keeps track of its own connection
        End::Now s = r.src.look(now);
        const End::Now d = r.dst.look(now);
        // (a source fed by more drivers: away when any is, as the display greys it; the one that is away is named)
        const End* blocking = s == End::Up ? nullptr : &r.src;
        for(End& e : r.src_more) {
            const End::Now n = e.look(now);
            if(n == End::Up || (s == End::Offline) || (s == End::Wait && n == End::Wait)) continue;
            s = n;
            blocking = &e;
        }
        if(blocking && blocking->driver) t.from_driver = blocking->driver->name();
        if(s == End::Offline) { blocked(TransferState::SourceOffline); continue; }
        if(s == End::Wait) { blocked(TransferState::SourceWait); continue; }
        if(d == End::Offline) { blocked(TransferState::DestOffline); continue; }
        if(d == End::Wait) { blocked(TransferState::DestWait); continue; }
        if(!cond_holds(t.when, r)) { blocked(TransferState::ConditionFalse); continue; }
        // it may run. What was held back goes out now, with the value the source has now.
        if(r.was_blocked) { r.pending = true; r.was_blocked = false; }
        const bool due = r.pending || (t.cyclic && (!r.wrote_once || now - r.last >= t.every_ms));
        if(!due) { t.state = r.problem; continue; }
        r.pending = false;
        r.last = now;
        r.wrote_once = true;
        const TransferState was = r.problem;
        Value v;
        const TransferState vs = m.value_for(t, r, v);
        r.problem = vs;
        t.state = vs;
        if(vs != TransferState::Ok) continue;
        // One write pipeline (write_tag.hpp), without the operation log. The destination's driver connected but its
        // device not read yet: waited for as after a reconnection, without a sign (the tag took the value and the driver
        // dropped it). A row that does not write the tag ("ro", outside "write_ranges"): not written - said in the log
        // and the sign once, and again when the source changes, not at every period.
        const WriteOrigin from{ WriteFrom::Transfer, this };
        // A value the destination's address does not hold (its driver's encode): "out of range" as a value outside the
        // tag's limits, and said once as the row that does not write it.
        const WriteResult c = write_check(*r.dst.tag, WriteInput::exact(v), from);
        if(c.step == WriteStep::Link) { blocked(TransferState::DestWait); continue; }
        auto state_of = [](const WriteResult& x) {
            return x.step == WriteStep::Value || (x.step == WriteStep::Route && x.problem == WriteProblem::DoesNotFit) ? TransferState::OutOfRange : TransferState::NotWritable;
        };
        const bool said = c.step == WriteStep::Route && was == state_of(c);
        const WriteResult w = !said ? write_tag(*r.dst.tag, WriteInput::exact(v), from) : c;
        if(!w.ok()) { r.problem = t.state = state_of(w); continue; }
        if(w.changed) { t.written++; written++; }
    }
    // the log: one line when the picture changes, not one per transfer and second
    if(!m.items.empty() && (m.summary_at == 0 || now - m.summary_at >= 1000)) {
        m.summary_at = now ? now : 1;
        std::map<std::string, int> why;
        int waiting = 0;
        for(const TransferItem& t : m.items) {
            if(t.state == TransferState::Ok || t.state == TransferState::Disabled || t.state == TransferState::ConditionFalse) continue;
            waiting++;
            std::string w = transfer_state_text(t.state);
            if(t.state == TransferState::SourceOffline || t.state == TransferState::SourceWait) w += " (" + t.from_driver + ")";
            if(t.state == TransferState::DestOffline || t.state == TransferState::DestWait) w += " (" + t.to_driver + ")";
            why[w]++;
        }
        std::string line = waiting == 0 ? "all run" : std::to_string(waiting) + " of " + std::to_string(m.items.size()) + " do not run:";
        for(const auto& [w, n] : why) line += " " + std::to_string(n) + " " + w + ";";
        if(line != m.summary) {
            if(!(m.summary.empty() && waiting == 0)) HML_INFO("transfers: %s", line.c_str());
            m.summary = line;
        }
    }
    return written;
}

Transfers& transfers()
{
    static Transfers instance;
    return instance;
}

// ================================================================ System > Transfers

namespace {

constexpr int kRows = 5;

// The state as the page shows it: a word that starts with a capital, in the language of the system screens (review 3
// U17: "source offline" in English and in small letters also in Japanese). The log keeps transfer_state_text().
std::string state_shown(TransferState s)
{
    switch(s) {
        case TransferState::Ok:             return sys_text("OK");
        case TransferState::Disabled:       return sys_text("Off");
        case TransferState::Ring:           return sys_text("Ring: not run");
        case TransferState::NoTag:          return sys_text("Unknown tag");
        case TransferState::SourceOffline:  return sys_text("Source offline");
        case TransferState::SourceWait:     return sys_text("Source: reading");
        case TransferState::DestOffline:    return sys_text("Destination offline");
        case TransferState::DestWait:       return sys_text("Destination: reading");
        case TransferState::ConditionFalse: return sys_text("Condition not met");
        case TransferState::BadValue:       return sys_text("Not a number");
        case TransferState::OutOfRange:     return sys_text("Out of range");
        case TransferState::NotWritable:    return sys_text("Destination: not writable");
    }
    return "?";
}

class TransfersPage final : public SettingsPage {
public:
    std::string id() const override { return "transfers"; }
    std::string title() const override { return "Transfers"; }
    bool has_apply() const override { return false; }

    std::vector<SettingField> fields() override
    {
        std::vector<SettingField> out;
        auto info = [&](const std::string& key, const std::string& value) {
            SettingField f; f.key = key; f.label = key; f.type = SettingField::Type::Info; f.value = value; out.push_back(f);
        };
        auto flag = [&](const std::string& key, bool on) {
            SettingField f; f.key = key; f.label = key; f.type = SettingField::Type::Bool; f.value = on ? "1" : "0"; out.push_back(f);
        };
        const auto& list = transfers().items();
        const int n = static_cast<int>(list.size());
        if(first_ >= n) first_ = std::max(0, (n - 1) / kRows * kRows);
        int bad = 0;
        for(const TransferItem& t : list) if(t.state != TransferState::Ok && t.state != TransferState::Disabled && t.state != TransferState::ConditionFalse) bad++;
        // (--check reads no drivers, so no transfers either: "no transfers" for a project that has some misled a preview)
        const json* defined = project().section("transfers");
        const bool waiting = n == 0 && defined && defined->is_array() && !defined->empty();
        info("range", waiting ? sys_text("The transfers are listed while the project runs.") : n == 0 ? sys_text("No transfers") : vformat("%d - %d / %d    %s", first_ + 1, std::min(first_ + kRows, n), n, bad ? vformat(sys_text("%d do not run").c_str(), bad).c_str() : sys_text("All run").c_str()));
        flag("more", n > kRows);
        // the row tapped, whole: its name may be cut in the list
        const TransferItem* pk = picked_ >= 0 && picked_ < n ? &list[static_cast<size_t>(picked_)] : nullptr;
        flag("picked_on", pk != nullptr);
        info("picked", pk ? pk->name + ":  " + pk->from + " > " + pk->to + "    " + state_shown(pk->state) : "");
        shown_.clear();
        for(int i = 0; i < kRows; i++) {
            const TransferItem* t = first_ + i < n ? &list[static_cast<size_t>(first_ + i)] : nullptr;
            const std::string k = std::to_string(i + 1);
            flag("r" + k + "_used", t != nullptr);
            info("n" + k, t ? t->name : "");
            info("p" + k, t ? t->from + " > " + t->to : "");
            std::string st;
            if(t) {
                st = state_shown(t->state);
                if((t->state == TransferState::SourceOffline || t->state == TransferState::SourceWait) && !t->from_driver.empty()) st += " (" + t->from_driver + ")";
                if((t->state == TransferState::DestOffline || t->state == TransferState::DestWait) && !t->to_driver.empty()) st += " (" + t->to_driver + ")";
                if(t->state == TransferState::Ok) st += vformat("  %llu", static_cast<unsigned long long>(t->written));
            }
            info("s" + k, st);
            flag("b" + k, t && t->state != TransferState::Ok && t->state != TransferState::Disabled && t->state != TransferState::ConditionFalse);
            shown_ += st + "|";
        }
        return out;
    }
    std::string apply(const std::map<std::string, std::string>&) override { return ""; }

    void command(const std::string& cmd, const std::string& arg) override
    {
        const int n = static_cast<int>(transfers().count());
        if(cmd == "next") { if(first_ + kRows < n) first_ += kRows; }
        else if(cmd == "prev") first_ = std::max(0, first_ - kRows);
        else if(cmd == "select") {                                   // ("select:<row>": the row is the argument)
            const int i = first_ + std::atoi(arg.c_str()) - 1;
            picked_ = picked_ == i || i < 0 || i >= n ? -1 : i;        // (tapped again: closed)
        }
        else HML_WARN("system: transfers: unknown command '%s'", cmd.c_str());
    }

    // the states move while the page is looked at
    bool poll() override
    {
        auto cur = ui().current_screen();
        if(!cur || *cur != SystemSettings::page_screen(id())) return false;
        return ++ticks_ % 4 == 0;
    }

    json custom_rows(bool compact, int font) const override
    {
        const char* muted = "#9fb3c8";
        auto tag = [&](const std::string& key) { return SystemSettings::tag_name(id(), key); };
        auto call = [&](const std::string& cmd) { return json{ { "action", "call" }, { "fn", "system.do" }, { "arg", id() + ":" + cmd } }; };
        auto label = [&](const std::string& key, const char* color, int f) {
            return json{ { "type", "label" }, { "long_mode", "dots" }, { "bind", { { "text", tag(key) } } }, { "style", { { "font", f }, { "text_color", color } } } };
        };
        auto button = [&](const char* text, const std::string& cmd) {
            return json{ { "type", "button" }, { "text", text }, { "w", compact ? 40 : 56 }, { "h", 48 }, { "style", { { "bg_color", "#2c3e50" } } },
                         { "style_label", { { "font", font } } }, { "bind", { { "visible", tag("more") } } }, { "on_click", call(cmd) } };
        };
        json rows = json::array();
        json range = label("range", muted, font); range["flex_grow"] = 1;
        rows.push_back(json{ { "type", "panel" }, { "w", "100%" }, { "h", 48 }, { "flex", "row" }, { "flex_cross", "center" }, { "scrollable", false },
                             { "style", { { "bg_opa", 0 }, { "border_width", 0 }, { "pad", 0 }, { "pad_column", 6 } } },
                             { "children", json::array({ range, button("<", "prev"), button(">", "next") }) } });
        json picked = label("picked", "#ffffff", font);
        picked["long_mode"] = "wrap";
        picked["w"] = "100%";
        picked["bind"]["visible"] = tag("picked_on");
        rows.push_back(picked);
        for(int i = 1; i <= kRows; i++) {
            const std::string k = std::to_string(i);
            json n = label("n" + k, "#ffffff", font + 2); n["w"] = compact ? 96 : 160;
            json p = label("p" + k, "#90caf9", font); p["flex_grow"] = 1;
            json s = label("s" + k, "#a5d6a7", font); s["w"] = compact ? 150 : 230; s["style"]["text_align"] = "right";
            // (what does not run is written in the colour of a warning)
            json sb = label("s" + k, "#ffb74d", font); sb["w"] = compact ? 150 : 230; sb["style"]["text_align"] = "right";
            s["bind"]["hidden"] = tag("b" + k);
            sb["bind"]["visible"] = tag("b" + k);
            for(json* l : { &n, &p, &s, &sb }) (*l)["h"] = ((*l)["style"]["font"].get<int>() * 5 + 3) / 4;   // ("dots": see Schedule)
            rows.push_back(json{ { "type", "panel" }, { "w", "100%" }, { "h", 48 }, { "flex", "row" }, { "flex_cross", "center" }, { "flex_track", "center" }, { "scrollable", false },
                                 { "style", { { "bg_color", "#2c3e50" }, { "radius", 6 }, { "border_width", 0 }, { "pad_left", 8 }, { "pad_right", 8 }, { "pad_top", 0 }, { "pad_bottom", 0 }, { "pad_column", 6 } } },
                                 { "bind", { { "visible", tag("r" + k + "_used") } } },
                                 { "on_click", call("select:" + k) },
                                 { "children", json::array({ n, p, s, sb }) } });
        }
        return rows;
    }

private:
    mutable int first_ = 0;
    int picked_ = -1;                   // the row tapped (shown whole), -1: none
    int ticks_ = 0;
    std::string shown_;
};

} // namespace

std::unique_ptr<SettingsPage> make_transfers_page() { return std::make_unique<TransfersPage>(); }

} // namespace hml
