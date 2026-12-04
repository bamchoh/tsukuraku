// What this device remembers about itself over a restart, outside any project: small JSON files in the device's
// data folder (--data-dir, else <folder of the runtime>/keys - where its keys, deploy.json and security.log are).
//
//   login_locks.json     wrong PINs in a row and running locks of the users (users.cpp): a restart gives no new tries
//   local_settings.json  which project.local.json files this device wrote itself (below)
//   (security.state      the budget of security.log, written by operation_log.cpp next to the log)
//
// A project never reaches this folder: a project folder that is copied, zipped or cloned does not carry it.
//
// project.local.json holds what was set on a device for a project (System > ...). `.hmlproj`, deploy and a USB memory
// never carry it, but a zipped or cloned project folder can: its author's remote viewing (VNC) password would open
// this device to them. The rule: the "remote" part of a project.local.json is used only when this device wrote it.
// Every write of the file by the runtime goes through write_file_atomic (util.cpp), which notes it here: the hash of
// the "remote" part as written. A "remote" that is not as this device wrote it (the file came with the folder, or the
// part was edited by hand) is left out until it is set again at System > Remote; the other settings of the file are
// used as ever (the designer writes its own there: a serial port of this PC). A device that had such a file
// before this rule existed keeps it: once, at the first start of a runtime that has the rule, for the project in the
// deployed layout (<runtime>/projects/...), when the data folder was there already (local_settings_adopt).
#pragma once
#include <string>
#include "jsonutil.hpp"

namespace hml {

// "" = nothing is kept (the tests, unless they name one; a runtime that does not know where it is).
void device_state_set_dir(const std::string& dir);
const std::string& device_state_dir();
json device_state_read(const std::string& name);                     // an object; {} when there is none / it is damaged
bool device_state_write(const std::string& name, const json& j);     // false: no folder, or it cannot be written

// One name for a file however its path is written (relative, with "..", in other letters on Windows).
std::string device_file_key(const std::string& path);

// ---- project.local.json
// Is "remote" of the project.local.json at `path` this device's own? (false also when nothing is kept at all)
bool local_remote_trusted(const std::string& path);
// What `hml_runtime --capabilities`, the designer's question and --check say about a project.local.json.
struct LocalFile {
    bool present = false;
    std::string parts;             // what it sets: "drivers, remote, users"
    bool remote = false;           // it has a "remote" part ...
    bool remote_open = false;      // ... that allows remote viewing with a password
    bool remote_used = false;      // ... and this device set it: it is used
    std::string note() const;      // for a person, when its "remote" is not this device's ("" otherwise)
};
LocalFile local_file_info(const std::string& path);
// write_file_atomic calls this before it replaces a file named project.local.json (data: what will be written).
void local_settings_writing(const std::string& path, const std::string& data);
// Once per device (see above). deployed: the project is in <runtime>/projects/.
void local_settings_adopt(const std::string& path, bool deployed);

} // namespace hml
