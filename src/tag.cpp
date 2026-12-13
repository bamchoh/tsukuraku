#include "tag.hpp"
#include "util.hpp"
#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace hml {

// ---------------------------------------------------------------- types / values

TagType type_from_name(const std::string& n, TagType dflt)
{
    if(iequals(n, "bool") || iequals(n, "boolean")) return TagType::Bool;
    if(iequals(n, "int") || iequals(n, "integer")) return TagType::Int;
    if(iequals(n, "float") || iequals(n, "real") || iequals(n, "number")) return TagType::Float;
    if(iequals(n, "string") || iequals(n, "text")) return TagType::String;
    return dflt;
}

const char* type_name(TagType t)
{
    switch(t) {
        case TagType::Bool: return "bool";
        case TagType::Int: return "int";
        case TagType::Float: return "float";
        default: return "string";
    }
}

double Value::as_number() const
{
    return is_string() ? std::atof(str.c_str()) : num;
}

bool Value::truthy() const
{
    return is_string() ? !str.empty() : num != 0;
}

namespace {

// A format of a project ("%.1f C", "%d pcs", "%s") as a format that is safe to hand to printf
// with exactly one argument: the first conversion is kept (with its flags; width at most 64,
// precision at most 20; the length modifiers replaced by ours), every other '%' becomes a
// literal one. A conversion we do not format (%n, %p, %*d ...) is shown as text. Returns the
// conversion character, 0 when there is none.
char safe_format(const std::string& fmt, std::string& out)
{
    char conv = 0;
    out.clear();
    for(size_t i = 0; i < fmt.size(); i++) {
        const char c = fmt[i];
        if(c != '%') { out += c; continue; }
        if(i + 1 < fmt.size() && fmt[i + 1] == '%') { out += "%%"; i++; continue; }
        if(conv) { out += "%%"; continue; }                      // a second conversion: there is one value only
        size_t j = i + 1;
        std::string spec = "%";
        while(j < fmt.size() && std::strchr("-+ #0", fmt[j])) spec += fmt[j++];
        auto digits = [&](int most) {
            long v = 0;
            bool any = false;
            while(j < fmt.size() && fmt[j] >= '0' && fmt[j] <= '9') { if(v < 100000) v = v * 10 + (fmt[j] - '0'); j++; any = true; }
            if(any) spec += std::to_string(std::min<long>(v, most));
        };
        digits(64);
        if(j < fmt.size() && fmt[j] == '.') { spec += '.'; j++; const size_t before = spec.size(); digits(20); if(spec.size() == before) spec += '0'; }
        while(j < fmt.size() && std::strchr("lhjztL", fmt[j])) j++;
        if(j < fmt.size() && std::strchr("diuxXofFeEgGsc", fmt[j])) {
            conv = fmt[j];
            if(std::strchr("diuxXo", conv)) spec += "ll";
            out += spec + conv;
            i = j;
        }
        else out += "%%";                                        // (the rest follows as text)
    }
    return conv;
}

} // namespace

std::string Value::format(const std::string& fmt) const
{
    if(fmt.empty()) {
        switch(type) {
            case TagType::Bool: return num != 0 ? "true" : "false";
            case TagType::Int: return whole_number_text(num);
            case TagType::Float: return number_text(num);
            default: return str;
        }
    }
    std::string f2;
    const char conv = safe_format(fmt, f2);
    double n = as_number();
    // (a whole-number conversion of what is no number, or of what no integer holds, shows 0)
    if(std::strchr("diuxXoc", conv ? conv : ' ') && !(std::fabs(n) < 9.0e18)) n = 0;
    switch(conv) {
        case 'd': case 'i':
            return vformat(f2.c_str(), static_cast<long long>(std::llround(n)));
        case 'u': case 'x': case 'X': case 'o':
            return vformat(f2.c_str(), static_cast<unsigned long long>(std::llround(n)));
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G':
            return vformat(f2.c_str(), n);
        case 's':
            return vformat(f2.c_str(), (is_string() ? str : format()).c_str());
        case 'c':
            return vformat(f2.c_str(), static_cast<int>(n));
        default:   // no conversion: literal text ("%%" is one '%')
        {
            std::string text;                                // (not through printf: there is nothing to format)
            for(size_t i = 0; i < f2.size(); i++) {
                text += f2[i];
                if(f2[i] == '%' && i + 1 < f2.size() && f2[i + 1] == '%') i++;
            }
            return text;
        }
    }
}

