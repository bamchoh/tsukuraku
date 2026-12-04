// What the parts of the system settings share (system_settings.cpp and the files next to it). Not for the rest of
// the runtime: system_settings.hpp is.
//
//   system_settings.cpp  the SystemSettings class: the pages and their "sys.<page>.<key>" tags, apply, the actions
//                        ("system.apply" / "system.do" ...), the status line of a page; which pages a project gets
//   system_screens.cpp   how the screens look: the menu, one screen per page, the light palette
//   system_helpers.cpp   what the pages share: run a command, the addresses and the name of the device, pieces of text
//   system_about.cpp     System > About
//   system_network.cpp   System > Network (NetworkManager / nmcli), the check of a static address
//   system_driver.cpp    System > Driver: a page per driver of the project, the names of its settings
//   system_*.cpp         the other pages, one file each (Deploy, Storage, Keys, Users, Tags, Addresses, Schedule, the logs)
//
// The helpers here are in hml::system_detail, an inline namespace: the names are used as before, and they cannot
// meet a name of another part of the runtime at link time. (run_command() and local_ip_addresses(), which the other
// pages use as well, are in system_settings.hpp.)
#pragma once
#include <string>
#include <vector>
#include "system_settings.hpp"

namespace hml {
inline namespace system_detail {

// (system_helpers.cpp)
std::string trim(std::string s);                                  // without the spaces and line ends around it
std::vector<std::string> split_lines(const std::string& text);    // the lines of a text: trimmed, the empty ones left out
std::vector<std::string> split(const std::string& s, char sep);
std::string hostname();                                           // the name of the device ("-": not known)

} // namespace system_detail
} // namespace hml
