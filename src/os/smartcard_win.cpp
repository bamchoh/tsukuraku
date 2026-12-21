// os/smartcard.hpp on Windows (winscard).
#include "os/smartcard.hpp"

#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winscard.h>

namespace hml::os::pcsc {

const Result success = SCARD_S_SUCCESS;
const Result e_timeout = SCARD_E_TIMEOUT;
const Result e_no_readers = SCARD_E_NO_READERS_AVAILABLE;
const Dword state_unaware = SCARD_STATE_UNAWARE;
const Dword state_changed = SCARD_STATE_CHANGED;
const Dword state_present = SCARD_STATE_PRESENT;

namespace {
SCARDCONTEXT ctx_of(Context c) { return static_cast<SCARDCONTEXT>(c); }
SCARDHANDLE card_of(Card h) { return static_cast<SCARDHANDLE>(h); }
} // namespace

bool load(std::string*) { return true; }
Result establish(Context* c)
{
    SCARDCONTEXT x = 0;
    const Result r = SCardEstablishContext(SCARD_SCOPE_USER, nullptr, nullptr, &x);
    *c = static_cast<Context>(x);
    return r;
}
Result release(Context c) { return SCardReleaseContext(ctx_of(c)); }
Result cancel(Context c) { return SCardCancel(ctx_of(c)); }
Result list(Context c, char* buf, Dword* len) { return SCardListReadersA(ctx_of(c), nullptr, buf, len); }
Result wait(Context c, Dword ms, ReaderState* s, Dword n)
{
    std::vector<SCARD_READERSTATEA> st(n);
    for(Dword i = 0; i < n; i++) {
        st[i] = SCARD_READERSTATEA{};
        st[i].szReader = s[i].reader;
        st[i].dwCurrentState = s[i].current_state;
        st[i].dwEventState = s[i].event_state;               // (as the array kept it: whatever the library leaves as it is)
    }
    const Result r = SCardGetStatusChangeA(ctx_of(c), ms, st.data(), n);
    for(Dword i = 0; i < n; i++) s[i].event_state = st[i].dwEventState;
    return r;
}
Result connect(Context c, const char* r, Card* h, Dword* proto)
{
    SCARDHANDLE x = 0;
    const Result rc = SCardConnectA(ctx_of(c), r, SCARD_SHARE_SHARED, SCARD_PROTOCOL_T0 | SCARD_PROTOCOL_T1, &x, proto);
    *h = static_cast<Card>(x);
    return rc;
}
Result transmit(Card h, Dword proto, const std::uint8_t* cmd, Dword n, std::uint8_t* resp, Dword* rlen)
{
    return SCardTransmit(card_of(h), proto == SCARD_PROTOCOL_T0 ? SCARD_PCI_T0 : SCARD_PCI_T1, cmd, n, nullptr, resp, rlen);
}
Result disconnect(Card h) { return SCardDisconnect(card_of(h), SCARD_LEAVE_CARD); }

} // namespace hml::os::pcsc
