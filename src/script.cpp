#include "script.hpp"
#include "sys_tags.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <vector>
#include "lvgl.h"
#include "tag.hpp"
#include "ui.hpp"
#include "util.hpp"

// Lua is compiled as C++ (see CMakeLists.txt): errors are C++ exceptions, so the C functions
// below may hold std::string etc. while calling luaL_error.
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "capabilities.hpp"
#include "lua_guard.hpp"
#include "project_files.hpp"
#include "write_tag.hpp"
#include "comm_watch.hpp"

namespace hml {
namespace {

enum class Trigger { Manual, Startup, Interval, Tag, ScreenShow, ScreenHide };

constexpr int kMaxDepth = 8;            // script -> goto_screen -> screen_show script -> ...
constexpr int kStopAfterTimeouts = 3;  // a script that timed out this many times in a row is stopped
constexpr int kHookCount = 10000;       // VM instructions between two timeout checks
constexpr int kHookCountTimedOut = 100; // ... once the run has timed out: every piece of code still running ends quickly
constexpr int kStepsPerCheck = 256;     // steps of Lua's own loops (lua_guard.hpp) between two timeout checks
// string.find / match / gmatch / gsub: what they take. A plain search compares the pattern at every place of the
// text - 16 MB against 8 MB kept the processor for hours, with no step to count.
constexpr size_t kMaxSubject = 1024u * 1024u;
constexpr size_t kMaxPattern = 1024;
constexpr size_t kMemoryLimit = 32u * 1024u * 1024u;   // what the Lua state of a project may hold

struct Event {
    const char*  trigger = "manual";
    std::string  tag;
    const Value* value = nullptr;
    std::string  screen;
};

void push_value(lua_State* L, const Value& v)
{
    switch(v.type) {
        case TagType::Bool:   lua_pushboolean(L, v.num != 0); break;
        case TagType::Int:    lua_pushinteger(L, static_cast<lua_Integer>(v.num)); break;
        case TagType::Float:  lua_pushnumber(L, v.num); break;
        case TagType::String: lua_pushlstring(L, v.str.data(), v.str.size()); break;
    }
}

std::string join_args(lua_State* L)
{
    std::string out;
    int n = lua_gettop(L);
    for(int i = 1; i <= n; i++) {
        size_t len = 0;
        const char* s = luaL_tolstring(L, i, &len);
        if(i > 1) out += ' ';
        out.append(s, len);
        lua_pop(L, 1);
    }
    return out;
}

} // namespace

struct ScriptEngine::Impl {
    struct Script {
        std::string name;
        Trigger     trigger = Trigger::Manual;
        int         ref = LUA_NOREF;        // compiled chunk in the Lua registry
        std::string screen;                 // screen_show / screen_hide: "" = any screen
        lv_timer_t* timer = nullptr;
        Impl*       owner = nullptr;
        int         timeouts = 0;           // timed out in a row
        bool        stopped = false;        // after kStopAfterTimeouts: an endless loop is not run again
    };

    lua_State* L = nullptr;
    std::vector<std::unique_ptr<Script>> scripts;
    std::map<std::string, int> inline_cache;    // action code -> registry ref
    int         depth = 0;
    uint32_t    t_start = 0;
    uint32_t    timeout_ms = 500;
    // The run has timed out. From then on the error is raised again and again until the outermost call has
    // returned: a script that caught it (pcall, a coroutine) and went on kept the HMI frozen (review 4 SEC13).
    bool        timed_out = false;
    bool        closing = false;                // lua_close is running the finalizers (__gc): they get no more time either
    int         steps = 0;                      // of Lua's own loops, since the last look at the clock
    size_t      mem_used = 0;                   // bytes the Lua state holds now
    size_t      mem_limit = kMemoryLimit;       // 0 = no limit
    const void* source = nullptr;               // "source" of tag writes made by the running script
    std::map<std::string, std::string> refused_said;   // tag -> why its last write was refused, as said (l_tag_set)
    // What this run wrote to a tag its device reads (read your writes). Such a write does not change the tag until its
    // device is read again (#483), so `tag.x = 5; print(tag.x)` printed the old value. The run's own reads (l_tag_get)
    // see the value written - as the pipeline wrote it (WriteResult::value: coerced, true -> 1 for an int tag), only
    // when it was handed to the device, the last one of several. The tag itself is not touched: the PLC, the screens,
    // the alarms, the logs, MQTT / OPC UA see what was read. It is not a transaction and does not say the PLC took the
    // value. It belongs to one run - the outermost call() and what it runs on the way (run(), call(), a screen's or a
    // tag's script): emptied when that ends, in any way (RunWrites). A coroutine resumed in a later run sees that run's.
    // An action list is one run too (begin_list / end_list, #526 Q6-2): its set, switch ... writes are kept here
    // (note_write) and its scripts read them; emptied when the list ends.
    // Keyed by the Tag (the store's one object per name). A tag of the HMI, a "wo" row, an MQTT subscribe are set by
    // the write: the tag shows it already, nothing is kept here.
    std::map<const Tag*, Value> run_writes;
    // This run read a value its device has not given yet (Tag::waiting_for_device: an initial value): a tag of the HMI it
    // writes is computed from it - its alarms wait (Tag::set_from_initial, #718). Emptied with run_writes.
    bool        read_initial = false;
    int         lists = 0;                      // action lists open (begin_list): run_writes last until the outermost ends
    int         errors = 0;
    std::string last_error;

