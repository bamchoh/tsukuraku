#include "pcsc_reader.hpp"

#include <chrono>
#include <cstring>
#include <map>

#include "scanner.hpp"
#include "util.hpp"

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#  include <winscard.h>
#else
#  include <dlfcn.h>
#endif

namespace hml {

std::string pcsc_uid_hex(const uint8_t* resp, size_t len)
{
    if(!resp || len < 3 || resp[len - 2] != 0x90 || resp[len - 1] != 0x00) return "";
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for(size_t i = 0; i + 2 < len; i++) { out += hex[resp[i] >> 4]; out += hex[resp[i] & 0x0F]; }
    return out;
}

namespace {

// ---------------------------------------------------------------- the PC/SC calls of each system
#ifdef _WIN32
using Ctx = SCARDCONTEXT;
using Card = SCARDHANDLE;
using State = SCARD_READERSTATEA;
using Long = LONG;
using Dword = DWORD;
bool load_pcsc(std::string*) { return true; }
Long establish(Ctx* c) { return SCardEstablishContext(SCARD_SCOPE_USER, nullptr, nullptr, c); }
Long release(Ctx c) { return SCardReleaseContext(c); }
Long cancel(Ctx c) { return SCardCancel(c); }
Long list(Ctx c, char* buf, Dword* len) { return SCardListReadersA(c, nullptr, buf, len); }
Long wait(Ctx c, Dword ms, State* s, Dword n) { return SCardGetStatusChangeA(c, ms, s, n); }
Long connect(Ctx c, const char* r, Card* h, Dword* proto) { return SCardConnectA(c, r, SCARD_SHARE_SHARED, SCARD_PROTOCOL_T0 | SCARD_PROTOCOL_T1, h, proto); }
Long transmit(Card h, Dword proto, const uint8_t* cmd, Dword n, uint8_t* resp, Dword* rlen)
{
    return SCardTransmit(h, proto == SCARD_PROTOCOL_T0 ? SCARD_PCI_T0 : SCARD_PCI_T1, cmd, n, nullptr, resp, rlen);
}
Long disconnect(Card h) { return SCardDisconnect(h, SCARD_LEAVE_CARD); }
#else
// pcsc-lite (Linux), loaded when it is used: the types and numbers of its winscard.h
using Long = long;
using Dword = unsigned long;
using Ctx = long;
using Card = long;
struct State { const char* szReader; void* pvUserData; Dword dwCurrentState; Dword dwEventState; Dword cbAtr; unsigned char rgbAtr[33]; };
struct IoRequest { unsigned long dwProtocol; unsigned long cbPciLength; };
constexpr Dword SCARD_SCOPE_USER = 0, SCARD_SHARE_SHARED = 2, SCARD_PROTOCOL_T0 = 1, SCARD_PROTOCOL_T1 = 2, SCARD_LEAVE_CARD = 0;
constexpr Dword SCARD_STATE_UNAWARE = 0, SCARD_STATE_CHANGED = 0x2, SCARD_STATE_PRESENT = 0x20;
constexpr Long SCARD_S_SUCCESS = 0;
constexpr Long SCARD_E_TIMEOUT = static_cast<Long>(0x8010000A), SCARD_E_NO_READERS_AVAILABLE = static_cast<Long>(0x8010002E);
struct Lib {
    Long (*establish)(Dword, const void*, const void*, Ctx*) = nullptr;
    Long (*release)(Ctx) = nullptr;
    Long (*cancel)(Ctx) = nullptr;
    Long (*list)(Ctx, const char*, char*, Dword*) = nullptr;
    Long (*wait)(Ctx, Dword, State*, Dword) = nullptr;
    Long (*connect)(Ctx, const char*, Dword, Dword, Card*, Dword*) = nullptr;
    Long (*transmit)(Card, const IoRequest*, const uint8_t*, Dword, IoRequest*, uint8_t*, Dword*) = nullptr;
    Long (*disconnect)(Card, Dword) = nullptr;
    const IoRequest* t0 = nullptr;
    const IoRequest* t1 = nullptr;
} lib;
bool load_pcsc(std::string* why)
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
Long establish(Ctx* c) { return lib.establish(SCARD_SCOPE_USER, nullptr, nullptr, c); }
Long release(Ctx c) { return lib.release(c); }
Long cancel(Ctx c) { return lib.cancel(c); }
Long list(Ctx c, char* buf, Dword* len) { return lib.list(c, nullptr, buf, len); }
Long wait(Ctx c, Dword ms, State* s, Dword n) { return lib.wait(c, ms, s, n); }
Long connect(Ctx c, const char* r, Card* h, Dword* proto) { return lib.connect(c, r, SCARD_SHARE_SHARED, SCARD_PROTOCOL_T0 | SCARD_PROTOCOL_T1, h, proto); }
Long transmit(Card h, Dword proto, const uint8_t* cmd, Dword n, uint8_t* resp, Dword* rlen)
{
    return lib.transmit(h, proto == SCARD_PROTOCOL_T0 ? lib.t0 : lib.t1, cmd, n, nullptr, resp, rlen);
}
Long disconnect(Card h) { return lib.disconnect(h, SCARD_LEAVE_CARD); }
#endif

void pause_ms(std::atomic<bool>& stop, int ms)
{
    for(int i = 0; i < ms / 50 && !stop; i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

// The number of the card on the reader ("" when it gives none).
std::string read_uid(Ctx ctx, const char* reader)
{
    Card h = 0;
    Dword proto = 0;
    if(connect(ctx, reader, &h, &proto) != SCARD_S_SUCCESS) return "";
    static const uint8_t get_data[] = { 0xFF, 0xCA, 0x00, 0x00, 0x00 };
    uint8_t resp[64];
    Dword len = sizeof(resp);
    std::string uid;
    if(transmit(h, proto, get_data, sizeof(get_data), resp, &len) == SCARD_S_SUCCESS) uid = pcsc_uid_hex(resp, len);
    disconnect(h);
    return uid;
}

} // namespace

PcscReader& pcsc_reader()
{
    static PcscReader r;
    return r;
}

void PcscReader::start()
{
    if(thread_.joinable()) return;
    std::string why;
    if(!load_pcsc(&why)) { HML_WARN("pcsc: %s - IC card readers are not read", why.c_str()); return; }
    stop_ = false;
    thread_ = std::thread([this] { run(); });
}

void PcscReader::stop()
{
    if(!thread_.joinable()) return;
    stop_ = true;
    if(const intptr_t c = ctx_.load()) cancel(static_cast<Ctx>(c));
    thread_.join();
}

void PcscReader::run()
{
    Ctx ctx = 0;
    std::map<std::string, bool> present;                 // reader -> a card is on it (read once per touch)
    std::string said;                                    // (what was said about the readers: said once)
    while(!stop_) {
        if(!ctx) {
            if(establish(&ctx) != SCARD_S_SUCCESS) { ctx = 0; pause_ms(stop_, 3000); continue; }
            ctx_ = static_cast<intptr_t>(ctx);
        }
        char buf[4096];
        Dword len = sizeof(buf);
        const Long lr = list(ctx, buf, &len);
        std::vector<std::string> names;
        if(lr == SCARD_S_SUCCESS) for(const char* p = buf; *p && p < buf + len; p += std::strlen(p) + 1) names.emplace_back(p);
        std::string now = names.empty() ? "no reader" : "";
        for(const std::string& n : names) now += (now.empty() ? "" : ", ") + n;
        if(now != said) { HML_INFO("pcsc: %s", now.c_str()); said = now; }
        if(names.empty()) {
            if(lr != SCARD_S_SUCCESS && lr != SCARD_E_NO_READERS_AVAILABLE) { release(ctx); ctx = 0; ctx_ = 0; }   // (the service went away)
            pause_ms(stop_, 1000);
            continue;
        }
        std::vector<State> st(names.size());
        for(size_t i = 0; i < names.size(); i++) {
            std::memset(&st[i], 0, sizeof(State));
            st[i].szReader = names[i].c_str();
            st[i].dwCurrentState = SCARD_STATE_UNAWARE;
        }
        // the first call says how the readers are now; then wait for a change (a card, a reader plugged in or out: listed again)
        Long r = wait(ctx, 0, st.data(), static_cast<Dword>(st.size()));
        for(int round = 0; round < 20 && !stop_ && (r == SCARD_S_SUCCESS || r == SCARD_E_TIMEOUT); round++) {
            for(State& s : st) {
                const bool on = (s.dwEventState & SCARD_STATE_PRESENT) != 0;
                bool& was = present[s.szReader];
                if(on && !was) {
                    const std::string uid = read_uid(ctx, s.szReader);
                    if(!uid.empty()) scanner().deliver(uid);
                    else HML_WARN("pcsc: %s: a card whose number cannot be read", s.szReader);
                }
                was = on;
                s.dwCurrentState = s.dwEventState & ~static_cast<Dword>(SCARD_STATE_CHANGED);
            }
            r = wait(ctx, 500, st.data(), static_cast<Dword>(st.size()));
        }
        if(r != SCARD_S_SUCCESS && r != SCARD_E_TIMEOUT && !stop_) { release(ctx); ctx = 0; ctx_ = 0; pause_ms(stop_, 500); }
    }
    if(ctx) release(ctx);
    ctx_ = 0;
}

} // namespace hml
