// os/proc.hpp on Windows.
#include "os/proc.hpp"

#include <cstdlib>

namespace hml::os {

std::FILE* pipe_open(const char* cmd, const char* mode) { return _popen(cmd, mode); }
int pipe_close(std::FILE* f) { return _pclose(f); }
int exit_code(int status) { return status; }

void ignore_sigpipe() {}

void set_env(const std::string& name, const std::string& value, bool overwrite)
{
    (void)overwrite;
    _putenv_s(name.c_str(), value.c_str());
}

std::string program_file_name(std::string name)
{
    if(name.size() < 4 || name.substr(name.size() - 4) != ".exe") name += ".exe";
    return name;
}

bool user_id(unsigned* uid)
{
    (void)uid;
    return false;
}

void make_executable(const std::string& path) { (void)path; }

std::string quiet_command(const std::string& program, const std::string& args)
{
    // (cmd.exe: the whole line in quotes again, else it takes the quotes of the program off)
    return "\"\"" + program + "\" " + args + "\" >NUL 2>&1";
}

const bool can_replace_running_program = false;

bool started_by_systemd() { return false; }

} // namespace hml::os
