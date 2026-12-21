// os/console.hpp on Windows.
#include "os/console.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace hml::os {
namespace {
std::wstring wide(const std::string& s)
{
    if(s.empty()) return L"";
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
} // namespace

bool console_alone()
{
    DWORD ids[2];
    return GetConsoleWindow() != nullptr && GetConsoleProcessList(ids, 2) == 1;
}

void console_free() { FreeConsole(); }

std::string ui_language()
{
    switch(PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_JAPANESE: return "ja";
    case LANG_GERMAN: return "de";
    case LANG_CHINESE: return "zh";
    default: return "en";
    }
}

void error_box(const std::string& title, const std::string& body)
{
    MessageBoxW(nullptr, wide(body).c_str(), wide(title).c_str(), MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

} // namespace hml::os
