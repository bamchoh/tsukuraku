// hml_runtime.json: how the runtime is started, so that "./hml_runtime" alone does it.
//
//   {
//     // comments are allowed
//     "project": "microgrid/project.json",            // relative to this file
//     "env": { "SDL_VIDEODRIVER": "x11", "DISPLAY": ":0", "HML_INPUT_LOG": "1" },
//     "args": [ "--stats", "10" ]                      // any options of the command line
//   }
//
// Where: $HML_CONFIG, else hml_runtime.json next to the executable, else in the current folder.
// "env" is set before anything starts, but never over a variable that is set already (the environment wins).
// "project" and "args" are used when the runtime is started without arguments (the command line wins).
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace hml {

struct RuntimeConfig {
    std::string path;                                          // the file read ("": none)
    std::string project;                                       // made absolute against the file's folder
    std::vector<std::pair<std::string, std::string>> env;
    std::vector<std::string> args;
    std::vector<std::string> problems;                         // what was wrong in it (it is used as far as it is right)
};

// The text of a config file read from dir (the folder of the file): what it says, and its problems.
RuntimeConfig parse_runtime_config(const std::string& text, const std::string& dir);

// Finds and reads the file (see above). No file: path is "".
RuntimeConfig load_runtime_config(const std::string& exe_dir);

// Sets the variables of "env" that are not set yet; returns the names of those that were (left as they are).
std::vector<std::string> apply_runtime_env(const RuntimeConfig& cfg);

// The project when none is named (production: "hml_runtime" alone), in the runtime's folder home:
//   1. active_project (what the designer deployed), 2. the one project in projects/ (projects/<name>/project.json).
// "" when neither; *from says which; *looked lists the places looked at (for the message when nothing is found).
std::string find_default_project(const std::string& home, std::string* from, std::vector<std::string>* looked);

// Environment variables a desktop session has but a service or an autostart often has not (SDL backend on Linux):
// XDG_RUNTIME_DIR=<run_user>/<uid> when that folder is there; DISPLAY=:0 when the X server's socket <x11_dir>/X0 is
// there and no Wayland display is named. Only names that are not set. {name, value, why}.
struct EnvDefault { std::string name, value, why; };
std::vector<EnvDefault> default_env(const std::string& run_user = "/run/user", const std::string& x11_dir = "/tmp/.X11-unix");
void set_env(const std::string& name, const std::string& value);

} // namespace hml
