// The one way a tag is written on behalf of somebody (issue #452, "one write pipeline").
//
// Every entry that writes a tag for a person or for the project calls write_tag(); the tag changes there and nowhere
// else, after every check that could keep the value from the device. A PLC tag shows only what was read from the PLC
// (#483): a write of a tag its device reads goes to the device, and the tag changes at the next read. Before, the tag changed first (the screen showed
// it) and the driver decided afterwards whether it could send it - so each entry kept its own copy of "would the driver
// refuse?", and some had none: the screen showed values that never reached the PLC.
//
//   1 WHO     the level of the person - checked by the entry where the touch is, at press time (Ui: on_access_press,
//             denied, operable); a held button's release runs whoever is logged in by then. The origin says who it was.
//   2 TAG     one rule for the system tags: a field of a system settings page (Tag::guarded) is written by a person on
//             that page only (the store's guard says); any other tag the runtime reports (sys_tags.hpp
//             hml_runtime_owned_tag: sys.screen, sys.alarm.* ...) is written by nobody.
//   3 VALUE   parsed (a text for a number / bool tag: Tag::from_text) and fitted (Tag::fit: whole, limits, a number):
//             what does not fit is refused. Only a slider / an arc and inc / dec take the nearest limit (Fit::Clamp).
//   4 ROUTE   the driver that writes the tag (Tag::write_driver; not running: refused as step 5) is asked: does a row of its map write it
//             (Driver::write_route: "ro", a bit of a word, outside "write_ranges"), and does its address hold the value
//             (the row's type, scale, length, BCD, the type the PLC said - the driver's encode, the one it sends with)?
//   5 LINK    does that driver take writes now (Driver::takes_writes: connected, and its device read once since)?
//             (a start script, --set before the device was read since the start: said in the log, without the sign)
//   6 COMMIT  a tag its device READS (a "ro" / "rw" row, a node of the OPC UA client): the value is handed to that
//             device only (Tag::command: in the order of the writes, the OFF of a held button marked) - the tag keeps
//             the value read last and changes at the next read; the screens, alarms, the data log and the scripts see
//             read values only (a script reads its own write back until its run ends: script.cpp run_writes,
//             outside the tag), and a widget the person moved shows the tag again once the read after it (or the
//             refusal, no answer, the drop) is known (Tag::show_again). Any other tag - "wo" (nothing reads it back),
//             a tag of the HMI, an MQTT subscribe - is set (Tag::set: a command for the drivers that write it).
//             One line in the operation log (the value written); a refusal at 2 - 5
//             is one line too, and one notice: the "Not sent" sign (write_notice_post) - or, for a value typed into a
//             field, the field's own red note (the entry shows it: it knows the field's units).
//             inc / dec / toggle of a tag its device reads and writes (#531): not a value - the request goes to the
//             device's queue at the place of the press in the order of the writes (TagStore::post_in_order), and the
//             driver reads, computes and writes it there (Driver::read_modify_write). The operation log has "+1" /
//             "-1" / "toggle" for it.
//   7 RESULT  what the device answers comes back through the driver (Driver::write_done -> the "Not sent" sign; the
//             OFF of a held button that is not sent - here or there, for any reason - keeps its sign until the tag is
//             sent or read at that value: rule A, driver.hpp WriteNotice).
//
// From the network (an MQTT message on a subscribed topic, a write of an OPC UA client): outside access - who is the
// peer (the broker's / the server's own checks before: a topic subscribed by name, the access of the node, security),
// steps 2 - 6 as for everybody, but a refusal is not said here: no operation-log line and no "Not sent" sign (the
// person at the panel did nothing), the caller answers the peer (an OPC UA status code) or says it in the log. They do
// not call write_tag from their own thread: they queue the write (network_writes.hpp), and the UI thread writes it.
// write_tag is the UI thread's only.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include "driver.hpp"
#include "tag.hpp"