    static Impl* self(lua_State* L) { return *static_cast<Impl**>(lua_getextraspace(L)); }

    void report(const std::string& label, const std::string& msg)
    {
        errors++;
        last_error = msg;
        HML_ERROR("script '%s': %s", label.c_str(), msg.c_str());
    }

    // ---- Lua API ----
    static Tag* check_tag(lua_State* L)
    {
        const char* name = luaL_checkstring(L, 2);
        Tag* t = tags().find(name);
        if(!t) luaL_error(L, "unknown tag '%s'", name);
        return t;
    }
    // tag_ok("x"): its value is current - its device connected and read, a value, not old; and so are the tags it is made
    // from (#749). For what a script decides itself: a write to a tag with "from" is refused by the runtime anyway.
    static int l_tag_ok(lua_State* L)
    {
        const char* name = luaL_checkstring(L, 1);
        const Tag* t = tags().find(name);
        if(!t) return luaL_error(L, "unknown tag '%s'", name);
        lua_pushboolean(L, tag_current(*t));
        return 1;
    }
    // tag.x / tag["x"]: the tag's value - or what this run wrote to it, while its device has not been read (run_writes)
    static int l_tag_get(lua_State* L)
    {
        const Tag* t = check_tag(L);
        Impl* m = self(L);
        if(t->waiting_for_device()) m->read_initial = true;
        const auto w = m->run_writes.find(t);
        push_value(L, w != m->run_writes.end() ? w->second : t->get());
        return 1;
    }
    // tag.x = v: the one write pipeline (write_tag.hpp), as a person's write - without the operation log (the action
    // that ran the script has its "script" line; a timer or a tag change is nobody's). What the script got wrong is an
    // error of the script (pcall catches it): a tag it may not write (2), a value the tag does not take (3) - outside
    // min / max, a fraction for an int, a text that is no number; 120 was put at the limit 100 without a word, "120"
    // was an error (#452 BUG-6). What the device decides is not: a row that does not write the tag (4), no connection
    // or not read yet since the start (5) - the tag keeps its value, the run goes on; said once per tag and reason
    // (the log, the "Not sent" sign), as a transfer does: an interval script writes again every time.
    static int l_tag_set(lua_State* L)
    {
        Tag* t = check_tag(L);
        Impl* m = self(L);
        Value v;
        switch(lua_type(L, 3)) {
            case LUA_TBOOLEAN: v = Value::number(lua_toboolean(L, 3), TagType::Bool); break;
            case LUA_TNUMBER: v = Value::number(lua_tonumber(L, 3)); break;
            case LUA_TSTRING: {
                size_t len = 0;
                const char* s = lua_tolstring(L, 3, &len);
                v = Value::string(std::string(s, len));            // (a number / bool tag: Tag::from_text, the words of every writer)
                break;
            }
            default: return luaL_error(L, "tag '%s': cannot assign a %s value", t->name().c_str(), luaL_typename(L, 3));
        }
        const WriteOrigin origin{ WriteFrom::Script, m->source };
        const WriteInput in = WriteInput::exact(v);
        TagGuardSuspend not_a_page;                                 // (a field of a system page: a person on it only)
        const WriteResult c = write_check(*t, in, origin);
        const auto said = m->refused_said.find(t->name());
        const bool told = !c.ok() && said != m->refused_said.end() && said->second == c.why;
        const WriteResult r = told ? c : write_tag(*t, in, origin);
        if(r.ok()) {
            m->refused_said.erase(t->name());
            // handed to the device without changing the tag (write_tag says: commanded): kept for this run's reads.
            // Set (a tag of the HMI, "wo"): the tag holds it. Not handed on (nobody took it): nothing.
            if(r.commanded) m->run_writes[t] = r.value;
            else if(!t->fed()) t->set_from_initial(m->read_initial);      // (a tag of the HMI, set: what it was made from)
            return 0;
        }
        m->refused_said[t->name()] = r.why;
        if(r.step == WriteStep::Tag) {
            if(t->guarded()) return luaL_error(L, "tag '%s' belongs to the system settings: only a person on that page can change it (open it with the action \"system\")", t->name().c_str());
            return luaL_error(L, "tag '%s' is reported by the runtime: a script cannot write it", t->name().c_str());
        }
        if(r.step == WriteStep::Value) return luaL_error(L, "tag '%s': %s - not written", t->name().c_str(), r.why.c_str());
        return 0;
    }
    static int l_print(lua_State* L)
    {
        HML_INFO("[script] %s", join_args(L).c_str());
        return 0;
    }
    static int l_warn(lua_State* L)
    {
        HML_WARN("[script] %s", join_args(L).c_str());
        return 0;
    }
    static int l_goto_screen(lua_State* L)
    {
        std::string name = luaL_checkstring(L, 1), anim = luaL_optstring(L, 2, "fade");
        lua_pushboolean(L, ui().show_screen(name, anim));
        return 1;
    }
    static int l_back(lua_State* L)
    {
        lua_pushboolean(L, ui().back());
        return 1;
    }
    static int l_current_screen(lua_State* L)
    {
        auto name = ui().current_screen();
        if(name) lua_pushlstring(L, name->data(), name->size());
        else lua_pushnil(L);
        return 1;
    }
    static int l_call(lua_State* L)
    {
        std::string fn = luaL_checkstring(L, 1), arg = luaL_optstring(L, 2, "");
        // the keys of the login screen: a script that pressed them tried PINs, or locked a user out with wrong ones
        if(fn == "user.key" || fn == "user.select") return luaL_error(L, "call: '%s' is a key of the login screen: a script cannot press it", fn.c_str());
        if(!ui().call_action_from_script(fn, arg)) luaL_error(L, "call: unknown action '%s'", fn.c_str());
        return 0;
    }
    static int l_run(lua_State* L)
    {
        std::string name = luaL_checkstring(L, 1);
        Impl* m = self(L);
        Script* s = m->find(name);
        if(!s) luaL_error(L, "run: unknown script '%s'", name.c_str());
        lua_pushboolean(L, m->run_script(s, Event{}));
        return 1;
    }
    static int l_millis(lua_State* L)
    {
        lua_pushinteger(L, static_cast<lua_Integer>(millis()));
        return 1;
    }
    // os.time / os.date / os.difftime as in standard Lua. The format of os.date is checked before
    // it reaches strftime: a conversion the C library does not know ends the whole process on
    // Windows (the invalid parameter handler) - one bad os.date('%Q') in a script took the runtime down.
    static int tm_field(lua_State* L, const char* key, int def, int delta)
    {
        lua_getfield(L, -1, key);
        int isnum = 0;
        lua_Integer v = lua_tointegerx(L, -1, &isnum);
        lua_pop(L, 1);
        if(!isnum) {
            if(def < 0) return luaL_error(L, "field '%s' missing in date table", key);
            return def;
        }
        if(v < -1000000 || v > 1000000) return luaL_error(L, "field '%s' is out of bound", key);
        return static_cast<int>(v) - delta;
    }
    // the time now: --check --time's virtual clock when it runs (the same pictures at every run - #800), else the clock
    static std::time_t time_now()
    {
        const int64_t v = virtual_wall_ms();
        return v ? static_cast<std::time_t>(v / 1000) : std::time(nullptr);
    }
    static int l_os_time(lua_State* L)
    {
        if(lua_isnoneornil(L, 1)) { lua_pushinteger(L, static_cast<lua_Integer>(time_now())); return 1; }
        luaL_checktype(L, 1, LUA_TTABLE);
        lua_settop(L, 1);
        std::tm tm{};
        tm.tm_year = tm_field(L, "year", -1, 1900);
        tm.tm_mon = tm_field(L, "month", -1, 1);
        tm.tm_mday = tm_field(L, "day", -1, 0);
        tm.tm_hour = tm_field(L, "hour", 12, 0);
        tm.tm_min = tm_field(L, "min", 0, 0);
        tm.tm_sec = tm_field(L, "sec", 0, 0);
        lua_getfield(L, 1, "isdst");
        tm.tm_isdst = lua_isnil(L, -1) ? -1 : lua_toboolean(L, -1);
        lua_pop(L, 1);
        const std::time_t t = std::mktime(&tm);
        if(t == static_cast<std::time_t>(-1)) return luaL_error(L, "time result cannot be represented in this installation");
        lua_pushinteger(L, static_cast<lua_Integer>(t));
        return 1;
    }
    static int l_os_difftime(lua_State* L)
    {
        const lua_Integer a = luaL_checkinteger(L, 1), b = luaL_optinteger(L, 2, 0);
        lua_pushnumber(L, static_cast<lua_Number>(a - b));
        return 1;
    }
    static int l_os_clock(lua_State* L)
    {
        if(virtual_clock()) { lua_pushnumber(L, static_cast<lua_Number>(millis()) / 1000); return 1; }    // (--check)
        lua_pushnumber(L, static_cast<lua_Number>(std::clock()) / CLOCKS_PER_SEC);
        return 1;
    }
    static int l_os_date(lua_State* L)
    {
        const char* fmt = luaL_optstring(L, 1, "%c");
        std::time_t t = lua_isnoneornil(L, 2) ? time_now() : static_cast<std::time_t>(luaL_checkinteger(L, 2));
        bool utc = false;
        if(*fmt == '!') { utc = true; fmt++; }
        std::tm tmv{};
#ifdef _WIN32
        const bool ok = (utc ? gmtime_s(&tmv, &t) : localtime_s(&tmv, &t)) == 0;
#else
        const bool ok = (utc ? gmtime_r(&t, &tmv) : localtime_r(&t, &tmv)) != nullptr;
#endif
        if(!ok) return luaL_error(L, "date result cannot be represented in this installation");
        if(std::strcmp(fmt, "*t") == 0) {
            lua_createtable(L, 0, 9);
            const struct { const char* k; int v; } f[] = { { "year", tmv.tm_year + 1900 }, { "month", tmv.tm_mon + 1 }, { "day", tmv.tm_mday },
                { "hour", tmv.tm_hour }, { "min", tmv.tm_min }, { "sec", tmv.tm_sec }, { "yday", tmv.tm_yday + 1 }, { "wday", tmv.tm_wday + 1 } };
            for(const auto& x : f) { lua_pushinteger(L, x.v); lua_setfield(L, -2, x.k); }
            if(tmv.tm_isdst >= 0) { lua_pushboolean(L, tmv.tm_isdst); lua_setfield(L, -2, "isdst"); }
            return 1;
        }
        // one conversion at a time, each checked against the C99 list (with E / O where C99 has them)
        static const char kPlain[] = "aAbBcCdDeFgGhHIjmMnprRStTuUVwWxXyYzZ%";
        static const char kE[] = "cCxXyY", kO[] = "deHImMSuUVwWy";
        luaL_Buffer out;
        luaL_buffinit(L, &out);
        for(const char* s = fmt; *s; s++) {
            if(*s != '%') { luaL_addchar(&out, *s); continue; }
            char spec[4] = { '%', 0, 0, 0 };
            const char* conv = s + 1;
            if(*conv == 'E' || *conv == 'O') {
                const char* allowed = *conv == 'E' ? kE : kO;
                if(!conv[1] || !std::strchr(allowed, conv[1])) return luaL_error(L, "invalid conversion specifier '%%%c%c'", *conv, conv[1] ? conv[1] : ' ');
                spec[1] = conv[0]; spec[2] = conv[1]; s += 2;
            }
            else {
                if(!*conv || !std::strchr(kPlain, *conv)) return luaL_error(L, "invalid conversion specifier '%%%c'", *conv ? *conv : ' ');
                spec[1] = *conv; s += 1;
            }
            char buf[256];
            const size_t n = std::strftime(buf, sizeof(buf), spec, &tmv);
            luaL_addlstring(&out, buf, n);
        }
        luaL_pushresult(&out);
        return 1;
    }
    // The timeout. Once it is reached it stays: every look at the clock raises the error again, and the hook comes
    // sooner (this coroutine's; another one's at its next look), so that whatever catches it gets nowhere.
    void check_time(lua_State* at)
    {
        if(depth <= 0 && !closing) return;
        if(!timed_out && millis() - t_start <= timeout_ms) return;
        timed_out = true;
        lua_sethook(at, l_hook, LUA_MASKCOUNT, kHookCountTimedOut);
        luaL_error(at, "timed out (ran longer than %d ms)", static_cast<int>(timeout_ms));
    }
    static void l_hook(lua_State* L, lua_Debug*) { self(L)->check_time(L); }
    // a step of one of Lua's own loops (lua_guard.hpp): no VM instruction runs there, so the hook does not come
    static void l_step(lua_State* L, size_t weight)
    {
        Impl* m = self(L);
        m->steps += 1 + static_cast<int>(std::min<size_t>(weight / 4096, kStepsPerCheck));
        if(m->steps < kStepsPerCheck) return;
        m->steps = 0;
        m->check_time(L);
    }
    // pcall, xpcall, coroutine.resume, coroutine.close (upvalue 1: Lua's own): what they caught is given back as
    // it was - but not the timeout, that goes on to the caller.
    static int after_catching(lua_State* L, int, lua_KContext)
    {
        Impl* m = self(L);
        if(m->timed_out) return luaL_error(L, "timed out (ran longer than %d ms)", static_cast<int>(m->timeout_ms));
        return lua_gettop(L);
    }
    static int l_catching(lua_State* L)
    {
        const int n = lua_gettop(L);
        lua_pushvalue(L, lua_upvalueindex(1));
        lua_insert(L, 1);
        lua_callk(L, n, LUA_MULTRET, 0, after_catching);
        return after_catching(L, LUA_OK, 0);
    }
    // xpcall: its message handler is not run for the timeout. (Lua runs a handler for an error raised in the hook
    // with the hook switched off: a handler with an endless loop was never interrupted again.)
    static int l_msgh(lua_State* L)
    {
        if(self(L)->timed_out) { lua_settop(L, 1); return 1; }
        lua_pushvalue(L, lua_upvalueindex(1));
        lua_insert(L, 1);
        lua_call(L, lua_gettop(L) - 1, 1);
        return 1;
    }
    static int l_xpcall(lua_State* L)
    {
        luaL_checktype(L, 2, LUA_TFUNCTION);
        lua_pushvalue(L, 2);
        lua_pushcclosure(L, l_msgh, 1);
        lua_replace(L, 2);
        return l_catching(L);
    }
    // setmetatable (upvalue 1: Lua's own): no finalizers. Lua runs __gc with the hook switched off - one with an
    // endless loop could not be stopped, neither in a run nor when the project is unloaded.
    static int l_setmetatable(lua_State* L)
    {
        if(lua_type(L, 2) == LUA_TTABLE) {
            lua_pushliteral(L, "__gc");
            const bool gc = lua_rawget(L, 2) != LUA_TNIL;
            lua_pop(L, 1);
            if(gc) return luaL_error(L, "setmetatable: __gc (a finalizer) is not available in the scripts of a project");
        }
        const int n = lua_gettop(L);
        lua_pushvalue(L, lua_upvalueindex(1));
        lua_insert(L, 1);
        lua_call(L, n, LUA_MULTRET);
        return lua_gettop(L);
    }
    // string.find, match, gmatch, gsub (upvalue 1: Lua's own): a text and a pattern of a size they can get through
    static int l_pattern(lua_State* L)
    {
        size_t ls = 0, lp = 0;
        luaL_checklstring(L, 1, &ls);
        luaL_checklstring(L, 2, &lp);
        if(ls > kMaxSubject) return luaL_error(L, "the text is too long for a search (%d bytes, at most %d)", static_cast<int>(ls), static_cast<int>(kMaxSubject));
        if(lp > kMaxPattern) return luaL_error(L, "the pattern is too long (%d bytes, at most %d)", static_cast<int>(lp), static_cast<int>(kMaxPattern));
        const int n = lua_gettop(L);
        lua_pushvalue(L, lua_upvalueindex(1));
        lua_insert(L, 1);
        lua_call(L, n, LUA_MULTRET);
        return lua_gettop(L);
    }
    // string.rep (upvalue 1: Lua's own): "" repeated 1e18 times is "", not 1e18 copies of nothing
    static int l_rep(lua_State* L)
    {
        size_t l = 0, lsep = 0;
        luaL_checklstring(L, 1, &l);
        luaL_checkinteger(L, 2);
        luaL_optlstring(L, 3, "", &lsep);
        if(l == 0 && lsep == 0) { lua_pushliteral(L, ""); return 1; }
        const int n = lua_gettop(L);
        lua_pushvalue(L, lua_upvalueindex(1));
        lua_insert(L, 1);
        lua_call(L, n, LUA_MULTRET);
        return lua_gettop(L);
    }
    // put `wrapper` (with the function it replaces as its upvalue) where table.name is; table: on top of the stack
    static void wrap(lua_State* L, const char* name, lua_CFunction wrapper)
    {
        lua_getfield(L, -1, name);
        lua_pushcclosure(L, wrapper, 1);
        lua_setfield(L, -2, name);
    }

