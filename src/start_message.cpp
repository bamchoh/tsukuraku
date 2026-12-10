#include "start_message.hpp"
#include <cstring>
#include "system_i18n.hpp"
#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#endif

namespace hml {
namespace {
bool s_alone = false;

#ifdef _WIN32
std::wstring wide(const std::string& s)
{
    if(s.empty()) return L"";
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
// the language Windows is shown in, as a code of the system screens ("" = English)
std::string windows_language()
{
    switch(PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_JAPANESE: return "ja";
    case LANG_GERMAN: return "de";
    case LANG_CHINESE: return "zh";
    default: return "en";
    }
}
#endif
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
#ifdef _WIN32
    // alone: a console window, and this process the only one on it (a terminal has its shell on it too; the designer starts
    // the runtime without a console window)
    DWORD ids[2];
    s_alone = !cli && GetConsoleWindow() != nullptr && GetConsoleProcessList(ids, 2) == 1;
    if(s_alone) FreeConsole();                     // (the black window goes; the log is in the system log)
#else
    (void)cli;
#endif
}

bool start_message_alone() { return s_alone; }

void start_message_fail(const std::string& title_key, const std::string& text)
{
#ifdef _WIN32
    if(!s_alone) return;
    const std::string was = system_language();
    set_system_language(windows_language());
    std::string body;
    for(size_t from = 0; from <= text.size();) {
        size_t nl = text.find('\n', from);
        if(nl == std::string::npos) nl = text.size();
        body += sys_text(text.substr(from, nl - from)) + "\n";
        from = nl + 1;
    }
    const std::string title = "Tsukuraku - " + sys_text(title_key);
    set_system_language(was);
    MessageBoxW(nullptr, wide(body).c_str(), wide(title).c_str(), MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
#else
    (void)title_key;
    (void)text;
#endif
}

} // namespace hml
