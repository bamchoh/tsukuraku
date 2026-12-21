// os/console.hpp on Linux and macOS: no console of its own, no message box.
#include "os/console.hpp"

namespace hml::os {

bool console_alone() { return false; }
void console_free() {}
std::string ui_language() { return "en"; }

void error_box(const std::string& title, const std::string& body)
{
    (void)title;
    (void)body;
}

} // namespace hml::os
