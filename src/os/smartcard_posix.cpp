// os/smartcard.hpp on Linux and macOS: pcsc-lite, loaded when it is used.
#include "os/smartcard.hpp"

#include <type_traits>
#include <vector>

#include <dlfcn.h>

namespace hml::os::pcsc {

namespace {
// pcsc-lite: the types and numbers of its winscard.h
using Long = long;
using Ctx = long;
using LibCard = long;
struct State { const char* szReader; void* pvUserData; Dword dwCurrentState; Dword dwEventState; Dword cbAtr; unsigned char rgbAtr[33]; };
struct IoRequest { unsigned long dwProtocol; unsigned long cbPciLength; };
constexpr Dword SCARD_SCOPE_USER = 0, SCARD_SHARE_SHARED = 2, SCARD_PROTOCOL_T0 = 1, SCARD_PROTOCOL_T1 = 2, SCARD_LEAVE_CARD = 0;
struct Lib {
    Long (*establish)(Dword, const void*, const void*, Ctx*) = nullptr;
    Long (*release)(Ctx) = nullptr;
    Long (*cancel)(Ctx) = nullptr;
    Long (*list)(Ctx, const char*, char*, Dword*) = nullptr;
    Long (*wait)(Ctx, Dword, State*, Dword) = nullptr;
    Long (*connect)(Ctx, const char*, Dword, Dword, LibCard*, Dword*) = nullptr;
    Long (*transmit)(LibCard, const IoRequest*, const uint8_t*, Dword, IoRequest*, uint8_t*, Dword*) = nullptr;
    Long (*disconnect)(LibCard, Dword) = nullptr;
    const IoRequest* t0 = nullptr;
    const IoRequest* t1 = nullptr;
} lib;
} // namespace

const Result success = 0;
const Result e_timeout = static_cast<Long>(0x8010000A);
const Result e_no_readers = static_cast<Long>(0x8010002E);
const Dword state_unaware = 0;
const Dword state_changed = 0x2;
const Dword state_present = 0x20;

bool load(std::string* why)
{
    static bool tried = false, ok = false;
    if(tried) return ok;
    tried = true;
    void* h = dlopen("libpcsclite.so.1", RTLD_NOW | RTLD_LOCAL);
    if(!h) { *why = "libpcsclite.so.1 is not there (sudo apt install pcscd libpcsclite1)"; return false; }
    auto sym = [&](auto& f, const char* n) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(dlsym(h, n)); return f != nullptr; };
    ok = sym(lib.establish, "SCardEstablishContext") && sym(lib.release, "SCardReleaseContext") && sym(lib.cancel, "SCardCancel") &&
         sym(lib.list, "SCardListReaders") && sym(lib.wait, "SCardGetStatusChange") && sym(lib.connect, "SCardConnect") &&
         sym(lib.transmit, "SCardTransmit") && sym(lib.disconnect, "SCardDisconnect") && sym(lib.t0, "g_rgSCardT0Pci") && sym(lib.t1, "g_rgSCardT1Pci");
    if(!ok) *why = "libpcsclite.so.1 lacks a function it should have";
    return ok;
}
Result establish(Context* c)
{
    Ctx x = 0;
    const Result r = lib.establish(SCARD_SCOPE_USER, nullptr, nullptr, &x);
    *c = static_cast<Context>(x);
    return r;
}
Result release(Context c) { return lib.release(static_cast<Ctx>(c)); }
Result cancel(Context c) { return lib.cancel(static_cast<Ctx>(c)); }
Result list(Context c, char* buf, Dword* len) { return lib.list(static_cast<Ctx>(c), nullptr, buf, len); }
Result wait(Context c, Dword ms, ReaderState* s, Dword n)
{
    std::vector<State> st(n);
    for(Dword i = 0; i < n; i++) {
        st[i] = State{};
        st[i].szReader = s[i].reader;
        st[i].dwCurrentState = s[i].current_state;
        st[i].dwEventState = s[i].event_state;               // (as the array kept it: whatever the library leaves as it is)
    }
    const Result r = lib.wait(static_cast<Ctx>(c), ms, st.data(), n);
    for(Dword i = 0; i < n; i++) s[i].event_state = st[i].dwEventState;
    return r;
}
Result connect(Context c, const char* r, Card* h, Dword* proto)
{
    LibCard x = 0;
    const Result rc = lib.connect(static_cast<Ctx>(c), r, SCARD_SHARE_SHARED, SCARD_PROTOCOL_T0 | SCARD_PROTOCOL_T1, &x, proto);
    *h = static_cast<Card>(x);
    return rc;
}
Result transmit(Card h, Dword proto, const std::uint8_t* cmd, Dword n, std::uint8_t* resp, Dword* rlen)
{
    return lib.transmit(static_cast<LibCard>(h), proto == SCARD_PROTOCOL_T0 ? lib.t0 : lib.t1, cmd, n, nullptr, resp, rlen);
}
Result disconnect(Card h) { return lib.disconnect(static_cast<LibCard>(h), SCARD_LEAVE_CARD); }

} // namespace hml::os::pcsc
