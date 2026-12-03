// Where a project may make the runtime write or read a file of its own choosing (the exports of the logs and recipes, a
// recipe import): a .csv file inside the project's folder, or on a removable drive / the transfer folder (transfer.hpp).
// A project could otherwise overwrite any file the runtime may write - the device's keys, its runtime, its settings.
#pragma once
#include <string>

namespace hml {

// The file to use for `requested`, or "" when it is not allowed (*why says so; "" requested: "" and no why - the default
// place). A relative path is inside project_dir (no ".."); an absolute one must lie in project_dir or in transfer_locations().
std::string project_csv_path(const std::string& requested, const std::string& project_dir, std::string* why = nullptr);

} // namespace hml