std::string Value::shown(const std::string& fmt) const
{
    if(type != TagType::Float) return format(fmt);
    if(fmt.empty()) return number_text(shown_number(num));
    // ("%s", "%s rpm" - what a numeric display has without "decimals": the value itself, as above)
    std::string f2;
    if(safe_format(fmt, f2) == 's') return Value::string(number_text(shown_number(num))).format(fmt);
    return format(fmt);
}

std::optional<Value> Value::parse(TagType type, const std::string& text)
{
    switch(type) {
        case TagType::String:
            return Value::string(text);
        case TagType::Bool:
            if(iequals(text, "true") || iequals(text, "on") || iequals(text, "1")) return Value::number(1, type);
            if(iequals(text, "false") || iequals(text, "off") || iequals(text, "0")) return Value::number(0, type);
            return std::nullopt;
        default: {
            // the whole text, or nothing ("1.2.3" was 1.2, "12abc" was 12: util.hpp parse_number)
            const auto d = parse_number(text);
            if(!d) return std::nullopt;
            return Value::number(*d, type);
        }
    }
}

// ---------------------------------------------------------------- Tag

Tag::Tag(TagStore& store, std::string name, TagType type, bool has_limits, double min, double max)
    : store_(store), name_(std::move(name)), type_(type), has_limits_(has_limits), min_(min), max_(max)
{
    value_.type = type;
}

Value Tag::coerce(const Value& in, bool clamp) const
{
    Value out;
    out.type = type_;
    switch(type_) {
        case TagType::String:
            out.str = in.is_string() ? in.str : in.format();
            // One limit for every text, whoever writes it - a script, an OPC UA server, a driver (tag.hpp)
            if(out.str.size() > kTagStringMax) {
                size_t cut = kTagStringMax;
                while(cut > 0 && (static_cast<unsigned char>(out.str[cut]) & 0xC0) == 0x80) cut--;      // (not inside a UTF-8 character)
                if(!text_cut_said_.exchange(true))
                    HML_WARN("tag '%s': a text of %zu bytes is cut to %zu (a string tag holds %zu bytes at most)", name_.c_str(), out.str.size(), cut, kTagStringMax);
                out.str.resize(cut);
            }
            break;
        case TagType::Bool:
            if(in.is_string()) out.num = (iequals(in.str, "true") || std::atof(in.str.c_str()) != 0) ? 1 : 0;
            else out.num = in.num != 0 ? 1 : 0;
            break;
        case TagType::Int:
        case TagType::Float: {
            double n = in.as_number();
            if(has_limits_ && clamp) {
                if(n < min_) n = min_;
                if(n > max_) n = max_;
            }
            if(type_ == TagType::Int) n = static_cast<double>(std::llround(n));
            out.num = n;
            break;
        }
    }
    return out;
}

std::string Tag::outside_limits(double n) const
{
    if(!has_limits_ || type_ == TagType::String || type_ == TagType::Bool || (n >= min_ && n <= max_)) return "";
    return number_text(n) + " is outside " + number_text(min_) + " .. " + number_text(max_);
}

ValueFit Tag::fit(const Value& v, std::string* why) const
{
    auto no = [&](ValueFit f, const std::string& text) { if(why) *why = text; return f; };
    if(why) why->clear();
    if(type_ == TagType::String) return ValueFit::Ok;
    if(v.is_string()) return no(ValueFit::NotAValue, "\"" + v.str + "\" is not a " + (type_ == TagType::Bool ? "bool" : "number"));
    if(!std::isfinite(v.num)) return no(ValueFit::NotAValue, number_text(v.num) + " is not a number");
    if(type_ == TagType::Bool) return ValueFit::Ok;
    if(type_ == TagType::Int) {
        if(v.num != std::floor(v.num)) return no(ValueFit::NotWhole, number_text(v.num) + " is not a whole number");
        if(!(std::fabs(v.num) < 9.2e18)) return no(ValueFit::OutOfRange, number_text(v.num) + " is more than an int tag holds");
    }
    if(const std::string out = outside_limits(v.num); !out.empty()) return no(ValueFit::OutOfRange, out);
    return ValueFit::Ok;
}