    // The memory of the Lua state, counted. While a script runs, a request that would take the
    // state over the limit is refused: Lua collects garbage, tries once more and then raises
    // "not enough memory" in the script - the script fails, the runtime goes on. Outside a run
    // (the few values the engine itself puts there, unprotected) nothing is refused: a state that
    // a script left full must not take the runtime down.
    static void* l_alloc(void* ud, void* ptr, size_t osize, size_t nsize)
    {
        Impl* m = static_cast<Impl*>(ud);
        const size_t old = ptr ? osize : 0;      // (for a new block osize is the kind of object)
        if(nsize == 0) {
            std::free(ptr);
            m->mem_used -= std::min(old, m->mem_used);
            return nullptr;
        }
        if(nsize > old && m->depth > 0 && m->mem_limit > 0) {
            const size_t more = nsize - old;
            if(m->mem_used >= m->mem_limit || more > m->mem_limit - m->mem_used) return nullptr;
        }
        void* p = std::realloc(ptr, nsize);
        if(!p) return nullptr;
        m->mem_used = m->mem_used - std::min(old, m->mem_used) + nsize;
        return p;
    }
    static int l_panic(lua_State* L)
    {
        const char* msg = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "error object is not a string";
        HML_ERROR("script: unprotected error in Lua: %s", msg);
        return 0;
    }

