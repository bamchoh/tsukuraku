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

} // namespace hml