std::optional<Value> Tag::from_text(const std::string& text, ValueFit* fit_out, std::string* why) const
{
    auto v = Value::parse(type_, text);
    ValueFit f = ValueFit::NotAValue;
    if(!v) { if(why) *why = "\"" + text + "\" is not a " + (type_ == TagType::Bool ? "bool" : "number"); }
    else f = fit(*v, why);
    // A whole number written out that a tag cannot hold as it is written: the numbers are doubles, whole ones are all
    // there up to 2^53 only - "9007199254740993" was written as 9007199254740992 without a word (review 5, Q10).
    if(f == ValueFit::Ok && type_ == TagType::Int && std::fabs(v->num) >= 9007199254740992.0) {
        std::string digits = text;
        digits.erase(0, digits.find_first_not_of(" \t\r\n"));
        digits.erase(digits.find_last_not_of(" \t\r\n") + 1);
        const bool neg = !digits.empty() && digits[0] == '-';
        if(!digits.empty() && (digits[0] == '-' || digits[0] == '+')) digits.erase(0, 1);
        digits.erase(0, std::min(digits.find_first_not_of('0'), digits.size() - 1));
        const std::string held = vformat("%.0f", std::fabs(v->num));
        if(!digits.empty() && digits.find_first_not_of("0123456789") == std::string::npos && digits != held) {
            f = ValueFit::OutOfRange;
            if(why) *why = std::string(neg ? "-" : "") + digits + " cannot be held as it is written: whole numbers are exact up to 9007199254740992 (2^53), the nearest one beyond is "
                           + (neg ? "-" : "") + held;
        }
    }
    if(fit_out) *fit_out = f;
    if(f != ValueFit::Ok) return std::nullopt;
    return v;
}

Value Tag::get() const
{
    std::lock_guard<std::mutex> lock(store_.mutex_);
    return value_;
}

Value Tag::get(int64_t* unix_us) const
{
    std::lock_guard<std::mutex> lock(store_.mutex_);
    if(unix_us) *unix_us = value_time_;
    return value_;
}

double Tag::get_number() const
{
    std::lock_guard<std::mutex> lock(store_.mutex_);
    return value_.as_number();
}

bool Tag::not_a_number(const Value& in)
{
    if(type_ != TagType::Bool && type_ != TagType::Int) return false;
    // (an int tag holds what a 64 bit integer does: beyond it llround gave an integer nobody chose)
    if(in.is_string() || (std::isfinite(in.num) && (type_ == TagType::Bool || std::fabs(in.num) < 9.2e18))) return false;
    if(!nan_reported_.exchange(true))
        HML_WARN("tag '%s' (%s): %s is not a number it can hold - not written, the tag keeps its value", name_.c_str(), type_name(type_), number_text(in.num).c_str());
    return true;
}

namespace {
thread_local int t_guard_pass = 0, t_release = 0, t_echo = 0;
std::atomic<uint64_t> s_stamp{ 0 };
}
bool in_held_release() { return t_release > 0; }
uint64_t next_stamp() { return ++s_stamp; }
HeldRelease::HeldRelease() { t_release++; }
HeldRelease::~HeldRelease() { t_release--; }
TagEcho::TagEcho() { t_echo++; }
TagEcho::~TagEcho() { t_echo--; }
TagGuardPass::TagGuardPass() { t_guard_pass++; }
TagGuardPass::~TagGuardPass() { t_guard_pass--; }
TagGuardSuspend::TagGuardSuspend() : was_(t_guard_pass) { t_guard_pass = 0; }
TagGuardSuspend::~TagGuardSuspend() { t_guard_pass += was_; }

void TagStore::set_guard(Guard g) { guard_ = std::move(g); }

bool Tag::refused(const void* source) const
{
    if(!guarded_ || t_guard_pass > 0) return false;
    return !store_.guard_ || !store_.guard_(*this, source);
}

// (not clamped to the limits any more: what is written for a person or the project was fitted by write_tag before -
// refused, or the nearest limit for a slider / inc / dec; the runtime's own writers write what they mean)
bool Tag::set(const Value& v, const void* source)
{
    if(refused(source) || not_a_number(v)) return false;
    return store(coerce(v, false), source);
}
bool Tag::set_if_changed(const Value& v, const void* source)
{
    if(refused(source) || not_a_number(v)) return false;
    return store(coerce(v, false), source, false, false);
}

