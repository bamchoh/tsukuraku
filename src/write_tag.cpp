#include "write_tag.hpp"
#include <cmath>
#include "operation_log.hpp"
#include "sys_tags.hpp"
#include "util.hpp"

namespace hml {

const char* write_from_name(WriteFrom from)
{
    switch(from) {
        case WriteFrom::Widget: return "widget";
        case WriteFrom::Action: return "action";
        case WriteFrom::Release: return "release";
        case WriteFrom::PopupSet: return "popup";
        case WriteFrom::DateTime: return "date/time";
        case WriteFrom::Scanner: return "scanner";
        case WriteFrom::Monitor: return "tag monitor";
        default: return "schedule";
    }
}

namespace {

bool same_value(const Value& a, const Value& b) { return a.is_string() == b.is_string() && (a.is_string() ? a.str == b.str : a.num == b.num); }

// (the operation log's words for a value that was refused: as the red note of a field says it)
const char* fit_text(ValueFit f)
{
    switch(f) {
        case ValueFit::NotWhole: return "whole numbers only";
        case ValueFit::OutOfRange: return "out of range";
        default: return "not a number";
    }
}

Driver* driver_named(const std::string& name)
{
    if(name.empty()) return nullptr;
    for(Driver* d : drivers().all()) if(d->name() == name) return d;
    return nullptr;
}

} // namespace

WriteResult write_tag(Tag& tag, const WriteInput& in, const WriteOrigin& origin)
{
    WriteResult r;
    OperationLog& oplog = operation_log();
    const char* kind = origin.from == WriteFrom::Monitor ? "monitor" : "write";
    const Value before = tag.get();
    auto shown = [&](const Value& v) { return origin.secret ? std::string("***") : v.format(); };
    // A refusal at steps 2 - 5: the tag stays as it is; said in the log, once in the operation log, and once on the
    // screen - the "Not sent" sign, or the entry's red note at the field it was typed into
    auto refuse = [&](WriteStep step, WriteProblem problem, const std::string& why, const char* short_why) {
        r.step = step;
        r.problem = problem;
        // (a secret value - a password, a scanned code that may be a badge's number - is not in the reason either: what
        // was wrong with it, without it - review 4)
        if(!(origin.secret && step == WriteStep::Value)) r.why = why;
        else if(r.fit == ValueFit::NotWhole) r.why = "the value given is not a whole number";
        else if(r.fit == ValueFit::OutOfRange) r.why = "the value given is outside the limits of the tag";
        else r.why = std::string("the value given is not a value for a tag of type ") + type_name(tag.type());
        HML_WARN("%s: '%s' is not written: %s", write_from_name(origin.from), tag.name().c_str(), r.why.c_str());
        if(!(step == WriteStep::Value && origin.field_note)) write_notice_post(tag.device_driver(), tag.name(), problem);
        if(oplog.enabled()) oplog.record(kind, tag.name(), shown(before), std::string("(not written: ") + short_why + ")");
        return r;
    };

    // 2 TAG: one rule for the system tags
    if(tag.guarded()) {
        if(tag.guard_refuses(origin.source))
            return refuse(WriteStep::Tag, WriteProblem::NotWritable, "a field of the system settings: it is typed on its page only", "not writable");
    }
    else if(hml_runtime_owned_tag(tag.name()))
        return refuse(WriteStep::Tag, WriteProblem::NotWritable, "it is reported by the runtime", "not writable");

    // 3 VALUE: parsed and fitted - refused, or (a slider, an arc, inc / dec) the nearest limit
    Value v = in.value;
    if(in.fit == WriteInput::Fit::Clamp) {
        if(!std::isfinite(v.num)) {
            r.fit = ValueFit::NotAValue;
            return refuse(WriteStep::Value, WriteProblem::BadValue, number_text(v.num) + " is not a number", fit_text(r.fit));
        }
        double lo = 0, hi = 0;
        if(tag.limits(lo, hi) && (tag.type() == TagType::Int || tag.type() == TagType::Float)) v.num = std::min(std::max(v.num, lo), hi);
    }
    else {
        std::string why;
        if(v.is_string() && tag.type() != TagType::String) {
            auto parsed = tag.from_text(v.str, &r.fit, &why);       // ("1" for an int tag, "on" for a bool: a value of the project's JSON)
            if(parsed) v = *parsed;
        }
        else r.fit = tag.fit(v, &why);
        if(r.fit != ValueFit::Ok) return refuse(WriteStep::Value, WriteProblem::BadValue, why, fit_text(r.fit));
    }

    // 4 ROUTE: the row of the driver that writes the tag
    Driver* d = driver_named(tag.device_driver());
    if(d && !d->parked())
        if(const auto problem = d->write_route(tag))
            return refuse(WriteStep::Route, *problem,
                          vformat("'%s' does not write it (%s)", d->name().c_str(), write_problem_text(*problem)), write_problem_text(*problem));

    // 5 LINK: the driver takes writes now - connected, and its device read once since (one meaning of "offline")
    if(d && d->link_state() != -1 && !d->takes_writes())
        return refuse(WriteStep::Link, WriteProblem::NotConnected,
                      d->link_state() == 1 ? vformat("'%s' has not read its device yet", d->name().c_str()) : vformat("no connection to '%s'", d->name().c_str()),
                      "no connection");

    // 6 COMMIT: the only place the tag changes. A write to a device is in the operation log also when the tag held the
    // value already: it was sent (a "set 1" the PLC got was not in it - #452 BUG-8).
    tag.set(v, origin.source);
    const Value after = tag.get();
    r.changed = !same_value(before, after);
    if(oplog.enabled() && (r.changed || d)) oplog.record(kind, tag.name(), shown(before), shown(after));
    // 7 RESULT: the driver's answer comes back on its own (Driver::write_done -> the "Not sent" sign)
    return r;
}

} // namespace hml
