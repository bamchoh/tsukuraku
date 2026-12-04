// Where a project may make the runtime write or read a file of its own choosing (the exports of the logs and recipes, a
// recipe import): a .csv file inside the project's folder, or on a removable drive / the transfer folder (transfer.hpp).
// A project could otherwise overwrite any file the runtime may write - the device's keys, its runtime, its settings.
// And the files a project names for the runtime to read (a font, a screen, a certificate): inside its folder only.
#pragma once
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace hml {

// The file to use for `requested`, or "" when it is not allowed (*why says so; "" requested: "" and no why - the default
// place). A relative path is inside project_dir (no ".."); an absolute one must lie in project_dir or in transfer_locations().
std::string project_csv_path(const std::string& requested, const std::string& project_dir, std::string* why = nullptr);

// The same for an action of the project that writes a file ("data_log.export", "system_log.export" ...; `what`: "data log"):
// false when the file is refused - said in the log and noted in security.log (operation_log.hpp). Every action that takes
// the name of a file goes through here (tests: "no action of a project writes outside its folder").
bool project_export_target(const std::string& requested, const std::string& project_dir, const char* what, std::string& out);

// A file the project names for the runtime to read (a font, the splash picture, a screen, a certificate, a key ...): its
// path, or "" when the name is not that of a file inside the project folder - an absolute path, a drive, a share of
// another PC, "..", a name Windows takes for another one (project_rel_path, project_archive.hpp). Such a name is said in
// the log as an error ("<what>: ...") and the file is not used: a project could otherwise have any file of the PC or the
// device read, and the name of a share makes Windows log in there with the user's account. "" for an empty name (no word).
std::string project_file_path(const std::string& name, const std::string& project_dir, const char* what);

// Every place where project.json names a file (not the images and sounds of the screens: ui_image_src, sound_file_name_ok):
// where it is said ("display.splash", "drivers[2].cert_file" ...) and the name. For --check and for the tests: a new key
// that names a file belongs here, and its reader calls project_file_path().
struct ProjectFileKey { std::string where, name; };
std::vector<ProjectFileKey> project_file_keys(const nlohmann::json& root);

} // namespace hml