bool Tag::waiting_for_device() const { return waiting(0); }
bool Tag::waiting(int depth) const
{
    if((device_fed_ && !device_seen_) || from_initial_) return true;
    if(depth >= 8) return false;
    for(const Tag* s : sources_) if(s->waiting(depth + 1)) return true;
    return false;
}

bool Tag::set_from_device(const Value& v, const void* source)
{
    if(refused(source)) return false;
    if(not_a_number(v)) return false;            // (the value is no better than none: the tag stays as it is)
    device_seen_ = true;
    device_refused_ = false;
    Value nv = coerce(v, false);
    bool numeric = type_ == TagType::Int || type_ == TagType::Float;
    if(numeric && has_limits_ && (nv.num < min_ || nv.num > max_) && !range_reported_.exchange(true)) {
        HML_WARN("tag '%s': the device holds %s, outside the tag's limits %s..%s (shown as it is; the limits only apply to "
                 "values written from the HMI)",
                 name_.c_str(), nv.format().c_str(), Value::number(min_).format().c_str(), Value::number(max_).format().c_str());
    }
    return store(std::move(nv), source, true);
}

bool Tag::store(Value nv, const void* source, bool from_device, bool command)
{
    std::lock_guard<std::mutex> lock(store_.mutex_);
    // A write of the HMI side (a button, a script, a transfer) that the drivers have not been told
    // yet: the value a device reports now is older than it. Taking it would put the old value
    // back and the write would never reach the device (the driver sees "its own" value at the
    // next dispatch and has nothing to send). Not a command(): it changed nothing - what the device reports is the value.
    const bool hmi_pending = (dirty_ && !last_from_device_) || (command_ && !cmd_detached_);
    if(from_device && hmi_pending && last_source_ != source) return false;
    if(from_device) {
        device_value_ = nv;
        device_source_ = source;
        device_stamp_ = next_stamp();
    }
    bool changed = (type_ == TagType::String) ? value_.str != nv.str : value_.num != nv.num;
    if(from_device || changed)
        value_time_ = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    if(changed) {
        value_ = std::move(nv);
        dirty_ = true;
        last_source_ = source;
        last_from_device_ = from_device;
    }
    // A write of the HMI side is a command for the device also when the tag held that value already (the PLC may hold
    // another one by now: a register its program clears, a value another panel changed since the last read). Not what
    // a widget "writes" while it is brought up to date with the tag, and nothing when no driver asked for it.
    bool commanded = false, again = false;
    if(!from_device) {
        if(command && command_subs_ && t_echo == 0) {
            command_ = commanded = true;
            cmd_detached_ = false;
            resync_ = Resync::None;                  // (a command() it supersedes waits for nothing any more)
            last_source_ = source;
            last_from_device_ = false;
            release_ = t_release > 0;
        }
        else if(changed) release_ = t_release > 0;
    }
    else if(resync_ == Resync::Handed) {
        // the first value the device reports after a command() was handed on: a widget the person moved shows it - when
        // it changed the tag, as every change; when it did not (the PLC refused, kept or limited it), here
        resync_ = Resync::None;
        if(!changed) again_ = again = true;
    }
    if(changed || commanded || again) store_.queue_change(this);
    return changed;
}

bool Tag::command(const Value& v, const void* source, bool only_change, Value* sent)
{
    if(refused(source) || not_a_number(v)) return false;
    Value nv = coerce(v, false);
    std::lock_guard<std::mutex> lock(store_.mutex_);
    // (a widget brought up to date with the tag "writes" what it shows: no command - as store())
    if(!command_subs_ || t_echo > 0) return false;
    // (only a change: of what the tag holds - or, while a command waits for the read after it, of that command: a transfer
    // that repeats sends a value once, not at every period until it is read)
    const Value& now = resync_ != Resync::None ? cmd_value_ : value_;
    if(only_change && (type_ == TagType::String ? now.str == nv.str : now.num == nv.num)) return false;
    if(sent) *sent = nv;
    cmd_value_ = std::move(nv);
    cmd_source_ = source;
    cmd_detached_ = true;
    command_ = true;
    release_ = t_release > 0;
    resync_ = Resync::Waiting;
    store_.queue_change(this);
    return true;
}

void Tag::show_again()
{
    std::lock_guard<std::mutex> lock(store_.mutex_);
    resync_ = Resync::None;
    again_ = true;
    store_.queue_change(this);
}

