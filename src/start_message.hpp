// A runtime started by a double click (Windows: hml_runtime.exe in the Explorer). The console Windows opens for it is
// the runtime's alone: an empty black window beside the HMI, and when the start fails, the explanation in it vanished at
// once with it (review 3 PCP4). So such a start lets the console go and says what ends the start in a message box.
// Started from a terminal, a script or the designer (they have the console, or none at all), nothing changes: the
// output goes where it always went. Linux: nothing changes.
#pragma once
#include <string>

namespace hml {

// At the very start. cli: the command line asks for output (--help, --check ...): the console stays.
void start_message_begin(bool cli);
// Started by a double click (and the console let go).
bool start_message_alone();
// The start ends: the text in a message box when started alone (it went to stderr as well). title_key and the lines
// of text go through sys_text (the language of Windows until the project says its own).
void start_message_fail(const std::string& title_key, const std::string& text);

// Does the command line ask for output on the console (tests)?
bool start_message_cli(int argc, char** argv);

} // namespace hml
