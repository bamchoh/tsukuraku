// os/proc.hpp on Linux and macOS.
#include "os/proc.hpp"

#include <csignal>
#include <cstdlib>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace hml::os {

std::FILE* pipe_open(const char* cmd, const char* mode) { return popen(cmd, mode); }
int pipe_close(std::FILE* f) { return pclose(f); }

int exit_code(int status)
{
    if(status != -1 && WIFEXITED(status)) status = WEXITSTATUS(status);
    return status;
}

void ignore_sigpipe() { std::signal(SIGPIPE, SIG_IGN); }

void set_env(const std::string& name, const std::string& value, bool overwrite)
{
    setenv(name.c_str(), value.c_str(), overwrite ? 1 : 0);
}

std::string program_file_name(std::string name) { return name; }

bool user_id(unsigned* uid)
{
    *uid = static_cast<unsigned>(getuid());
    return true;
}

void make_executable(const std::string& path) { ::chmod(path.c_str(), 0755); }

std::string quiet_command(const std::string& program, const std::string& args)
{
    return "\"" + program + "\" " + args + " >/dev/null 2>&1";
}

const bool can_replace_running_program = true;

} // namespace hml::os