namespace hml {

// Who writes. Only the entries that moved to write_tag are here (the others still write on their own - the order in
// which they move: issue #452).
enum class WriteFrom {
    Widget,      // a widget bound to the tag that writes it back: text field, slider, arc, dropdown, roller, checkbox, switch, radio
    Action,      // set / toggle / inc / dec of a widget's event (on_click, on_press, on_change ...)
    Release,     // the same in "on_release" - also when the held widget was taken away (HeldRelease, tag.hpp)
    PopupSet,    // the "set" of a popup action
    DateTime,    // a date / time widget
    Program,     // the actions of a schedule, or the "on_scan" of a scanner: nobody touched (Ui::run_actions)
    Scanner,     // the scanner's "tag": the code that was scanned
    Monitor,     // System > Tags (the operation log says "monitor")
    Recipe,      // a recipe written: every item checked first (write_check), then written; one operation-log line per recipe
    Transfer,    // a transfer between devices: no operation-log line, only a change is committed (Tag::set_if_changed)
    Script,      // a Lua script (tag.x = v): no operation-log line per tag - the action that ran it has its "script" line
    CommandLine, // --set tag=value of a normal start (not of --check: a picture of a state, nothing is written)
    Mqtt,        // a message on a subscribed MQTT topic (queued by the driver's thread): a refusal is in the log, once per topic
    OpcUa,       // a write of an OPC UA client to a node of the server (queued by the server's thread): a refusal is a Bad status
};
// From the network (Mqtt, OpcUa): not a person, nothing on the screen or in the operation log - the peer is answered
bool write_from_network(WriteFrom from);
const char* write_from_name(WriteFrom from);

struct WriteOrigin {
    WriteFrom   from = WriteFrom::Action;
    const void* source = nullptr;      // the write's source in the tag store (a binding ignores its own echo)
    bool        secret = false;        // a password field, a scanned code: "***" for the values in the operation log, and
                                       // a refused value is not in the reason the system log gives
    bool        field_note = false;    // a refused value is said by the entry, at its field (else: the "Not sent" sign)
};

struct WriteInput {
    enum class Fit { Exact, Clamp };
    // inc / dec / toggle (#531): the value is computed from the tag's - for a tag its device reads and writes, from what
    // the device holds when the request's turn comes: read, computed, written (Driver::read_modify_write: one request of
    // the driver's queue, in the order of the writes). A tag the device does not read back ("wo") or does not write (an
    // MQTT subscribe) is refused - nothing is counted from an old value. A tag of the HMI: computed from what it holds.
    enum class Op { Value, Toggle, Add };
    Value value;
    Fit   fit = Fit::Exact;            // Clamp: the nearest limit is written (a slider, an arc, inc / dec)
    Op    op = Op::Value;
    double by = 0;                     // (Add) inc: + by, dec: - by
    static WriteInput exact(Value v) { WriteInput w; w.value = std::move(v); return w; }
    static WriteInput clamped(double n) { WriteInput w; w.value = Value::number(n); w.fit = Fit::Clamp; return w; }
    static WriteInput toggle() { WriteInput w; w.op = Op::Toggle; return w; }
    static WriteInput add(double by) { WriteInput w; w.op = Op::Add; w.by = by; w.fit = Fit::Clamp; return w; }
};

// Where a write stopped (None: it was committed)
enum class WriteStep { None, Tag, Value, Route, Link };

struct WriteResult {
    WriteStep    step = WriteStep::None;
    WriteProblem problem = WriteProblem::NotWritable;   // (Tag, Route, Link)
    ValueFit     fit = ValueFit::Ok;                    // (Value)
    std::string  why;                                   // in English, for the log
    bool         not_read = false;                      // (Link) connected, but the device not read yet since
    bool         changed = false;                       // (committed) the tag holds another value now
    bool         written = false;                       // (committed) set, or handed to the device (a transfer: a change only)
    Value        value;                                 // (committed) the value written - for a tag its device reads, not
                                                        // what the tag shows until the next read (#483). An inc / dec /
                                                        // toggle handed to the device: the tag's value (the new one is
                                                        // computed when the device is read)
    bool         rmw = false;                           // (committed) handed to the device as a read-modify-write
    bool         commanded = false;                     // (committed) `value` was handed to the tag's device without
                                                        // changing the tag (Tag::command: a tag its device reads) - the
                                                        // tag shows it only after the next read (a script's run_writes)
    bool ok() const { return step == WriteStep::None; }
};

// Writes `in` to `tag` for `origin` - steps 2 to 6 above. UI thread only (from the network too: network_writes.hpp).
// Refused: the tag is as it was.
WriteResult write_tag(Tag& tag, const WriteInput& in, const WriteOrigin& origin);

// An inc / dec / toggle of the tag waits in its driver's queue or is on the wire (Driver::rmw_waiting): a held button's
// repeat ("on_long_press_repeat") does not send the next one meanwhile (Q7-2). UI thread.
bool rmw_waiting(const Tag& tag);

// Steps 2 to 5 only: would write_tag write it now? Nothing is changed, logged or shown - the caller says a refusal (a
// recipe: all items or none; a transfer: waits for the start window without a sign).
WriteResult write_check(const Tag& tag, const WriteInput& in, const WriteOrigin& origin);

// A scenario (--test, scenario.hpp): the tags of the PLCs are memory. A write of such a tag is asked of the driver
// `find` gives for its name - made from the project, never started - as at a real start (step 4: a "ro" row, a row
// outside "write_ranges", a value its address does not hold are refused with the driver's own words); what it takes
// goes into the tag at once, as if the PLC had been read back (inc / dec / toggle counted from what the tag holds).
// Steps 5 (the link) and the driver's queue are left out: nothing connects. nullptr: off. UI thread.
using WriteMemory = std::function<const Driver*(const std::string& driver)>;
void set_write_memory(WriteMemory find);

} // namespace hml
