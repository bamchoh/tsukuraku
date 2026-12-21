#pragma once
// The file system of the operating system (issue #1005, stage 2): whether file names ignore case, where the user's
// home and cache folders are, the folder of the program, and the rights of a private file. Windows in os/fs_win.cpp,
// Linux and macOS in os/fs_posix.cpp (CMake picks one).
#include <filesystem>
#include <string>

namespace hml::os {

// Whether the runtime folds file names to lower case before it compares them or makes a key of them (Windows only).
// (Not a question to the file system: a macOS volume may ignore case too, and names are compared as written there.)
extern const bool paths_ignore_case;

// The user's home folder ("" when not known). Windows: USERPROFILE; elsewhere HOME, else the one of the user's account.
std::string home_dir();

// The folder "hml" in the user's cache folder (it need not exist). Windows: %LOCALAPPDATA%\hml; elsewhere
// $XDG_CACHE_HOME/hml, else $HOME/.cache/hml. Both: the temporary folder's "hml" when there is none.
std::filesystem::path user_cache_dir();

// The folder of the running program (generic form, "" when not known). Linux: from /proc/self/exe (after the file was
// replaced by a deploy the link reads ".../hml_runtime (deleted)": the folder is still the right one); macOS: "".
std::string exe_dir();

// Only the owner may read and write the file (path: UTF-8). Windows: an ACL of the owner and SYSTEM, not inherited
// from the folder; elsewhere: mode 0600. False when it could not be set.
bool set_owner_only(const std::string& path);

// The POSIX rights of a private folder (0700) / file (0600), as sshd wants them for ~/.ssh. Windows: nothing (the
// item keeps the rights it took from its folder).
void chmod_private_dir(const std::filesystem::path& dir);
void chmod_private_file(const std::filesystem::path& file);

} // namespace hml::os
