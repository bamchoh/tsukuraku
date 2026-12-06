// The tags of the runtime (sys.*) that only the runtime writes.
#pragma once
#include <cctype>
#include <cstring>
#include <string>

// What the runtime reports - the screen shown, the alarms, the clock, the user, the state of mail and
// uploads ... - is not to be written by a script or an action: a value written there was shown as if
// it were true (sys.screen read "x" on another screen; sys.alarm.active 5 with no alarm). The sys.*
// tags that are settings (sys.lang, sys.sound.*, sys.screen.off, the recipe selection ...) stay writable.
// A tag name of a project: a letter or _, then letters, digits and _. (A dot is for the sys.* tags of the
// runtime; a script reads tag.name, and tag.a.b would be the field b of the tag a.)
inline bool hml_tag_name_ok(const std::string& n)
{
    if(n.empty() || !(std::isalpha(static_cast<unsigned char>(n[0])) || n[0] == '_')) return false;
    for(char ch : n) if(!(std::isalnum(static_cast<unsigned char>(ch)) || ch == '_')) return false;
    return true;
}

inline bool hml_runtime_owned_tag(const std::string& name)
{
    if(name.rfind("sys.", 0) != 0) return false;
    static const char* const exact[] = { "sys.screen", "sys.date", "sys.time", "sys.datetime", "sys.sim.active", "sys.languages", "sys.recipe.status" };
    for(const char* e : exact) if(name == e) return true;
    // (sys.health.*, sys.comm.*, sys.log.*: what the device and the drivers report - System > Tags wrote no "sys." tag,
    // and with the one rule of write_tag.hpp it would have written these: #452)
    static const char* const prefix[] = { "sys.alarm.", "sys.user.", "sys.mail.", "sys.upload.", "sys.export.", "sys.health.", "sys.comm.", "sys.log." };
    for(const char* p : prefix) if(name.rfind(p, 0) == 0) return true;
    return false;
}
