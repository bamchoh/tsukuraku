// What a project can do beyond drawing screens - found by reading its files, nothing is started.
//
// A project is a program: it can write to a PLC, send data to other machines, open ports and
// run scripts on its own. Before a project that somebody else made is run, the person who runs
// it should see that list (`hml_runtime <project> --capabilities`, the designer, the device
// when a project arrives). The list is deliberately coarse: it says what the project is able
// to do, not what it will do.
//
//   devices    the PLCs and servers it writes values to (a driver with rows that are not read-only)
//   sends      where it sends data on its own: mail, uploads of the logs, an MQTT broker
//   listens    the ports it opens for others: OPC UA server, VNC
//   automatic  what runs without anybody pressing a button: scripts, schedules, transfers
//   access     who may operate the device: the users (no PIN is shown), the level the system settings ask for,
//              how the login is guarded (access.hpp)
//
// The fingerprint is a hash of the list: the same list, the same fingerprint. Whoever has
// agreed to one list is asked again only when the list changes - not for every edit of a screen.
//
// No dependency on LVGL or the rest of the runtime.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "access.hpp"
#include "jsonutil.hpp"

namespace hml {

struct ProjectCapabilities {
    std::vector<std::string> devices, sends, listens, automatic;
    // A project.local.json in the folder with remote viewing (VNC) that this device did not set - the file came with
    // the folder: said here (it is not used), with what else the file sets. Part of the fingerprint when there is one.
    std::vector<std::string> local;
    // The code the project runs (its scripts, script files, the scripts of its buttons): part of the fingerprint, so
    // a project whose script does something else is asked about again even when the list above reads the same
    std::string code;
    // Where it writes: the writable rows of each device driver (their addresses), its "write_ranges" and
    // "allow_system_write". Part of the fingerprint: a project that writes to other addresses, or anywhere, is asked
    // about again even when the list reads the same (review 3 SAF-7: "can write 7 of 7 values" hid D100 becoming D0).
    json writes = json::array();
    // All the settings of what writes, sends, listens or runs by itself: every driver that is started (its unit, its
    // topics, its node ids ...), the schedules, the transfers, the scanner, mail, uploads, remote viewing, and the
    // limits of the tags the drivers speak of. Part of the fingerprint: the list above is short on purpose, and what
    // it leaves out must not be what was changed (review 4 SEC11).
    json settings = json::object();
    // Who may do what on the device (access.hpp): the "users" and "system_access" of the project as they are written.
    // NOT part of the fingerprint - it is not a question of what was agreed to once, but of what changes on this
    // device: whoever installs the project compares access() with that of the project that runs (access_changes)
    // and asks the operator when somebody gets more than they had. Never printed (it holds the PINs of the file).
    json access_source = json::object();
    // local_users: "users" of the device's project.local.json - a list edited on the device replaces the project's.
    ProjectAccess access(const json* local_users = nullptr) const { return ProjectAccess::of(access_source, local_users); }

    bool empty() const { return devices.empty() && sends.empty() && listens.empty() && automatic.empty(); }
    // Values can reach a device without anybody at the screen: it writes to one, and something runs by itself.
    bool unattended_writes() const { return !devices.empty() && !automatic.empty(); }
    json        to_json() const;
    std::string fingerprint() const;                 // 64 hex digits
    std::string text() const;                        // for a person: sections, one line per item
    std::string brief() const;                       // a few lines, for a question on a small screen
};

// root: project.json. dir: the folder of the project, to look into its screens for scripts
// that buttons run ("" = the screens are not looked at).
ProjectCapabilities project_capabilities(const json& root, const std::string& dir = "");
// Every action in a piece of a project - a screen, a schedule's "do", the scanner's "on_scan", anything: each object
// with an "action" - with its name in small letters, as the runtime compares it ("Script" is "script").
void for_each_action(const json& piece, const std::function<void(const std::string& kind, const json& action)>& fn);
// The text of a script file of the project (scripts[].file). The runtime runs what this gives, and the fingerprint
// hashes what this gives: a name that is not one inside the project folder is neither run nor read.
enum class ScriptFile { Ok, Outside, Unreadable };
ScriptFile project_script_text(const std::string& dir, const std::string& file, std::string& text);
// What installing `next` over the project that runs (its project.json on disk) changes about who may do what on this
// device - with the users the device keeps itself (project.local.json beside the running project: its list replaces
// the project's, before and after, unless the install removes that file: clear_local).
std::vector<AccessChange> install_access_changes(const std::string& running_project_json, const ProjectCapabilities& next, bool clear_local = false);
// The question about them, for a small screen: the changes that widen access, a few lines ("" = none widens).
std::string access_question(const std::vector<AccessChange>& changes, size_t show = 6);
// From a project.json on disk. False (and *error) when it cannot be read.
bool project_capabilities_of(const std::string& project_json, ProjectCapabilities& out, std::string* error = nullptr);

} // namespace hml
