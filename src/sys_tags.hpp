// The tags of the runtime (sys.*) that only the runtime writes.
#pragma once
#include <cstring>
#include <string>

// What the runtime reports - the screen shown, the alarms, the clock, the user, the state of mail and
// uploads ... - is not to be written by a script or an action: a value written there was shown as if
// it were true (sys.screen read "x" on another screen; sys.alarm.active 5 with no alarm). The sys.*
// tags that are settings (sys.lang, sys.sound.*, sys.screen.off, the recipe selection ...) stay writable.
inline bool hml_runtime_owned_tag(const std::string& name)
{
    if(name.rfind("sys.", 0) != 0) return false;
    static const char* const exact[] = { "sys.screen", "sys.date", "sys.time", "sys.datetime", "sys.sim.active", "sys.languages", "sys.recipe.status" };
    for(const char* e : exact) if(name == e) return true;
    static const char* const prefix[] = { "sys.alarm.", "sys.user.", "sys.mail.", "sys.upload." };
    for(const char* p : prefix) if(name.rfind(p, 0) == 0) return true;
    return false;
}
