#pragma once
// Processes of the operating system (issue #1005, stage 2): a command run through the shell and its exit status, the
// signals, the environment, the name of a program file, the user, the service manager. What differs between Windows and
// POSIX is in os/proc_win.cpp / os/proc_posix.cpp; what only Linux has in os/proc_linux.cpp (os/proc_none.cpp elsewhere).
#include <cstdio>
#include <string>

namespace hml::os {

// popen / pclose (_popen / _pclose on Windows). pipe_close returns the status as the OS gives it (see exit_code).
std::FILE* pipe_open(const char* cmd, const char* mode);
int pipe_close(std::FILE* f);

// The exit code in a status of pipe_close. POSIX: WEXITSTATUS when the command exited, else the status as it is (-1 stays
// -1). Windows: the status is the exit code already.
int exit_code(int status);

// A peer that goes away while something is sent to it must not end the process: SIGPIPE is ignored (the write fails
// instead). Nothing on Windows (it has no SIGPIPE).
void ignore_sigpipe();

// Sets a variable of the environment. overwrite false: a value set already is kept (POSIX). Windows: always replaced
// (_putenv_s): a caller that must keep a value looks first.
void set_env(const std::string& name, const std::string& value, bool overwrite);

// The name of a program file as the OS wants it: ".exe" added on Windows when it is not there; as it is elsewhere.
std::string program_file_name(std::string name);

// The user id of this process (getuid). False on Windows (no such number).
bool user_id(unsigned* uid);

// Lets a file be run as a program (chmod 0755). Nothing on Windows.
void make_executable(const std::string& path);

// A shell command that runs program (a path, put in quotes) with args, its output thrown away; for std::system().
std::string quiet_command(const std::string& program, const std::string& args);

// Whether the file of a program that runs can be replaced by a rename (POSIX); on Windows it can only be moved aside.
extern const bool can_replace_running_program;

// Whether systemd started this process (a service: $INVOCATION_ID). Linux only; false elsewhere.
bool started_by_systemd();

} // namespace hml::os