    void ensure_state()
    {
        if(L) return;
        mem_used = 0;
        L = lua_newstate(l_alloc, this);
        if(!L) { HML_ERROR("script: cannot create the Lua state (out of memory)"); return; }
        lua_atpanic(L, l_panic);
        *static_cast<Impl**>(lua_getextraspace(L)) = this;
        hml_lua_step = l_step;
        timed_out = false;
        steps = 0;

        static const luaL_Reg libs[] = {
            { LUA_GNAME, luaopen_base }, { LUA_STRLIBNAME, luaopen_string }, { LUA_TABLIBNAME, luaopen_table },
            { LUA_MATHLIBNAME, luaopen_math }, { LUA_UTF8LIBNAME, luaopen_utf8 }, { LUA_COLIBNAME, luaopen_coroutine },
        };
        for(const luaL_Reg& lib : libs) {
            luaL_requiref(L, lib.name, lib.func, 1);
            lua_pop(L, 1);
        }
        // --check (a virtual clock): math.random the same at every run, as the rest of the pictures of --render (#800) -
        // Lua seeds it from the time and an address
        if(virtual_clock()) {
            lua_getglobal(L, LUA_MATHLIBNAME);
            lua_getfield(L, -1, "randomseed");
            lua_pushinteger(L, 1);
            lua_call(L, 1, 0);
            lua_pop(L, 1);
        }
        // no file access, no loading of (binary) chunks
        for(const char* name : { "dofile", "loadfile", "load" }) {
            lua_pushnil(L);
            lua_setglobal(L, name);
        }
        // what catches errors lets the timeout through; what loops inside Lua's libraries is bounded (see above)
        lua_pushglobaltable(L);
        wrap(L, "pcall", l_catching);
        wrap(L, "xpcall", l_xpcall);
        wrap(L, "setmetatable", l_setmetatable);
        lua_pop(L, 1);
        lua_getglobal(L, LUA_COLIBNAME);
        for(const char* name : { "resume", "close" }) wrap(L, name, l_catching);
        lua_pop(L, 1);
        lua_getglobal(L, LUA_STRLIBNAME);
        for(const char* name : { "find", "match", "gmatch", "gsub" }) wrap(L, name, l_pattern);
        wrap(L, "rep", l_rep);
        lua_pop(L, 1);

        static const luaL_Reg funcs[] = {
            { "print", l_print }, { "log", l_print }, { "warn", l_warn }, { "goto_screen", l_goto_screen }, { "back", l_back },
            { "current_screen", l_current_screen }, { "call", l_call }, { "run", l_run }, { "millis", l_millis },
            { "tag_ok", l_tag_ok },
        };
        for(const luaL_Reg& f : funcs) lua_register(L, f.name, f.func);

        static const luaL_Reg os_funcs[] = { { "time", l_os_time }, { "date", l_os_date }, { "clock", l_os_clock }, { "difftime", l_os_difftime }, { nullptr, nullptr } };
        luaL_newlib(L, os_funcs);
        lua_setglobal(L, "os");

        // tag.name / tag["name"]
        lua_newtable(L);
        lua_newtable(L);
        lua_pushcfunction(L, l_tag_get);
        lua_setfield(L, -2, "__index");
        lua_pushcfunction(L, l_tag_set);
        lua_setfield(L, -2, "__newindex");
        lua_setmetatable(L, -2);
        lua_setglobal(L, "tag");

        lua_newtable(L);
        lua_setglobal(L, "event");
        lua_sethook(L, l_hook, LUA_MASKCOUNT, kHookCount);
    }

