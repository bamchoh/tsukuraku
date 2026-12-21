#include "start_message.hpp"
#include <cstring>
#include "system_i18n.hpp"
#include "os/console.hpp"

namespace hml {
namespace {
bool s_alone = false;
} // namespace

bool start_message_cli(int argc, char** argv)
{
    for(int i = 1; i < argc; i++) {
        const char* a = argv[i];
        for(const char* o : { "--help", "-h", "--version", "--list-serial-ports", "--check", "--test", "--render", "--capabilities", "--capabilities-json",
                              "--print-config", "--export-system-log", "--export-data-log", "--export-alarm-log", "--export-operation-log", "--stats" })
            if(std::strcmp(a, o) == 0) return true;
    }
    return false;
}

void start_message_begin(bool cli)
{
    // alone: a console window, and this process the only one on it (a terminal has its shell on it too; the designer starts
    // the runtime without a console window). Only on Windows.
    s_alone = !cli && os::console_alone();
    if(s_alone) os::console_free();                // (the black window goes; the log is in the system log)
}

bool start_message_alone() { return s_alone; }

void start_message_fail(const std::string& title_key, const std::string& text)
{
    if(!s_alone) return;                           // (never alone outside Windows)
    const std::string was = system_language();
    set_system_language(os::ui_language());
    std::string body;
    for(size_t from = 0; from <= text.size();) {
        size_t nl = text.find('\n', from);
        if(nl == std::string::npos) nl = text.size();
        body += sys_text(text.substr(from, nl - from)) + "\n";
        from = nl + 1;
    }
    const std::string title = "Tsukuraku - " + sys_text(title_key);
    set_system_language(was);
    os::error_box(title, body);
}

} // namespace hml
