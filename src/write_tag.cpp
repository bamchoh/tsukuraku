#include "write_tag.hpp"
#include <cmath>
#include "comm_watch.hpp"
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
        case WriteFrom::Recipe: return "recipe";
        case WriteFrom::Transfer: return "transfer";
        case WriteFrom::Script: return "script";
        case WriteFrom::CommandLine: return "--set";
        case WriteFrom::Mqtt: return "mqtt";
        case WriteFrom::OpcUa: return "opcua";
        default: return "schedule";
    }
}

bool write_from_network(WriteFrom from) { return from == WriteFrom::Mqtt || from == WriteFrom::OpcUa; }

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

// (the UI thread's, as write_tag: the network's writes come through network_writes.hpp - no driver is stopped meanwhile)
Driver* driver_named(const std::string& name)
{
    if(name.empty()) return nullptr;
    for(Driver* d : drivers().all()) if(d->name() == name) return d;
    return nullptr;
}

// A start script, --set: what they write to a device before its driver read it since the start does not go to it
// (driver.hpp) - the rule of the start, said in the log as before, without the "Not sent" sign: nothing failed, and a
// person who sees the sign at every start learns to overlook it.
bool at_start(const WriteOrigin& origin, const Driver* d)
{
    return d && (origin.from == WriteFrom::Script || origin.from == WriteFrom::CommandLine) && !d->read_since_start();
}

// Step 6: the tag's device reads it (a "ro" / "rw" row, the OPC UA client's node - not "wo"): the value is a command for
// the device only, the tag shows what is read (#483: a PLC tag shows only what was read from the PLC). Else - a tag the
// device does not read back ("wo"), a tag of the HMI, an MQTT subscribe (the broker's value; a write stays in the HMI) -
// the tag is set. *after: the value written (for the operation log). False: nothing was written or handed on (a
// transfer's value the tag holds already).
bool commit(Tag& tag, const Value& v, const WriteInput& in, const WriteOrigin& origin, const Driver* d, Value& after, bool& changed, bool& rmw,
            bool& commanded)
{
    const bool only_change = origin.from == WriteFrom::Transfer;
    changed = false;
    rmw = false;
    commanded = false;
    if(d && tag.device()->reads && in.op != WriteInput::Op::Value) {
        // inc / dec / toggle (#531): to the device's queue at the place of this press in the order of the writes - behind a
        // "set" made before it in this pass (the store delivers that first, with its value: a barrier), never merged. The driver is looked up again
        // then (it may have been started anew between).
        rmw = true;
        after = tag.get();
        const std::string name = d->name();
        const Driver::Rmw op{ in.op == WriteInput::Op::Toggle, in.by };
        Tag* t = &tag;
        tags().post_in_order(t, [name, t, op] {
            Driver* drv = driver_named(name);
            if(!drv) { t->show_again(); write_notice_post(name, t->name(), WriteProblem::NotConnected); return; }
            drv->read_modify_write(*t, op);
        });
        return true;
    }
    if(d && tag.device()->reads) {
        after = tag.coerced(v);
        commanded = tag.command(v, origin.source, only_change);
        return commanded;
    }
    const Value before = tag.get();
    if(only_change) tag.set_if_changed(v, origin.source);
    else tag.set(v, origin.source);
    after = tag.get();
    changed = !same_value(before, after);
    return changed || !only_change;
}

} // namespace

static WriteMemory s_memory;               // (--test: the PLCs' tags are memory - set_write_memory)

void set_write_memory(WriteMemory find) { s_memory = std::move(find); }

bool rmw_waiting(const Tag& tag)
{
    const Driver* d = driver_named(tag.write_driver());
    return d && d->rmw_waiting(tag);
}