bool Tag::resync_pending() const
{
    std::lock_guard<std::mutex> lock(store_.mutex_);
    return resync_ != Resync::None;
}

bool Tag::device_read(const Value& v, const void* source, uint64_t after) const
{
    const Value want = coerce(v, false);
    std::lock_guard<std::mutex> lock(store_.mutex_);
    if(!source || device_source_ != source || device_stamp_ <= after) return false;
    return want.is_string() == device_value_.is_string() && (want.is_string() ? want.str == device_value_.str : want.num == device_value_.num);
}

void Tag::subscribe(SubGroup group, Callback cb, bool commands)
{
    std::lock_guard<std::mutex> lock(store_.mutex_);
    subs_.push_back({ group, std::move(cb), commands });
    if(commands) command_subs_ = true;
}

// ---------------------------------------------------------------- TagStore

Tag* TagStore::create(const std::string& name, TagType type, const Value* init, bool has_limits, double min, double max)
{
    if(name.empty()) return nullptr;
    if(Tag* existing = find(name)) {
        HML_WARN("tag '%s' defined twice, keeping the first", name.c_str());
        return existing;
    }
    std::unique_ptr<Tag> t(new Tag(*this, name, type, has_limits, min, max));
    if(init) t->value_ = t->coerce(*init);
    t->value_time_ = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::lock_guard<std::mutex> lock(mutex_);
    tags_.push_back(std::move(t));
    index_[name] = tags_.back().get();
    return tags_.back().get();
}

Tag* TagStore::find(const std::string& name) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = index_.find(name);
    return it == index_.end() ? nullptr : it->second;
}

size_t TagStore::count() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return tags_.size();
}

std::vector<Tag*> TagStore::all() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Tag*> out;
    out.reserve(tags_.size());
    for(const auto& t : tags_) out.push_back(t.get());
    return out;
}

void TagStore::on_pass_end(SubGroup group, std::function<void()> fn)
{
    pass_end_.emplace_back(group, std::move(fn));
}

void TagStore::unsubscribe_group(SubGroup group)
{
    pass_end_.erase(std::remove_if(pass_end_.begin(), pass_end_.end(), [group](const auto& h) { return h.first == group; }), pass_end_.end());
    std::lock_guard<std::mutex> lock(mutex_);
    for(auto& t : tags_) {
        auto& subs = t->subs_;
        subs.erase(std::remove_if(subs.begin(), subs.end(),
                                  [group](const Tag::Subscriber& s) { return s.group == group; }),
                   subs.end());
        t->command_subs_ = std::any_of(subs.begin(), subs.end(), [](const Tag::Subscriber& s) { return s.commands; });
        if(!t->command_subs_) {
            t->command_ = t->cmd_detached_ = false;
            t->resync_ = Tag::Resync::None;
        }
    }
}

void TagStore::queue_change(Tag* t)
{
    t->seq_ = ++seq_;
    if(!order_.empty() && order_.back().tag == t) { order_.back().seq = t->seq_; return; }      // (written again: a slider dragged)
    order_.push_back({ t, t->seq_, nullptr });
    // Writes that alternate between tags (a script's loop, a transfer that repeats) leave superseded entries behind:
    // thrown out when they are more than the tags (each tag has one entry that counts) - the order stays bounded.
    if(order_.size() > 2 * tags_.size() + 64) {
        order_.erase(std::remove_if(order_.begin(), order_.end(), [](const Pending& p) { return p.tag && !p.frozen && p.seq != p.tag->seq_; }), order_.end());
    }
}

void TagStore::post_in_order(Tag* barrier, std::function<void()> fn)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if(barrier && barrier->command_) {
        // the command waiting before the barrier stays where it is, with its value: the tag's slot is free for what
        // is written after the barrier
        for(auto it = order_.rbegin(); it != order_.rend(); ++it) {
            if(it->tag != barrier || it->frozen || it->seq != barrier->seq_) continue;
            it->frozen = true;
            it->cmd = barrier->cmd_detached_ ? barrier->cmd_value_ : barrier->value_;
            it->cmd_source = barrier->cmd_detached_ ? barrier->cmd_source_ : barrier->last_source_;
            it->release = barrier->release_;
            barrier->command_ = barrier->cmd_detached_ = false;
            break;
        }
    }
    Pending p{ nullptr, 0, std::make_shared<const std::function<void()>>(std::move(fn)) };
    order_.push_back(p);
}