    // Closing the state runs the finalizers (__gc) the scripts left: they get the time of one run together, then
    // each is cut short (one with an endless loop kept the runtime from loading the project again, or from ending).
    void close()
    {
        closing = true;
        timed_out = false;
        t_start = millis();
        steps = 0;
        lua_sethook(L, l_hook, LUA_MASKCOUNT, kHookCount);
        lua_close(L);
        L = nullptr;
        closing = false;
        timed_out = false;
    }

    Script* find(const std::string& name)
    {
        for(auto& s : scripts) if(s->name == name) return s.get();
        return nullptr;
    }

    int compile(const std::string& code, const std::string& label)
    {
        ensure_state();
        if(!L) return LUA_NOREF;
        std::string chunk = "=" + label;
        if(luaL_loadbufferx(L, code.data(), code.size(), chunk.c_str(), "t") != LUA_OK) {
            const char* msg = lua_tostring(L, -1);
            report(label, msg ? msg : "syntax error");
            lua_pop(L, 1);
            return LUA_NOREF;
        }
        return luaL_ref(L, LUA_REGISTRYINDEX);
    }

    bool call(int ref, const std::string& label, const Event& ev, const void* src)
    {
        if(!L || ref == LUA_NOREF) return false;
        if(depth >= kMaxDepth) { report(label, "scripts nested too deeply (a script triggers itself?)"); return false; }

        int top = lua_gettop(L);
        lua_getglobal(L, "event");                 // restored afterwards (nested runs)
        lua_createtable(L, 0, 4);
        lua_pushstring(L, ev.trigger);
        lua_setfield(L, -2, "trigger");
        if(!ev.tag.empty()) { lua_pushstring(L, ev.tag.c_str()); lua_setfield(L, -2, "tag"); }
        if(ev.value) { push_value(L, *ev.value); lua_setfield(L, -2, "value"); }
        if(!ev.screen.empty()) { lua_pushstring(L, ev.screen.c_str()); lua_setfield(L, -2, "screen"); }
        lua_setglobal(L, "event");

        const void* saved_source = source;
        source = src;
        // the run's writes (run_writes) end with the outermost call - returned, failed, timed out
        struct RunWrites {
            Impl* m;
            explicit RunWrites(Impl* x) : m(x) { if(m) { m->run_writes.clear(); m->read_initial = false; } }
            ~RunWrites() { if(m) { m->run_writes.clear(); m->read_initial = false; } }
        } run_writes_end(depth == 0 && lists == 0 ? this : nullptr);
        if(depth == 0) {
            t_start = millis();
            steps = 0;
            if(timed_out) { timed_out = false; lua_sethook(L, l_hook, LUA_MASKCOUNT, kHookCount); }
        }
        depth++;
        lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
        bool ok = lua_pcall(L, 0, 0, 0) == LUA_OK;
        depth--;
        source = saved_source;
        if(!ok) {
            const char* msg = lua_tostring(L, -1);
            report(label, msg ? msg : "error");
        }
        lua_settop(L, top + 1);
        lua_setglobal(L, "event");
        return ok;
    }

