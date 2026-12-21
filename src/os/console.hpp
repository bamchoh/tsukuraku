#pragma once
// The console of this process and a message box (issue #1005, stage 2): what a runtime started by a double click on
// Windows needs (no black console beside the HMI; a start that fails says why in a message box). Windows:
// os/console_win.cpp; Linux and macOS: os/console_posix.cpp (nothing: a terminal or a service log is there).
#include <string>

namespace hml::os {

// Whether this process has a console window of its own: one, and this process the only one on it (a terminal has its
// shell on it too). Always false outside Windows.
bool console_alone();

// Lets go of the console (the window goes). Nothing outside Windows.
void console_free();

// The language the system shows its screens in, as a code of the system screens: "ja", "de", "zh", else "en".
// Windows: of the user's UI language; elsewhere "en".
std::string ui_language();

// A message box with an error (UTF-8 texts). Nothing outside Windows.
void error_box(const std::string& title, const std::string& body);

} // namespace hml::os