void TagStore::dispatch(bool force_ui)
{
    // Snapshot under the lock, deliver outside of it (callbacks may write tags).
    if(force_ui) {
        // Every tag to the UI only, in the order of the tags (nothing is sent): what waits for the drivers is kept.
        size_t n;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            n = tags_.size();
        }
        for(size_t i = 0; i < n; i++) {
            Tag* t = nullptr;
            Value v;
            std::vector<Tag::Subscriber> subs;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if(i >= tags_.size()) break;
                t = tags_[i].get();
                v = t->value_;
                subs = t->subs_;
            }
            for(const auto& s : subs) if(s.group == SubGroup::UI) s.cb(*t, v, nullptr);
        }
        return;
    }
    passes_++;
    // The changes in the order they were made (order_), not in the order of the tags (issue #452 P8: "set sp, set go"
    // went out go first when go was listed before sp, and the PLC started on the old setpoint).
    uint64_t pass;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pass = ++dispatches_;
    }
    std::vector<Pending> later;          // written again after it was delivered in this dispatch: the next one
    for(;;) {
        Tag* t = nullptr;
        Value v;
        const void* src = nullptr;
        Value cv;                                // what the command subscribers get (the command's value: command())
        const void* csrc = nullptr;
        std::vector<Tag::Subscriber> subs;
        bool changed = false, release = false, cmd = false, again = false;
        std::shared_ptr<const std::function<void()>> run;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if(order_.empty()) {
                order_.assign(later.begin(), later.end());
                break;
            }
            const Pending p = order_.front();
            order_.pop_front();
            if(p.run) {
                // (a write before it went to the next dispatch: so does this, behind it)
                if(!later.empty()) { later.push_back(p); continue; }
                run = p.run;
            }
            else if(p.frozen) {
                // a command held by a barrier behind it (post_in_order): its own value - and, when the tag was not
                // written since, what else of the tag waits (a change for the screens)
                t = p.tag;
                if(t->visited_ == pass) { later.push_back(p); continue; }
                t->visited_ = pass;
                cmd = true;
                cv = p.cmd;
                csrc = p.cmd_source;
                release = p.release;
                if(t->resync_ == Tag::Resync::Waiting) t->resync_ = Tag::Resync::Handed;
                if(p.seq == t->seq_) {
                    changed = t->dirty_;
                    again = t->again_;
                    v = t->value_;
                    src = t->last_source_;
                    t->dirty_ = t->again_ = false;
                }
                subs = t->subs_;
            }
            else {
                t = p.tag;
                if(p.seq != t->seq_) continue;                       // superseded: the tag was written again after it
                if(!t->dirty_ && !t->command_ && !t->again_) continue;      // (a command nobody takes any more: unsubscribe_group)
                if(t->visited_ == pass) { later.push_back(p); continue; }
                t->visited_ = pass;
                changed = t->dirty_;
                cmd = t->command_;
                again = t->again_;
                release = t->release_;
                v = t->value_;
                src = t->last_source_;
                if(cmd) {
                    cv = t->cmd_detached_ ? t->cmd_value_ : t->value_;
                    csrc = t->cmd_detached_ ? t->cmd_source_ : t->last_source_;
                    // (handed on now: the next value its device reports is the read after it - Tag::store)
                    if(t->cmd_detached_ && t->resync_ == Tag::Resync::Waiting) t->resync_ = Tag::Resync::Handed;
                }
                t->dirty_ = t->command_ = t->release_ = t->again_ = t->cmd_detached_ = false;
                subs = t->subs_;
            }
        }
        if(run) { (*run)(); continue; }
        for(const auto& s : subs) {
            delivering_release_ = release;
            // a command (a write that changed nothing, or a command() that changes nothing) is for those who send
            // commands to a device only; show_again is for the screens only
            if(s.commands && cmd) s.cb(*t, cv, csrc);
            else if(changed) s.cb(*t, v, src);
            else if(again && s.group == SubGroup::UI) s.cb(*t, v, nullptr);
            delivering_release_ = false;
        }
    }
    for(size_t i = 0; i < pass_end_.size(); i++) pass_end_[i].second();
}

void TagStore::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    order_.clear();
    tags_.clear();
    index_.clear();
    pass_end_.clear();
    passes_ = 0;
}

TagStore& tags()
{
    static TagStore store;
    return store;
}

} // namespace hml