    // A script of the project. One that never ends (an endless loop) was cut after timeout_ms at each run and run again
    // at once: the screen nearly stood still, touches a second late (review 3 FR2). Timed out kStopAfterTimeouts times in
    // a row, it is stopped until the project is loaded again, and the system log says so.
    bool run_script(Script* s, const Event& ev)
    {
        if(s->stopped) return false;
        const bool ok = call(s->ref, s->name, ev, s);
        if(ok || last_error.find("timed out (ran longer than") == std::string::npos) { s->timeouts = 0; return ok; }
        if(++s->timeouts >= kStopAfterTimeouts) {
            s->stopped = true;
            if(s->timer) lv_timer_pause(s->timer);
            report(s->name, "stopped: it timed out " + std::to_string(kStopAfterTimeouts) + " times in a row (an endless loop?); it runs again when the project is loaded again");
        }
        return false;
    }

    static void on_timer(lv_timer_t* t)
    {
        Script* s = static_cast<Script*>(lv_timer_get_user_data(t));
        Event ev;
        ev.trigger = "interval";
        s->owner->run_script(s, ev);
    }
};

namespace {

// "code": "..." or ["line 1", "line 2"] (JSON has no multi-line strings), or "file": "scripts/x.lua"
std::optional<std::string> script_source(const json& j, const std::string& base_dir, const std::string& name)
{
    if(const json* code = jget(j, "code")) {
        if(code->is_string()) return code->get<std::string>();
        if(code->is_array()) {
            std::string out;
            for(const json& line : *code) if(line.is_string()) { out += line.get<std::string>(); out += '\n'; }
            return out;
        }
    }
    std::string file = jstr(j, "file", "");
    if(file.empty()) { HML_WARN("script '%s' has neither \"code\" nor \"file\"", name.c_str()); return std::nullopt; }
    // only a file inside the project folder, as for pictures: a project is a folder that is checked,
    // deployed and shared as one (a "../other.lua" ran code that came with none of it). Read by the function
    // the list of what the project can do reads it with (capabilities.hpp): what runs is what was shown and agreed
    // to - "s.lua." (Windows opens s.lua) ran while the fingerprint knew nothing of the file (review 4 SEC12).
    // (the validator of every file a project names: project_files.hpp - it says the refusal in the log)
    if(project_file_path(file, base_dir, ("script '" + name + "'").c_str()).empty()) return std::nullopt;
    std::string text;
    switch(project_script_text(base_dir, file, text)) {
        case ScriptFile::Ok: return text;
        case ScriptFile::Outside: HML_ERROR("script '%s': '%s' is not the name of a file inside the project folder (not run)", name.c_str(), file.c_str()); break;
        case ScriptFile::Unreadable: HML_ERROR("script '%s': cannot read '%s'", name.c_str(), (base_dir + "/" + file).c_str()); break;
    }
    return std::nullopt;
}

} // namespace

ScriptEngine::ScriptEngine() : impl_(std::make_unique<Impl>()) {}
ScriptEngine::~ScriptEngine()
{
    if(impl_->L) impl_->close();            // timers / subscriptions belong to LVGL and the tag store: see clear()
}

void ScriptEngine::clear()
{
    Impl& m = *impl_;
    if(m.depth > 0) { HML_ERROR("scripts cannot be unloaded while one is running"); return; }
    tags().unsubscribe_group(SubGroup::Script);
    for(auto& s : m.scripts) if(s->timer) lv_timer_delete(s->timer);
    m.scripts.clear();
    m.inline_cache.clear();
    if(m.L) m.close();
    m.errors = 0;
    m.last_error.clear();
    m.refused_said.clear();
    m.run_writes.clear();
    m.read_initial = false;
}

int ScriptEngine::load(const json* list, const std::string& base_dir)
{
    Impl& m = *impl_;
    clear();
    if(m.depth > 0 || !list || !list->is_array()) return 0;

    int index = 0;
    for(const json& j : *list) {
        index++;
        if(!j.is_object() || !jbool(j, "enabled", true)) continue;
        auto s = std::make_unique<Impl::Script>();
        s->owner = &m;
        s->name = jstr(j, "name", "script" + std::to_string(index));
        if(m.find(s->name)) { HML_WARN("script '%s' defined twice, keeping the first", s->name.c_str()); continue; }

        auto code = script_source(j, base_dir, s->name);
        if(!code) continue;
        s->ref = m.compile(*code, s->name);
        if(s->ref == LUA_NOREF) continue;

        std::string trig = jstr(j, "trigger", "manual");
        Impl::Script* raw = s.get();
        if(iequals(trig, "startup")) s->trigger = Trigger::Startup;
        else if(iequals(trig, "interval")) {
            s->trigger = Trigger::Interval;
            double ms = jnum(j, "interval_ms", 1000);
            if(ms < 10) ms = 10;
            s->timer = lv_timer_create(&Impl::on_timer, static_cast<uint32_t>(ms), raw);
        }
        else if(iequals(trig, "tag")) {
            s->trigger = Trigger::Tag;
            std::vector<std::string> names;
            const json* tl = jget(j, "tags");
            if(tl && tl->is_array()) { for(const json& t : *tl) if(t.is_string()) names.push_back(t.get<std::string>()); }
            else if(tl && tl->is_string()) names.push_back(tl->get<std::string>());
            if(auto one = jstr_opt(j, "tag")) names.push_back(*one);
            if(names.empty()) HML_WARN("script '%s': trigger \"tag\" without \"tags\"", s->name.c_str());
            for(const std::string& n : names) {
                Tag* t = tags().find(n);
                if(!t) { HML_WARN("script '%s': unknown tag '%s'", s->name.c_str(), n.c_str()); continue; }
                Impl* mp = &m;
                t->subscribe(SubGroup::Script, [mp, raw](Tag& tag, const Value& v, const void* src) {
                    if(src == raw) return;              // the script's own write: no self-retrigger
                    Event ev;
                    ev.trigger = "tag";
                    ev.tag = tag.name();
                    ev.value = &v;
                    mp->run_script(raw, ev);
                });
            }
        }
        else if(iequals(trig, "screen_show") || iequals(trig, "screen_hide")) {
            s->trigger = iequals(trig, "screen_show") ? Trigger::ScreenShow : Trigger::ScreenHide;
            s->screen = jstr(j, "screen", "");
        }
        else if(!iequals(trig, "manual") && !iequals(trig, "none")) {
            HML_WARN("script '%s': unknown trigger '%s' (startup | interval | tag | screen_show | screen_hide | manual)", s->name.c_str(), trig.c_str());
        }
        m.scripts.push_back(std::move(s));
    }
    if(!m.scripts.empty()) HML_INFO("%d scripts loaded", static_cast<int>(m.scripts.size()));
    return static_cast<int>(m.scripts.size());
}

void ScriptEngine::run_startup()
{
    Impl& m = *impl_;
    for(size_t i = 0; i < m.scripts.size(); i++) {
        Impl::Script* s = m.scripts[i].get();
        if(s->trigger != Trigger::Startup) continue;
        Event ev;
        ev.trigger = "startup";
        m.run_script(s, ev);
    }
}

bool ScriptEngine::run(const std::string& name)
{
    Impl& m = *impl_;
    Impl::Script* s = m.find(name);
    if(!s) { HML_WARN("script: unknown script '%s'", name.c_str()); return false; }
    Event ev;
    ev.trigger = "action";
    return m.run_script(s, ev);
}

bool ScriptEngine::has(const std::string& name) const
{
    return impl_->find(name) != nullptr;
}

bool ScriptEngine::check(const std::string& code, const std::string& label)
{
    Impl& m = *impl_;
    auto it = m.inline_cache.find(code);
    if(it != m.inline_cache.end()) return true;
    int ref = m.compile(code, label);
    if(ref == LUA_NOREF) return false;
    m.inline_cache[code] = ref;
    return true;
}

bool ScriptEngine::exec(const std::string& code, const std::string& label)
{
    Impl& m = *impl_;
    if(!check(code, label)) return false;
    Event ev;
    ev.trigger = "action";
    return m.call(m.inline_cache[code], label, ev, &m);
}

void ScriptEngine::on_screen(const std::string& name, bool shown)
{
    Impl& m = *impl_;
    Trigger want = shown ? Trigger::ScreenShow : Trigger::ScreenHide;
    for(size_t i = 0; i < m.scripts.size(); i++) {
        Impl::Script* s = m.scripts[i].get();
        if(s->trigger != want || (!s->screen.empty() && s->screen != name)) continue;
        Event ev;
        ev.trigger = shown ? "screen_show" : "screen_hide";
        ev.screen = name;
        m.run_script(s, ev);
    }
}

size_t ScriptEngine::count() const { return impl_->scripts.size(); }
bool ScriptEngine::running() const { return impl_->depth > 0; }

void ScriptEngine::begin_list()
{
    Impl& m = *impl_;
    if(m.lists++ == 0 && m.depth == 0) { m.run_writes.clear(); m.read_initial = false; }
}

void ScriptEngine::end_list()
{
    Impl& m = *impl_;
    if(m.lists > 0 && --m.lists == 0 && m.depth == 0) { m.run_writes.clear(); m.read_initial = false; }
}

void ScriptEngine::note_write(const Tag& tag, const WriteResult& r)
{
    Impl& m = *impl_;
    if(m.lists == 0 || !r.ok()) return;
    if(r.rmw) m.run_writes.erase(&tag);
    else if(r.commanded) m.run_writes[&tag] = r.value;
}
int ScriptEngine::error_count() const { return impl_->errors; }
const std::string& ScriptEngine::last_error() const { return impl_->last_error; }
void ScriptEngine::set_timeout_ms(uint32_t ms) { impl_->timeout_ms = ms; }
void ScriptEngine::set_memory_limit(size_t bytes) { impl_->mem_limit = bytes; }
size_t ScriptEngine::memory_limit() const { return impl_->mem_limit; }
size_t ScriptEngine::memory_used() const { return impl_->L ? impl_->mem_used : 0; }

ScriptEngine& scripts()
{
    static ScriptEngine instance;
    return instance;
}

} // namespace hml