namespace {

// Steps 2 - 5: where a write of `in` stops (r.step), or the value to commit (`out`) and the driver it goes to (`d`)
WriteResult check(const Tag& tag, const WriteInput& in, const WriteOrigin& origin, Value& out, Driver*& d)
{
    WriteResult r;
    auto refuse = [&](WriteStep step, WriteProblem problem, const std::string& why) {
        r.step = step;
        r.problem = problem;
        // (a secret value - a password, a scanned code that may be a badge's number - is not in the reason either: what
        // was wrong with it, without it - review 4)
        if(!(origin.secret && (step == WriteStep::Value || problem == WriteProblem::DoesNotFit))) r.why = why;
        else if(problem == WriteProblem::DoesNotFit) r.why = "the value given does not fit the address of the device";
        else if(r.fit == ValueFit::NotWhole) r.why = "the value given is not a whole number";
        else if(r.fit == ValueFit::OutOfRange) r.why = "the value given is outside the limits of the tag";
        else r.why = std::string("the value given is not a value for a tag of type ") + type_name(tag.type());
        return r;
    };

    // 2 TAG: one rule for the system tags
    if(tag.guarded()) {
        // (from the network: never a person on that page - asked before the guard, which takes the UI thread while a
        // person touches a system screen for that person; the network's writes run on the UI thread: network_writes.hpp)
        if(write_from_network(origin.from) || tag.guard_refuses(origin.source))
            return refuse(WriteStep::Tag, WriteProblem::NotWritable, "a field of the system settings: it is typed on its page only");
    }
    else if(hml_runtime_owned_tag(tag.name()))
        return refuse(WriteStep::Tag, WriteProblem::NotWritable, "it is reported by the runtime");

    // 3 VALUE: parsed and fitted - refused, or (a slider, an arc, inc / dec) the nearest limit. inc / dec / toggle (#531):
    // of a tag its device reads and writes, computed when the device is read (commit) - of a tag of the HMI, from what it
    // holds; of a tag the device does not read back ("wo") or does not write (an MQTT subscribe), refused: the new value
    // would be counted from an old one.
    Value v = in.value;
    const auto dev = tag.device();
    const bool rmw = in.op != WriteInput::Op::Value && !dev->name.empty();
    if(rmw && !(dev->writes && dev->reads))
        return refuse(WriteStep::Route, WriteProblem::NotWritable,
                      dev->writes ? "inc / dec / toggle: its device does not read it back (\"wo\"), and the new value is not counted from an old one"
                                  : "inc / dec / toggle: its value comes from an MQTT broker (subscribe) - nothing writes it to a device");
    // (--test: the device is memory - the tag holds what the PLC would; inc / dec / toggle are counted from it)
    const bool device_rmw = rmw && !s_memory;
    if(in.op == WriteInput::Op::Toggle && !device_rmw) v = Value::number(tag.get_number() != 0 ? 0 : 1);
    else if(in.op == WriteInput::Op::Add && !device_rmw) v = Value::number(tag.get_number() + in.by);
    if(device_rmw) v = tag.get();                                 // (a stand-in for the route's question: the device's value counts)
    else if(in.fit == WriteInput::Fit::Clamp) {
        if(!std::isfinite(v.num)) {
            r.fit = ValueFit::NotAValue;
            return refuse(WriteStep::Value, WriteProblem::BadValue, number_text(v.num) + " is not a number");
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
        if(r.fit != ValueFit::Ok) return refuse(WriteStep::Value, WriteProblem::BadValue, why);
    }

    // 4 ROUTE: the row of the driver that writes the tag - and does its address hold the value (the driver's own encode)
    const std::string writer = tag.write_driver();
    if(s_memory && !writer.empty()) {
        // (--test: the driver made from the project answers as at a real start; the value goes into the tag - commit
        // without a driver)
        const Driver* m = s_memory(writer);
        if(!m) return refuse(WriteStep::Link, WriteProblem::NotConnected, vformat("no connection to '%s' (not running)", writer.c_str()));
        if(rmw && !m->does_rmw())
            return refuse(WriteStep::Route, WriteProblem::NotWritable, vformat("'%s' does not read a value for inc / dec / toggle", m->name().c_str()));
        std::string misfit;
        if(const auto problem = m->write_route(tag, v, &misfit)) {
            if(*problem == WriteProblem::DoesNotFit || !misfit.empty())
                return refuse(WriteStep::Route, *problem, vformat("'%s' cannot write it: %s", m->name().c_str(), misfit.empty() ? write_problem_text(*problem) : misfit.c_str()));
            return refuse(WriteStep::Route, *problem, vformat("'%s' does not write it (%s)", m->name().c_str(), write_problem_text(*problem)));
        }
        d = nullptr;
        out = v;
        return r;
    }
    d = driver_named(writer);
    // (the project gives the tag to a PLC driver that is not running: not started yet - a load, a reload, Driver Apply,
    // while an MQTT or OPC UA server driver started before it takes messages - or it failed to start. Nothing can
    // reach the PLC: the tag must not show the value as if it had)
    if(!d && !writer.empty())
        return refuse(WriteStep::Link, WriteProblem::NotConnected, vformat("no connection to '%s' (not running)", writer.c_str()));
    if(rmw && d && !d->does_rmw())
        return refuse(WriteStep::Route, WriteProblem::NotWritable, vformat("'%s' does not read a value for inc / dec / toggle", d->name().c_str()));
    if(d && !d->parked()) {
        std::string misfit;
        if(const auto problem = d->write_route(tag, v, &misfit)) {
            // (a reason the driver gives: what does not fit, a unit that does not answer - "unit 2 does not answer")
            if(*problem == WriteProblem::DoesNotFit || !misfit.empty())
                return refuse(WriteStep::Route, *problem, vformat("'%s' cannot write it: %s", d->name().c_str(), misfit.empty() ? write_problem_text(*problem) : misfit.c_str()));
            return refuse(WriteStep::Route, *problem, vformat("'%s' does not write it (%s)", d->name().c_str(), write_problem_text(*problem)));
        }
    }

    // 5 LINK: the driver takes writes now - connected, and its device read once since (one meaning of "offline").
    // "-1: no connection to lose" (Driver::link_state) is a simulation's or a server's. A driver of a PLC type always has
    // one: if its link says -1, it is not what it says (a driver not made completely, or memory that is no driver any
    // more - the race of #475, when the network threads wrote), and nothing it is given reaches the PLC: refused as not
    // connected.
    // (connected, the device not read yet: its lamp is on - the sign says "not read yet", not "no connection"; review of
    // #474, Q3-6)
    const bool linked = d && (d->link_state() != -1 || plc_driver_type(d->type()));
    const WriteProblem away = linked && d->link_state() == 1 ? WriteProblem::NotReadYet : WriteProblem::NotConnected;
    if(linked && !d->takes_writes() && at_start(origin, d))
        return refuse(WriteStep::Link, away,
                      vformat("'%s' has not read its device since the start: what is written before does not go to it", d->name().c_str()));
    if(linked && !d->takes_writes()) {
        r.not_read = d->link_state() == 1;
        return refuse(WriteStep::Link, away,
                      d->link_state() == 1 ? vformat("'%s' has not read its device yet", d->name().c_str()) : vformat("no connection to '%s'", d->name().c_str()));
    }
    // 5b SOURCES (#749): a script's value for a tag of a device that is made "from" others - not while one of them is not
    // current (no connection, not read on it yet, no value, old): it would be computed from a value that is not the
    // device's now - after a reconnect, before the first read. The device keeps what it was given last, as without a
    // connection; the next run after they are current writes. Only what "from" names: a tag without it is written.
    if(origin.from == WriteFrom::Script && !writer.empty())
        for(const Tag* s : tag.sources())
            if(!tag_current(*s))
                return refuse(WriteStep::Link, WriteProblem::SourcesOld,
                              vformat("it is made from '%s' (\"from\"), whose value is not current - no connection, not read yet, no value or old", s->name().c_str()));
    out = v;
    return r;
}

} // namespace

WriteResult write_check(const Tag& tag, const WriteInput& in, const WriteOrigin& origin)
{
    Value v;
    Driver* d = nullptr;
    return check(tag, in, origin, v, d);
}

WriteResult write_tag(Tag& tag, const WriteInput& in, const WriteOrigin& origin)
{
    Value v;
    Driver* d = nullptr;
    if(write_from_network(origin.from)) {
        // the network's: steps 2 - 6 without a word - the poster answers the peer (network_writes.hpp: taken from its
        // queue here, on the UI thread)
        WriteResult r = check(tag, in, origin, v, d);
        if(!r.ok()) return r;
        r.written = commit(tag, v, in, origin, d, r.value, r.changed, r.rmw, r.commanded);
        return r;
    }
    OperationLog& oplog = operation_log();
    const char* kind = origin.from == WriteFrom::Monitor ? "monitor" : "write";
    // (a recipe has a line of its own, one per recipe; a transfer is nobody's write; a script's run is the action's
    // "script" line, or nobody's (a timer, a tag change): none of them has a line per tag)
    const bool logged = oplog.enabled() && origin.from != WriteFrom::Recipe && origin.from != WriteFrom::Transfer && origin.from != WriteFrom::Script;
    const Value before = tag.get();
    auto shown = [&](const Value& v) { return origin.secret ? std::string("***") : v.format(); };
    WriteResult r = check(tag, in, origin, v, d);
    // A refusal at steps 2 - 5: the tag stays as it is; said in the log, once in the operation log, and once on the
    // screen - the "Not sent" sign, or the entry's red note at the field it was typed into
    if(!r.ok()) {
        HML_WARN("%s: '%s' is not written: %s", write_from_name(origin.from), tag.name().c_str(), r.why.c_str());
        if(in_held_release() && !tag.write_driver().empty()) {
            // The OFF of a held button to a device, not sent - for any reason (rule A: nothing is sent later; the person
            // decides, so the sign stays until the tag is sent or read at that value - driver.hpp WriteNotice). The
            // window after a (re)connect before the device was read is one such reason: the PLC may hold the ON.
            std::optional<Value> want;
            if(!in.value.is_string() || tag.type() == TagType::String) want = in.value;
            else want = tag.from_text(in.value.str);
            if(want) write_notice_release(tag.write_driver(), tag.name(), r.problem, *want, d ? d : driver_named(tag.write_driver()));
            else write_notice_post(tag.write_driver(), tag.name(), r.problem, true);
            HML_WARN("%s: '%s' is the release of a held button: it is not sent later - the screen says so until the tag is written "
                     "or read at that value (the device may still hold the ON)", write_from_name(origin.from), tag.name().c_str());
        }
        // (old sources: the sign says already that their device is away or old - a second line for each tag made from them
        // says nothing new)
        else if(!(r.step == WriteStep::Value && origin.field_note) && !(r.step == WriteStep::Link && at_start(origin, d)) && r.problem != WriteProblem::SourcesOld)
            write_notice_post(tag.write_driver(), tag.name(), r.problem);
        // (the link step: "no connection", or "not read yet" - connected, the device not read on it yet: #483, Q4-8)
        const char* short_why = r.step == WriteStep::Value ? fit_text(r.fit) : write_problem_text(r.problem);
        if(logged) oplog.record(kind, tag.name(), shown(before), std::string("(not written: ") + short_why + ")");
        return r;
    }

    // 6 COMMIT: the only place a write changes a tag - or, for a tag its device reads, the value is handed to the device
    // and the tag changes at the next read (commit). A write to a device is in the operation log also when the tag held
    // the value already: it was sent (a "set 1" the PLC got was not in it - #452 BUG-8) - "before" is what the tag
    // showed, "after" what was written. A transfer commits a change only.
    r.written = commit(tag, v, in, origin, d, r.value, r.changed, r.rmw, r.commanded);
    // (inc / dec / toggle handed to the device: what it writes is computed there - "+1", "-1", "toggle")
    const std::string after = !r.rmw ? shown(r.value) : in.op == WriteInput::Op::Toggle ? std::string("toggle") : (in.by < 0 ? "" : "+") + number_text(in.by);
    if(logged && (r.changed || d)) oplog.record(kind, tag.name(), shown(before), after);
    // 7 RESULT: the driver's answer comes back on its own (Driver::write_done -> the "Not sent" sign)
    return r;
}

} // namespace hml
