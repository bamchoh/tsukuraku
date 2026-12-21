#pragma once
// PC/SC, the calls the IC card reader (pcsc_reader.cpp) makes (issue #1005, stage 3). os/smartcard_win.cpp: winscard
// (part of Windows); os/smartcard_posix.cpp: pcsc-lite, loaded when it is first used (libpcsclite.so.1) - the runtime
// is built without it.
#include <cstdint>
#include <string>

namespace hml::os::pcsc {

using Result = long;                       // LONG
using Dword = unsigned long;               // DWORD
using Context = std::intptr_t;             // SCARDCONTEXT
using Card = std::intptr_t;                // SCARDHANDLE

// A reader, for wait(): the name and the state the caller knows of; wait() says the state now.
struct ReaderState {
    const char* reader = nullptr;
    Dword current_state = 0;
    Dword event_state = 0;
};

extern const Result success;               // SCARD_S_SUCCESS
extern const Result e_timeout;             // SCARD_E_TIMEOUT
extern const Result e_no_readers;          // SCARD_E_NO_READERS_AVAILABLE
extern const Dword state_unaware;          // SCARD_STATE_UNAWARE
extern const Dword state_changed;          // SCARD_STATE_CHANGED
extern const Dword state_present;          // SCARD_STATE_PRESENT

// Loads PC/SC where it is a library of its own (once; the answer is kept). False: why says why.
bool load(std::string* why);
Result establish(Context* c);              // SCardEstablishContext(SCARD_SCOPE_USER)
Result release(Context c);
Result cancel(Context c);                  // a wait() of another thread returns
Result list(Context c, char* buf, Dword* len);                // the names of the readers, each ended by '\0'
Result wait(Context c, Dword ms, ReaderState* s, Dword n);    // SCardGetStatusChange
Result connect(Context c, const char* reader, Card* h, Dword* proto);           // shared, T=0 or T=1
Result transmit(Card h, Dword proto, const std::uint8_t* cmd, Dword n, std::uint8_t* resp, Dword* rlen);
Result disconnect(Card h);                 // the card is left as it is

} // namespace hml::os::pcsc
