#include "pcsc_reader.hpp"

#include <chrono>
#include <cstring>
#include <map>

#include "os/smartcard.hpp"
#include "scanner.hpp"
#include "util.hpp"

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

// (the PC/SC calls of each system: os/smartcard.hpp)
namespace pc = os::pcsc;
using Ctx = pc::Context;
using Card = pc::Card;
using Long = pc::Result;
using Dword = pc::Dword;
using State = pc::ReaderState;

void pause_ms(std::atomic<bool>& stop, int ms)
{
    for(int i = 0; i < ms / 50 && !stop; i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

// The number of the card on the reader ("" when it gives none).
std::string read_uid(Ctx ctx, const char* reader)
{
    Card h = 0;
    Dword proto = 0;
    if(pc::connect(ctx, reader, &h, &proto) != pc::success) return "";
    static const uint8_t get_data[] = { 0xFF, 0xCA, 0x00, 0x00, 0x00 };
    uint8_t resp[64];
    Dword len = sizeof(resp);
    std::string uid;
    if(pc::transmit(h, proto, get_data, sizeof(get_data), resp, &len) == pc::success) uid = pcsc_uid_hex(resp, len);
    pc::disconnect(h);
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
    if(!pc::load(&why)) { HML_WARN("pcsc: %s - IC card readers are not read", why.c_str()); return; }
    stop_ = false;
    thread_ = std::thread([this] { run(); });
}

void PcscReader::stop()
{
    if(!thread_.joinable()) return;
    stop_ = true;
    if(const intptr_t c = ctx_.load()) pc::cancel(static_cast<Ctx>(c));
    thread_.join();
}

void PcscReader::run()
{
    Ctx ctx = 0;
    std::map<std::string, bool> present;                 // reader -> a card is on it (read once per touch)
    std::string said;                                    // (what was said about the readers: said once)
    while(!stop_) {
        if(!ctx) {
            if(pc::establish(&ctx) != pc::success) { ctx = 0; pause_ms(stop_, 3000); continue; }
            ctx_ = static_cast<intptr_t>(ctx);
        }
        char buf[4096];
        Dword len = sizeof(buf);
        const Long lr = pc::list(ctx, buf, &len);
        std::vector<std::string> names;
        if(lr == pc::success) for(const char* p = buf; *p && p < buf + len; p += std::strlen(p) + 1) names.emplace_back(p);
        std::string now = names.empty() ? "no reader" : "";
        for(const std::string& n : names) now += (now.empty() ? "" : ", ") + n;
        if(now != said) { HML_INFO("pcsc: %s", now.c_str()); said = now; }
        if(names.empty()) {
            if(lr != pc::success && lr != pc::e_no_readers) { pc::release(ctx); ctx = 0; ctx_ = 0; }   // (the service went away)
            pause_ms(stop_, 1000);
            continue;
        }
        std::vector<State> st(names.size());
        for(size_t i = 0; i < names.size(); i++) {
            st[i].reader = names[i].c_str();
            st[i].current_state = pc::state_unaware;
        }
        // the first call says how the readers are now; then wait for a change (a card, a reader plugged in or out: listed again)
        Long r = pc::wait(ctx, 0, st.data(), static_cast<Dword>(st.size()));
        for(int round = 0; round < 20 && !stop_ && (r == pc::success || r == pc::e_timeout); round++) {
            for(State& s : st) {
                const bool on = (s.event_state & pc::state_present) != 0;
                bool& was = present[s.reader];
                if(on && !was) {
                    const std::string uid = read_uid(ctx, s.reader);
                    if(!uid.empty()) scanner().deliver(uid);
                    else HML_WARN("pcsc: %s: a card whose number cannot be read", s.reader);
                }
                was = on;
                s.current_state = s.event_state & ~static_cast<Dword>(pc::state_changed);
            }
            r = pc::wait(ctx, 500, st.data(), static_cast<Dword>(st.size()));
        }
        if(r != pc::success && r != pc::e_timeout && !stop_) { pc::release(ctx); ctx = 0; ctx_ = 0; pause_ms(stop_, 500); }
    }
    if(ctx) pc::release(ctx);
    ctx_ = 0;
}

} // namespace hml
