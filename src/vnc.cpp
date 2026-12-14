#include "vnc.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <memory>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <sstream>
#include <thread>
#include "mbedtls/des.h"
#include "deploy_link.hpp"
#include "deploy_service.hpp"
#include "operation_log.hpp"
#include "system_settings.hpp"
#include "tag.hpp"
#include "util.hpp"

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
using sock_t = SOCKET;
static const sock_t kBadSock = INVALID_SOCKET;
static void close_sock(sock_t s) { closesocket(s); }
static void cut_sock(sock_t s) { shutdown(s, SD_BOTH); }
static void send_timeout(sock_t s, int ms) { DWORD t = static_cast<DWORD>(ms); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&t), sizeof(t)); }
using sockopt_int = DWORD;
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <unistd.h>
using sock_t = int;
static const sock_t kBadSock = -1;
static void close_sock(sock_t s) { close(s); }
static void cut_sock(sock_t s) { shutdown(s, SHUT_RDWR); }
static void send_timeout(sock_t s, int ms) { timeval t{ ms / 1000, (ms % 1000) * 1000 }; setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof(t)); }
using sockopt_int = int;
#endif

// TCP keep-alive on the viewer's socket: a viewer that is gone without closing (cable out, WiFi out of range) is
// found by the system after about 10 s (5 s idle, then 3 probes 2 s apart) and the connection ends.
static void keep_alive(sock_t s)
{
    sockopt_int on = 1;
    setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, reinterpret_cast<const char*>(&on), sizeof(on));
#ifdef TCP_KEEPIDLE
    sockopt_int idle = 5;
    setsockopt(s, IPPROTO_TCP, TCP_KEEPIDLE, reinterpret_cast<const char*>(&idle), sizeof(idle));
#endif
#ifdef TCP_KEEPINTVL
    sockopt_int intvl = 2;
    setsockopt(s, IPPROTO_TCP, TCP_KEEPINTVL, reinterpret_cast<const char*>(&intvl), sizeof(intvl));
#endif
#ifdef TCP_KEEPCNT
    sockopt_int cnt = 3;
    setsockopt(s, IPPROTO_TCP, TCP_KEEPCNT, reinterpret_cast<const char*>(&cnt), sizeof(cnt));
#endif
}

namespace hml {

// ---------------------------------------------------------------- pieces without I/O

std::vector<uint8_t> vnc_auth_response(const uint8_t challenge[16], const std::string& password)
{
    uint8_t key[8] = {};
    for(size_t i = 0; i < 8 && i < password.size(); i++) {
        uint8_t b = static_cast<uint8_t>(password[i]), r = 0;
        for(int k = 0; k < 8; k++) if(b & (1u << k)) r = static_cast<uint8_t>(r | (0x80u >> k));
        key[i] = r;
    }
    std::vector<uint8_t> out(16);
    mbedtls_des_context ctx;
    mbedtls_des_init(&ctx);
    mbedtls_des_setkey_enc(&ctx, key);
    mbedtls_des_crypt_ecb(&ctx, challenge, out.data());
    mbedtls_des_crypt_ecb(&ctx, challenge + 8, out.data() + 8);
    mbedtls_des_free(&ctx);
    return out;
}

bool VncLockout::locked(uint32_t addr, Clock::time_point now) const
{
    const auto it = fails_.find(addr);
    return it != fails_.end() && now < it->second.until;
}

int VncLockout::wrong_answer_ms(Clock::time_point now) const { return now < all_until_ ? kWrongAllMs : kWrongMs; }

void VncLockout::wrong(uint32_t addr, Clock::time_point now)
{
    if(fails_.size() >= kAddresses && !fails_.count(addr)) {
        // (bounded: the one that failed longest ago goes)
        auto oldest = fails_.begin();
        for(auto it = fails_.begin(); it != fails_.end(); ++it) if(it->second.last < oldest->second.last) oldest = it;
        fails_.erase(oldest);
    }
    Fail& f = fails_[addr];
    f.last = now;
    if(++f.n >= kLimit) { f.n = 0; f.until = now + std::chrono::milliseconds(kPauseMs); }
    if(++in_a_row_ >= kLimitAll) { in_a_row_ = 0; all_until_ = now + std::chrono::milliseconds(kPauseAllMs); }
}

void VncLockout::right(uint32_t addr)
{
    fails_.erase(addr);
    in_a_row_ = 0;
}

void VncPixelFormat::write(uint8_t o[16]) const
{
    o[0] = bpp; o[1] = depth; o[2] = big_endian; o[3] = true_colour;
    o[4] = static_cast<uint8_t>(r_max >> 8); o[5] = static_cast<uint8_t>(r_max);
    o[6] = static_cast<uint8_t>(g_max >> 8); o[7] = static_cast<uint8_t>(g_max);
    o[8] = static_cast<uint8_t>(b_max >> 8); o[9] = static_cast<uint8_t>(b_max);
    o[10] = r_shift; o[11] = g_shift; o[12] = b_shift; o[13] = o[14] = o[15] = 0;
}

VncPixelFormat VncPixelFormat::read(const uint8_t i[16])
{
    VncPixelFormat f;
    f.bpp = i[0]; f.depth = i[1]; f.big_endian = i[2]; f.true_colour = i[3];
    f.r_max = static_cast<uint16_t>((i[4] << 8) | i[5]);
    f.g_max = static_cast<uint16_t>((i[6] << 8) | i[7]);
    f.b_max = static_cast<uint16_t>((i[8] << 8) | i[9]);
    f.r_shift = i[10]; f.g_shift = i[11]; f.b_shift = i[12];
    return f;
}

bool VncPixelFormat::usable() const
{
    if(!true_colour || (bpp != 8 && bpp != 16 && bpp != 32)) return false;
    if(r_max == 0 || g_max == 0 || b_max == 0) return false;
    return r_shift < bpp && g_shift < bpp && b_shift < bpp;
}

void vnc_convert(const uint8_t* p, size_t pixels, const VncPixelFormat& f, std::vector<uint8_t>& out)
{
    const VncPixelFormat ours;
    const size_t at = out.size();
    out.resize(at + pixels * static_cast<size_t>(f.bytes()));
    uint8_t* o = out.data() + at;
    // (the usual case: the viewer takes our own layout, the bytes are copied as they are)
    if(f.bpp == 32 && !f.big_endian && f.r_max == 255 && f.g_max == 255 && f.b_max == 255 && f.r_shift == ours.r_shift && f.g_shift == ours.g_shift && f.b_shift == ours.b_shift) {
        std::memcpy(o, p, pixels * 4);
        return;
    }
    for(size_t i = 0; i < pixels; i++, p += 4) {
        const uint32_t v = ((p[2] * static_cast<uint32_t>(f.r_max) + 127) / 255) << f.r_shift |
                           ((p[1] * static_cast<uint32_t>(f.g_max) + 127) / 255) << f.g_shift |
                           ((p[0] * static_cast<uint32_t>(f.b_max) + 127) / 255) << f.b_shift;
        if(f.bpp == 8) *o++ = static_cast<uint8_t>(v);
        else if(f.bpp == 16) {
            if(f.big_endian) { *o++ = static_cast<uint8_t>(v >> 8); *o++ = static_cast<uint8_t>(v); }
            else { *o++ = static_cast<uint8_t>(v); *o++ = static_cast<uint8_t>(v >> 8); }
        }
        else if(f.big_endian) { *o++ = static_cast<uint8_t>(v >> 24); *o++ = static_cast<uint8_t>(v >> 16); *o++ = static_cast<uint8_t>(v >> 8); *o++ = static_cast<uint8_t>(v); }
        else { *o++ = static_cast<uint8_t>(v); *o++ = static_cast<uint8_t>(v >> 8); *o++ = static_cast<uint8_t>(v >> 16); *o++ = static_cast<uint8_t>(v >> 24); }
    }
}

void vnc_cursor(const VncPixelFormat& f, std::vector<uint8_t>& out)
{
    // X = black, . = white, the rest is not drawn; the tip (0, 0) is the hot spot
    static const char* const kArrow[kVncCursorH] = {
        "X           ",
        "XX          ",
        "X.X         ",
        "X..X        ",
        "X...X       ",
        "X....X      ",
        "X.....X     ",
        "X......X    ",
        "X.......X   ",
        "X........X  ",
        "X.........X ",
        "X......XXXXX",
        "X...X..X    ",
        "X..X X..X   ",
        "X.X  X..X   ",
        "XX    X..X  ",
        "X     X..X  ",
        "       XX   ",
    };
    auto put16 = [&](int v) { out.push_back(static_cast<uint8_t>(v >> 8)); out.push_back(static_cast<uint8_t>(v)); };
    put16(0); put16(0); put16(kVncCursorW); put16(kVncCursorH);
    out.push_back(0xFF); out.push_back(0xFF); out.push_back(0xFF); out.push_back(0x11);      // -239
    std::vector<uint8_t> px(static_cast<size_t>(kVncCursorW) * kVncCursorH * 4, 0);
    for(int y = 0; y < kVncCursorH; y++)
        for(int x = 0; x < kVncCursorW; x++)
            if(kArrow[y][x] == '.') std::fill_n(px.begin() + (static_cast<size_t>(y) * kVncCursorW + x) * 4, 3, static_cast<uint8_t>(255));
    vnc_convert(px.data(), px.size() / 4, f, out);
    for(int y = 0; y < kVncCursorH; y++)
        for(int x0 = 0; x0 < kVncCursorW; x0 += 8) {
            uint8_t m = 0;
            for(int x = x0; x < x0 + 8 && x < kVncCursorW; x++) if(kArrow[y][x] != ' ') m = static_cast<uint8_t>(m | (0x80 >> (x - x0)));
            out.push_back(m);
        }
}

std::vector<VncRect> vnc_diff(const uint8_t* a, const uint8_t* b, int width, int height, int tile)
{
    std::vector<VncRect> out;
    for(int ty = 0; ty < height; ty += tile) {
        const int th = std::min(tile, height - ty);
        int run_x = -1;
        for(int tx = 0; tx < width; tx += tile) {
            const int tw = std::min(tile, width - tx);
            bool changed = false;
            for(int y = ty; y < ty + th && !changed; y++) {
                const size_t off = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(tx)) * 4;
                changed = std::memcmp(a + off, b + off, static_cast<size_t>(tw) * 4) != 0;
            }
            if(changed && run_x < 0) run_x = tx;
            if(!changed && run_x >= 0) { out.push_back({ run_x, ty, tx - run_x, th }); run_x = -1; }
        }
        if(run_x >= 0) out.push_back({ run_x, ty, width - run_x, th });      // (a run that reaches the right edge)
    }
    return out;
}

bool capture_display(lv_display_t* disp, std::vector<uint8_t>& xrgb, int& width, int& height)
{
    lv_draw_buf_t* buf = lv_snapshot_take(lv_display_get_screen_active(disp), LV_COLOR_FORMAT_XRGB8888);
    if(!buf) return false;
    const uint32_t w = buf->header.w, h = buf->header.h;
    xrgb.resize(static_cast<size_t>(w) * h * 4);
    for(uint32_t y = 0; y < h; y++) std::memcpy(xrgb.data() + static_cast<size_t>(y) * w * 4, static_cast<const uint8_t*>(buf->data) + y * buf->header.stride, static_cast<size_t>(w) * 4);
    lv_draw_buf_destroy(buf);
    // what is on the top layer (dialogs) and the system layer (screen saver) is over the screen
    for(lv_obj_t* top : { lv_display_get_layer_top(disp), lv_display_get_layer_sys(disp) }) {
        if(!top || lv_obj_get_child_count(top) == 0) continue;
        lv_draw_buf_t* ov = lv_snapshot_take(top, LV_COLOR_FORMAT_ARGB8888);
        if(!ov) continue;
        const uint32_t ow = std::min<uint32_t>(ov->header.w, w), oh = std::min<uint32_t>(ov->header.h, h);
        for(uint32_t y = 0; y < oh; y++) {
            uint8_t* d = xrgb.data() + static_cast<size_t>(y) * w * 4;
            const uint8_t* o = static_cast<const uint8_t*>(ov->data) + y * ov->header.stride;
            for(uint32_t x = 0; x < ow; x++) {
                const uint32_t a = o[x * 4 + 3];
                if(a == 0) continue;
                for(int c = 0; c < 3; c++) d[x * 4 + c] = static_cast<uint8_t>((o[x * 4 + c] * a + d[x * 4 + c] * (255 - a)) / 255);
            }
        }
        lv_draw_buf_destroy(ov);
    }
    for(size_t i = 3; i < xrgb.size(); i += 4) xrgb[i] = 0;      // (the unused byte: always the same, for the comparison of frames)
    width = static_cast<int>(w);
    height = static_cast<int>(h);
    return true;
}

// ---------------------------------------------------------------- the server

namespace {

constexpr int kPressBeatMs = 1000;       // while a button is held: an update at least this often (the viewer answers)

bool wait_readable(sock_t s, int ms)
{
    fd_set set; FD_ZERO(&set); FD_SET(s, &set);
    timeval tv{ ms / 1000, (ms % 1000) * 1000 };
    return select(static_cast<int>(s + 1), &set, nullptr, nullptr, &tv) > 0;
}

void put16(std::vector<uint8_t>& b, int v) { b.push_back(static_cast<uint8_t>(v >> 8)); b.push_back(static_cast<uint8_t>(v)); }
void put32(std::vector<uint8_t>& b, uint32_t v) { for(int s = 24; s >= 0; s -= 8) b.push_back(static_cast<uint8_t>(v >> s)); }

} // namespace

VncSettings vnc_settings(const json* section, const json* local)
{
    VncSettings s;
    const bool has = section && section->is_object(), mine = local && local->is_object();
    s.wanted = has && jbool(*section, "enabled", false);
    s.allowed = !mine || jbool(*local, "enabled", true);
    s.enabled = s.wanted && s.allowed;
    if(has) s.port = static_cast<int>(std::clamp(jnum(*section, "port", 5900), 0.0, 65535.0));
    s.project_password = has && !jstr(*section, "password", "").empty();
    if(mine) s.password = jstr(*local, "password", "");
    // (System > Remote takes no shorter one; a file edited by hand must not open the device with "1")
    if(!s.password.empty() && s.password.size() < kVncMinPassword) { s.password.clear(); s.short_password = true; }
    s.view_only = (has && jbool(*section, "view_only", false)) || (mine && jbool(*local, "view_only", false));
    return s;
}

// One viewer's connection: plain, or TLS once VeNCrypt has started it. (buf: what TLS gave and was not read yet)
struct Link {
    sock_t sock = kBadSock;
    std::unique_ptr<DeployConn> tls;
    std::string buf;
    bool broken = false;
    void close() { tls.reset(); close_sock(sock); }          // (TLS first: its goodbye goes out on the socket)
};

struct VncServer::Impl {
    // what start() was given (set_local() starts again with it)
    json        section, local;
    std::string store;
    VncSettings cfg;

    // configuration
    int         port = 5900;
    std::string password, title;
    bool        view_only = false;
    lv_display_t* disp = nullptr;
    int         width = 0, height = 0;

    sock_t      listen_sock = kBadSock;
    std::atomic<sock_t> client_sock{ kBadSock };   // the viewer being served (stop() cuts it: a viewer that stopped reading held the stop)
    int         bound_port = 0;
    std::thread thread;
    std::atomic<bool> running{ false };

    // between the UI thread and the server thread
    std::mutex  mu;
    std::vector<uint8_t> frame;          // the newest capture
    uint64_t    seq = 0;                 // counts the captures that differ
    std::atomic<bool> want_frame{ false };
    std::atomic<bool> connected{ false };
    std::atomic<int>  px{ 0 }, py{ 0 };
    std::atomic<bool> pressed{ false };
    std::string peer;                    // guarded by mu
    int         logged = 0;              // UI thread: what was last put into the log (0 nobody, 1 a viewer)

    lv_timer_t* timer = nullptr;
    lv_indev_t* indev = nullptr;
    uint32_t    last_capture = 0;
    std::vector<uint8_t> scratch;

    // TLS (VeNCrypt X509Vnc, #620): a viewer from another machine must come this way - nothing of the screen and no
    // password goes over the network in the clear. The certificate is the device's own (the one of Direct deploy),
    // made or read when the first viewer from the network comes.
    std::string keys_dir;
    std::mutex  id_mu;
    DeployIdentity identity;
    int         has_identity = 0;            // 0 not looked at yet, 1 there, -1 cannot be had
    std::atomic<bool> peers_remote{ false }; // (tests: a viewer from 127.0.0.1 is taken for one from the network)
    bool load_identity()
    {
        std::lock_guard<std::mutex> l(id_mu);
        if(has_identity == 0) {
            std::string err;
            has_identity = deploy_identity(std::filesystem::u8path(keys_dir.empty() ? device_data_dir() : keys_dir), "device", "hml-device", identity, &err) ? 1 : -1;
            if(has_identity < 0) HML_ERROR("remote: no certificate for encrypted viewers: %s", err.c_str());
        }
        return has_identity > 0;
    }

    VncLockout  lockout;                 // wrong passwords, per address of the viewer (lock_mu: the threads of the handshakes)
    std::mutex  lock_mu;
    // A viewer that has connected and is not let in yet: its handshake runs on a thread of its own. It ran on the server
    // thread, and a viewer that connected and said nothing (or took its time with the password) kept everybody else
    // out for up to a minute. At most kMaxPending at a time: one more takes the place of the oldest.
    struct Pending {
        sock_t      sock = kBadSock;
        Link        link;                // what is read and written: the socket, or TLS over it
        uint32_t    from = 0;
        std::string ip;
        std::thread thread;
        std::atomic<bool> done{ false };
        std::atomic<bool> cancel{ false };   // it gives its place: the handshake ends at its next look (within 100 ms)
        bool        ok = false;          // (read after done)
    };
    static constexpr size_t kMaxPending = 8;
    std::deque<std::unique_ptr<Pending>> pending;      // server thread
    std::deque<std::unique_ptr<Pending>> ready;        // let in, waiting to be served (one viewer at a time)
    std::atomic<int> press_silence_ms{ kVncPressSilenceMs };
    std::atomic<int> wrong_answer_ms{ VncLockout::kWrongMs };      // (tests: shorter)

    // ---- UI thread
    // The pointer of the viewer is read by LVGL's own timer - through this: while it is read (and its events run: a
    // click of the viewer on Apply of System > Remote ends in stop()) it must not be deleted. LVGL goes on with the
    // pointer after the event (review 5 SEC2: heap-use-after-free). stop() leaves it then (parked); start() takes it
    // again, and one that nobody took again is deleted here, when LVGL is done with it.
    bool reading = false, parked = false;
    static void on_read_timer(lv_timer_t* t)
    {
        lv_indev_t* indev = static_cast<lv_indev_t*>(lv_timer_get_user_data(t));
        Impl* m = static_cast<Impl*>(lv_indev_get_user_data(indev));
        m->reading = true;
        lv_indev_read_timer_cb(t);
        m->reading = false;
        if(!m->parked) return;
        m->parked = false;
        if(!m->running && m->indev == indev) { m->indev = nullptr; lv_indev_delete(indev); }   // (with it this timer: nothing of it is used after)
    }
    static void on_timer(lv_timer_t* t) { static_cast<Impl*>(lv_timer_get_user_data(t))->tick(); }
    static void on_read(lv_indev_t* indev, lv_indev_data_t* data)
    {
        Impl* m = static_cast<Impl*>(lv_indev_get_user_data(indev));
        data->point.x = m->px;
        data->point.y = m->py;
        data->state = m->pressed && m->connected ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    }
    void tick()
    {
        const int now = connected ? 1 : 0;
        if(now != logged) {
            logged = now;
            std::string who;
            { std::lock_guard<std::mutex> l(mu); who = peer; }
            HML_INFO("remote: viewer %s %s", who.c_str(), now ? "connected" : "disconnected");
            operation_log().record("remote", now ? "connected" : "disconnected", "", who);
        }
        if(!connected || !want_frame) return;
        if(millis() - last_capture < 120) return;
        last_capture = millis();
        int w = 0, h = 0;
        if(!capture_display(disp, scratch, w, h) || w != width || h != height) return;
        std::lock_guard<std::mutex> l(mu);
        if(scratch != frame) { frame.swap(scratch); seq++; }
    }

    // ---- server thread
    // something to read within ms (or the link broke: the read that follows says so)
    bool readable(Link& l, int ms)
    {
        if(!l.tls) return wait_readable(l.sock, ms);
        if(!l.buf.empty() || l.broken) return true;
        char tmp[4096];
        const int n = l.tls->read_some(tmp, sizeof(tmp), ms);
        if(n > 0) l.buf.append(tmp, static_cast<size_t>(n));
        if(n < 0) l.broken = true;
        return n != 0;
    }
    bool read_exact(Link& l, uint8_t* b, int n, int timeout_ms, const std::atomic<bool>* cancel = nullptr)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
        while(n > 0) {
            if(!l.buf.empty()) {
                const int k = std::min(n, static_cast<int>(l.buf.size()));
                std::memcpy(b, l.buf.data(), static_cast<size_t>(k));
                l.buf.erase(0, static_cast<size_t>(k));
                b += k; n -= k;
                continue;
            }
            if(l.broken || !running || (cancel && *cancel) || std::chrono::steady_clock::now() > deadline) return false;
            if(!readable(l, 100)) continue;
            if(l.tls) continue;                              // (what came is in buf)
            const int r = static_cast<int>(recv(l.sock, reinterpret_cast<char*>(b), n, 0));
            if(r <= 0) return false;
            b += r; n -= r;
        }
        return true;
    }
    bool send_all(Link& l, const uint8_t* b, size_t n)
    {
        if(l.tls) return !l.broken && l.tls->write(b, n);
        return send_all(l.sock, b, n);
    }
    bool send_all(Link& l, const std::vector<uint8_t>& b) { return send_all(l, b.data(), b.size()); }
    bool send_all(sock_t c, const uint8_t* b, size_t n)
    {
        while(n > 0) {
            const int r = static_cast<int>(send(c, reinterpret_cast<const char*>(b), static_cast<int>(std::min<size_t>(n, 1 << 20)), 0));
            if(r <= 0) return false;
            b += r; n -= static_cast<size_t>(r);
        }
        return true;
    }
    bool send_all(sock_t c, const std::vector<uint8_t>& b) { return send_all(c, b.data(), b.size()); }

    // the handshakes that ended: let in -> ready, else closed
    void reap()
    {
        for(auto it = pending.begin(); it != pending.end();) {
            Pending& p = **it;
            if(!p.done) { ++it; continue; }
            if(p.thread.joinable()) p.thread.join();
            if(p.ok) ready.push_back(std::move(*it));
            else p.link.close();
            it = pending.erase(it);
        }
    }
    void drop(std::unique_ptr<Pending> p)
    {
        p->cancel = true;                                // (a socket shut down on this side is not "readable" everywhere)
        cut_sock(p->sock);
        if(p->thread.joinable()) p->thread.join();
        p->link.close();
    }

    void run()
    {
        while(running) {
            reap();
            if(!ready.empty()) {
                std::unique_ptr<Pending> p = std::move(ready.front());
                ready.pop_front();
                { std::lock_guard<std::mutex> l(mu); peer = p->ip; }
                client_sock = p->sock;
                if(!running) cut_sock(p->sock);          // (stop() came between the handshake and here)
                serve(p->link);
                client_sock = kBadSock;
                connected = false;
                want_frame = false;
                pressed = false;
                p->link.close();
                continue;
            }
            if(!wait_readable(listen_sock, pending.empty() ? 100 : 20)) continue;
            sockaddr_in addr{};
            socklen_t len = sizeof(addr);
            sock_t c = accept(listen_sock, reinterpret_cast<sockaddr*>(&addr), &len);
            if(c == kBadSock) continue;
            char ip[64] = "?";
            inet_ntop(AF_INET, &addr.sin_addr, ip, sizeof(ip));
            const bool loopback = (ntohl(addr.sin_addr.s_addr) >> 24) == 127;
            if(password.empty() && !loopback) {         // (the socket is bound to 127.0.0.1 then; this is the second lock)
                close_sock(c);
                continue;
            }
            int one = 1;
            setsockopt(c, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
            // a viewer that stops reading: a frame that cannot be sent in 5 s ends the connection (it held
            // the server, and with it the stop of the runtime and the restart after a deploy)
            send_timeout(c, 5000);
            keep_alive(c);
            if(pending.size() + ready.size() >= kMaxPending) {
                if(!pending.empty()) { auto old = std::move(pending.front()); pending.pop_front(); drop(std::move(old)); }
                else { ready.front()->link.close(); ready.pop_front(); }
            }
            auto p = std::make_unique<Pending>();
            p->sock = c;
            p->link.sock = c;
            p->from = ntohl(addr.sin_addr.s_addr);
            p->ip = ip;
            Pending* raw = p.get();
            p->thread = std::thread([this, raw] { raw->ok = handshake(raw->link, raw->from, raw->ip, raw->cancel); raw->done = true; });
            pending.push_back(std::move(p));
        }
        while(!pending.empty()) { auto p = std::move(pending.front()); pending.pop_front(); drop(std::move(p)); }
        for(auto& p : ready) p->link.close();
        ready.clear();
    }

    // RFB version, security, ClientInit / ServerInit. False = the viewer is not let in. (A thread of its own: Pending.)
    // Security (#620): from this machine itself (an SSH tunnel) as before - none without a password, else the VNC
    // password. From the network only VeNCrypt X509Vnc: TLS with the device's certificate, the VNC password inside.
    // A viewer that cannot do it is told so and not let in (the picture and the password went over the LAN in the clear).
    bool handshake(Link& l, uint32_t from, const std::string& ip, const std::atomic<bool>& cancel)
    {
        if(!send_all(l, reinterpret_cast<const uint8_t*>("RFB 003.008\n"), 12)) return false;
        uint8_t v[12];
        if(!read_exact(l, v, 12, 10000, &cancel) || std::memcmp(v, "RFB 003.00", 10) != 0) return false;
        const int minor = v[10] >= '8' ? 8 : v[10] == '7' ? 7 : 3;
        const bool loopback = (from >> 24) == 127 && !peers_remote;
        const bool tls = !password.empty() && !loopback;
        const uint8_t type = tls ? 19 : password.empty() ? 1 : 2;
        // no way in: RFB says why (3.3: type 0 and the reason; 3.7 and 3.8: no types and the reason)
        auto refuse = [&](const std::string& why) {
            std::vector<uint8_t> r;
            if(minor == 3) put32(r, 0); else r.push_back(0);
            put32(r, static_cast<uint32_t>(why.size()));
            r.insert(r.end(), why.begin(), why.end());
            send_all(l, r);
            HML_WARN("remote: a viewer from %s is not let in: %s", ip.c_str(), why.c_str());
            return false;
        };
        if(tls && minor == 3) return refuse("This viewer cannot encrypt (RFB 3.3). Use one with VeNCrypt (TigerVNC), or an SSH tunnel.");
        if(tls && !load_identity()) return refuse("The device has no certificate for an encrypted connection (see its log).");
        if(minor == 3) { const uint8_t m[4] = { 0, 0, 0, type }; if(!send_all(l, m, 4)) return false; }
        else {
            const uint8_t m[2] = { 1, type };
            uint8_t chosen = 0;
            if(!send_all(l, m, 2) || !read_exact(l, &chosen, 1, 10000, &cancel)) return false;
            if(chosen != type) {
                if(tls) HML_WARN("remote: a viewer from %s cannot encrypt (VeNCrypt): not let in. Use TigerVNC, or an SSH tunnel.", ip.c_str());
                return false;
            }
        }
        if(tls) {
            // VeNCrypt 0.2: version, ok, one subtype (X509Vnc = 261), the viewer's choice, "1" - then TLS
            uint8_t ver[2], sub[4];
            const uint8_t mine[2] = { 0, 2 };
            if(!send_all(l, mine, 2) || !read_exact(l, ver, 2, 10000, &cancel)) return false;
            if(ver[0] != 0 || ver[1] != 2) { const uint8_t no = 0xFF; send_all(l, &no, 1); return false; }
            const uint8_t list[6] = { 0, 1, 0, 0, 1, 5 };
            if(!send_all(l, list, 6) || !read_exact(l, sub, 4, 10000, &cancel)) return false;
            if(sub[0] != 0 || sub[1] != 0 || sub[2] != 1 || sub[3] != 5) return false;
            const uint8_t go = 1;
            if(!send_all(l, &go, 1)) return false;
            DeployIdentity me;
            { std::lock_guard<std::mutex> g(id_mu); me = identity; }
            auto conn = std::make_unique<DeployConn>();
            conn->set_cancel(&cancel);
            std::string err;
            if(!conn->accept(static_cast<std::intptr_t>(l.sock), me, 15000, &err, false)) {
                HML_WARN("remote: TLS with the viewer from %s failed: %s", ip.c_str(), err.c_str());
                return false;
            }
            conn->set_deadline(0);
            send_timeout(l.sock, 5000);                  // (accept set its own)
            l.tls = std::move(conn);
        }
        bool ok = true;
        std::string reason;
        if(type != 1) {
            { std::lock_guard<std::mutex> g(lock_mu); if(lockout.locked(from, std::chrono::steady_clock::now())) { ok = false; reason = "Too many wrong passwords. Try again later."; } }
            uint8_t challenge[16], answer[16];
            std::random_device rd;
            for(uint8_t& b : challenge) b = static_cast<uint8_t>(rd());
            if(!send_all(l, challenge, 16) || !read_exact(l, answer, 16, 30000, &cancel)) return false;
            if(ok) {
                const std::vector<uint8_t> want = vnc_auth_response(challenge, password);
                uint8_t diff = 0;
                for(int i = 0; i < 16; i++) diff = static_cast<uint8_t>(diff | (want[static_cast<size_t>(i)] ^ answer[i]));
                ok = diff == 0;
                if(!ok) {
                    reason = "Wrong password.";
                    int wait_ms = 0;
                    {
                        std::lock_guard<std::mutex> g(lock_mu);
                        const auto now = std::chrono::steady_clock::now();
                        lockout.wrong(from, now);                 // (counted for this address: the others are not kept out)
                        wait_ms = wrong_answer_ms > 0 ? lockout.wrong_answer_ms(now) * wrong_answer_ms / VncLockout::kWrongMs : 0;
                    }
                    HML_WARN("remote: wrong password from a viewer (%s)", ip.c_str());
                    // (guessing is slow - and slower while wrong passwords come from everywhere: VncLockout)
                    for(int i = 0; i < wait_ms / 100 && running && !cancel; i++) sleep_ms(100);
                }
                else { std::lock_guard<std::mutex> g(lock_mu); lockout.right(from); }
            }
        }
        if(type != 1 || minor == 8) {
            std::vector<uint8_t> r;
            put32(r, ok ? 0 : 1);
            if(!ok && minor == 8) { put32(r, static_cast<uint32_t>(reason.size())); r.insert(r.end(), reason.begin(), reason.end()); }
            if(!send_all(l, r)) return false;
        }
        if(!ok) return false;
        uint8_t shared = 0;
        if(!read_exact(l, &shared, 1, 10000, &cancel)) return false;
        std::vector<uint8_t> init;
        put16(init, width); put16(init, height);
        uint8_t pf[16];
        VncPixelFormat().write(pf);
        init.insert(init.end(), pf, pf + 16);
        put32(init, static_cast<uint32_t>(title.size()));
        init.insert(init.end(), title.begin(), title.end());
        return send_all(l, init);
    }

    void serve(Link& l)
    {
        connected = true;
        auto heard = std::chrono::steady_clock::now(), beat = heard;      // the last message of the viewer; our last update
        VncPixelFormat pf;
        std::vector<uint8_t> sent;                   // what the viewer has
        uint64_t sent_seq = 0;
        bool update_asked = false, full = false;
        bool cursor_wanted = false, cursor_sent = false;   // the viewer draws the pointer we give it
        std::vector<uint8_t> msg, cur;
        while(running) {
            if(readable(l, update_asked ? 30 : 200)) {
                uint8_t type = 0, b[24];
                if(!read_exact(l, &type, 1, 5000)) return;
                heard = std::chrono::steady_clock::now();
                switch(type) {
                    case 0:                             // SetPixelFormat
                        if(!read_exact(l, b, 19, 5000)) return;
                        pf = VncPixelFormat::read(b + 3);
                        if(!pf.usable()) { HML_WARN("remote: the viewer asks for a pixel format that is not supported (%d bits, %s)", pf.bpp, pf.true_colour ? "true colour" : "colour map"); return; }
                        full = true;                    // (what it has is in the old format)
                        cursor_sent = false;
                        break;
                    case 2: {                           // SetEncodings: pixels go raw whatever it lists; "Cursor" is taken
                        if(!read_exact(l, b, 3, 5000)) return;
                        int n = (b[1] << 8) | b[2];
                        uint8_t e[4];
                        cursor_wanted = false;
                        while(n-- > 0) {
                            if(!read_exact(l, e, 4, 5000)) return;
                            if(e[0] == 0xFF && e[1] == 0xFF && e[2] == 0xFF && e[3] == 0x11) cursor_wanted = true;
                        }
                        cursor_sent = false;
                        break;
                    }
                    case 3:                             // FramebufferUpdateRequest
                        if(!read_exact(l, b, 9, 5000)) return;
                        update_asked = true;
                        if(b[0] == 0) full = true;
                        break;
                    case 4:                             // KeyEvent
                        if(!read_exact(l, b, 7, 5000)) return;
                        break;
                    case 5: {                           // PointerEvent
                        if(!read_exact(l, b, 5, 5000)) return;
                        if(!view_only) {
                            px = std::clamp((b[1] << 8) | b[2], 0, width - 1);
                            py = std::clamp((b[3] << 8) | b[4], 0, height - 1);
                            const bool down = (b[0] & 1) != 0;
                            if(down && !pressed) beat = heard;
                            pressed = down;
                        }
                        break;
                    }
                    case 6: {                           // ClientCutText
                        if(!read_exact(l, b, 7, 5000)) return;
                        uint32_t n = (static_cast<uint32_t>(b[3]) << 24) | (static_cast<uint32_t>(b[4]) << 16) | (static_cast<uint32_t>(b[5]) << 8) | b[6];
                        if(n > (1u << 20)) return;
                        uint8_t skip[256];
                        while(n > 0) { const int k = static_cast<int>(std::min<uint32_t>(n, sizeof(skip))); if(!read_exact(l, skip, k, 5000)) return; n -= static_cast<uint32_t>(k); }
                        break;
                    }
                    default:
                        HML_WARN("remote: unknown message %d from the viewer", type);
                        return;
                }
            }
            // A held button and a viewer that has said nothing for too long (frozen, out of range - the socket may
            // stay open for minutes): the press ends. (review 4 SAF13: the button stayed pressed, the PLC kept jogging)
            const auto now = std::chrono::steady_clock::now();
            if(pressed && now - heard > std::chrono::milliseconds(press_silence_ms.load())) {
                pressed = false;
                HML_WARN("remote: the viewer held a button and said nothing for %.1f s: the press is released", press_silence_ms.load() / 1000.0);
            }
            if(!update_asked) continue;
            want_frame = true;                           // the UI thread captures while somebody waits
            // (while a button is held, an update goes out every second even when the picture stays the same: a
            // viewer that is alive asks for the next one, and that is how it is heard)
            const bool beat_due = pressed && now - beat > std::chrono::milliseconds(std::min(kPressBeatMs, press_silence_ms.load() / 3));
            uint64_t seq_now = 0;
            {
                std::lock_guard<std::mutex> g(mu);
                if(seq == 0 || (seq == sent_seq && !full && !beat_due)) continue;
                cur = frame;
                seq_now = seq;
            }
            std::vector<VncRect> rects;
            if(full || sent.size() != cur.size()) rects.push_back({ 0, 0, width, height });
            else rects = vnc_diff(sent.data(), cur.data(), width, height);
            sent_seq = seq_now;
            const bool with_cursor = cursor_wanted && !cursor_sent;
            if(rects.empty() && beat_due) rects.push_back({ 0, 0, 1, 1 });       // (one pixel, as it is)
            if(rects.empty() && !with_cursor) continue;
            beat = now;
            msg.clear();
            msg.push_back(0); msg.push_back(0);
            put16(msg, static_cast<int>(rects.size()) + (with_cursor ? 1 : 0));
            for(const VncRect& r : rects) {
                put16(msg, r.x); put16(msg, r.y); put16(msg, r.w); put16(msg, r.h);
                put32(msg, 0);                           // raw
                for(int y = r.y; y < r.y + r.h; y++)
                    vnc_convert(cur.data() + (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(r.x)) * 4, static_cast<size_t>(r.w), pf, msg);
            }
            if(with_cursor) { vnc_cursor(pf, msg); cursor_sent = true; }
            if(!send_all(l, msg)) return;
            sent.swap(cur);
            update_asked = false;
            full = false;
        }
    }
};

VncServer::VncServer() : impl_(std::make_unique<Impl>()) {}
VncServer::~VncServer() { stop(); }

bool VncServer::start(const json* section, const json* local, lv_display_t* disp, const std::string& title, const std::string& store)
{
    stop();
    Impl& m = *impl_;
    m.section = section ? *section : json();
    m.local = local ? *local : json();
    m.store = store;
    m.cfg = vnc_settings(section, local);
    m.disp = disp;
    m.title = title.empty() ? "Tsukuraku" : title;
    if(m.cfg.project_password)
        HML_WARN("remote: the \"password\" in project.json is not used: who may connect is set on the device (System > Remote)");
    if(m.cfg.wanted && !m.cfg.allowed) HML_INFO("remote: VNC is turned off on this device (System > Remote)");
    if(!m.cfg.enabled || !disp) return false;
    m.port = m.cfg.port;
    m.password = m.cfg.password;
    m.view_only = m.cfg.view_only;
    m.disp = disp;
    m.width = lv_display_get_horizontal_resolution(disp);
    m.height = lv_display_get_vertical_resolution(disp);
    if(m.password.size() > 8) HML_WARN("remote: VNC uses the first 8 characters of the password only");
    if(m.cfg.short_password)
        HML_WARN("remote: the password in project.local.json is shorter than %d characters: it is not used, only this machine itself can connect (set one in System > Remote)", static_cast<int>(kVncMinPassword));

#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    m.listen_sock = socket(AF_INET, SOCK_STREAM, 0);
    if(m.listen_sock == kBadSock) { HML_ERROR("remote: cannot create a socket"); return false; }
    // (Windows: without SO_EXCLUSIVEADDRUSE a bind to every address works on a port another program holds on one address -
    // 127.0.0.1 - and connections to that address go to the other program, #733)
#ifdef _WIN32
    BOOL excl = TRUE;
    setsockopt(m.listen_sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&excl), sizeof(excl));
#else
    int one = 1;
    setsockopt(m.listen_sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(m.password.empty() ? INADDR_LOOPBACK : INADDR_ANY);
    addr.sin_port = htons(static_cast<uint16_t>(m.port));
    if(bind(m.listen_sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(m.listen_sock, 2) != 0) {
        HML_ERROR("remote: cannot listen on port %d (in use?)", m.port);
        close_sock(m.listen_sock);
        m.listen_sock = kBadSock;
        return false;
    }
    socklen_t len = sizeof(addr);
    getsockname(m.listen_sock, reinterpret_cast<sockaddr*>(&addr), &len);
    m.bound_port = ntohs(addr.sin_port);

    if(!m.indev) {                                   // (else: the one stop() left because it was being read)
        m.indev = lv_indev_create();
        lv_indev_set_type(m.indev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(m.indev, &Impl::on_read);
        lv_indev_set_user_data(m.indev, &m);
        lv_timer_set_cb(lv_indev_get_read_timer(m.indev), &Impl::on_read_timer);
    }
    m.parked = false;
    lv_indev_set_display(m.indev, disp);
    m.timer = lv_timer_create(&Impl::on_timer, 40, &m);
    m.seq = 0;
    m.frame.clear();
    m.logged = 0;
    m.running = true;
    m.thread = std::thread([&m] { m.run(); });
    if(m.password.empty()) HML_WARN("remote: VNC on port %d, no password set on this device (System > Remote): only this machine itself (127.0.0.1) can connect", m.bound_port);
    else HML_INFO("remote: VNC on port %d%s, other machines can connect with TLS (VeNCrypt, as TigerVNC does)", m.bound_port, m.view_only ? ", view only" : "");
    return true;
}

void VncServer::stop()
{
    Impl& m = *impl_;
    if(!m.running && m.listen_sock == kBadSock) {
        // (a start that did not get as far as listening - the port is taken - keeps no pointer either)
        if(m.indev && !m.reading) { lv_indev_delete(m.indev); m.indev = nullptr; }
        return;
    }
    m.running = false;
    if(const sock_t c = m.client_sock.load(); c != kBadSock) cut_sock(c);      // (a send that waits returns at once)
    if(m.thread.joinable()) m.thread.join();
    if(m.listen_sock != kBadSock) close_sock(m.listen_sock);
    m.listen_sock = kBadSock;
    m.bound_port = 0;
    if(m.timer) lv_timer_delete(m.timer);
    m.timer = nullptr;
    // (not while LVGL reads it - this stop() is then called from one of its own events: on_read_timer)
    if(m.indev && m.reading) m.parked = true;
    else if(m.indev) { lv_indev_delete(m.indev); m.indev = nullptr; }
    m.pressed = false;
    m.connected = false;
}

bool VncServer::running() const { return impl_->running; }
int  VncServer::port() const { return impl_->bound_port; }
bool VncServer::client_connected() const { return impl_->connected; }
bool VncServer::open_to_network() const { return impl_->running && !impl_->password.empty(); }
const VncSettings& VncServer::settings() const { return impl_->cfg; }
bool VncServer::pointer_pressed() const { return impl_->pressed && impl_->connected; }
void VncServer::set_press_silence_ms(int ms) { impl_->press_silence_ms = std::max(ms, 30); }
void VncServer::set_wrong_answer_ms(int ms) { impl_->wrong_answer_ms = std::max(ms, 0); }
void VncServer::set_peers_remote(bool on) { impl_->peers_remote = on; }
void VncServer::set_keys_dir(const std::string& dir) { std::lock_guard<std::mutex> l(impl_->id_mu); impl_->keys_dir = dir; impl_->has_identity = 0; }
std::string VncServer::tls_pin()
{
    if(!impl_->load_identity()) return "";
    std::lock_guard<std::mutex> l(impl_->id_mu);
    return tls_key_pin(impl_->identity.cert_pem);
}

std::string VncServer::set_local(bool allowed, const std::string& password, bool view_only, bool remove_password)
{
    Impl& m = *impl_;
    if(!m.section.is_object()) return "the project has no \"remote\"";
    if(!password.empty() && !remove_password) {
        if(password.size() < kVncMinPassword) return "The password needs at least " + std::to_string(kVncMinPassword) + " characters.";
        for(unsigned char c : password) if(c <= 0x20 || c > 0x7e) return "The password takes letters, digits and signs only (no spaces).";
    }
    const VncSettings before = m.cfg;
    const VncSettings base = vnc_settings(&m.section, nullptr);
    // only what the device adds is kept (a later deploy of the project still counts for the rest)
    json mine = json::object();
    if(!allowed) mine["enabled"] = false;
    if(view_only && !base.view_only) mine["view_only"] = true;
    const std::string pw = remove_password ? std::string() : !password.empty() ? password : before.password;
    if(!pw.empty()) mine["password"] = pw;
    if(!m.store.empty()) {
        json overlay = read_overlay(m.store);
        if(mine.empty()) overlay.erase("remote");
        else overlay["remote"] = mine;
        std::string err;
        if(overlay.empty()) { std::error_code ec; std::filesystem::remove(std::filesystem::u8path(m.store), ec); }
        else if(!write_file_atomic(m.store, json_text(overlay, 2) + "\n", &err)) return err;
    }
    // who changed what (never the password itself)
    const VncSettings now = vnc_settings(&m.section, &mine);
    if(now.allowed != before.allowed) operation_log().record("remote", "enabled", before.allowed ? "on" : "off", now.allowed ? "on" : "off");
    if(now.view_only != before.view_only) operation_log().record("remote", "view_only", before.view_only ? "on" : "off", now.view_only ? "on" : "off");
    if(now.password != before.password) operation_log().record("remote", "password", before.password.empty() ? "none" : "set", now.password.empty() ? "none" : "changed");

    // (copies: start() assigns the members it is given)
    const json section = m.section, local = mine;
    const std::string title = m.title, store = m.store;
    lv_display_t* disp = m.disp;
    const bool listening = start(&section, mine.empty() ? nullptr : &local, disp, title, store);
    if(now.enabled && disp && !listening) return "Saved, but the server could not be started (see the log).";
    return "";
}

// ---------------------------------------------------------------- System > Remote

namespace {

class RemotePage final : public SettingsPage {
public:
    std::string id() const override { return "remote"; }
    std::string title() const override { return "Remote"; }
    std::string summary() override
    {
        const VncServer& s = vnc_server();
        if(!s.running()) return "Off";
        return std::string(s.open_to_network() ? "On" : "This device only") + (s.client_connected() ? ", a viewer is connected" : "");
    }

    static std::string state()
    {
        const VncServer& s = vnc_server();
        const VncSettings& c = s.settings();
        if(!c.wanted) return "Off (the project does not use it)";
        if(!c.allowed) return "Off";
        if(!s.running()) return "Not running";
        std::string out = "Port " + std::to_string(s.port()) + (s.open_to_network() ? ": other machines can connect" : ": this device only (no password set)");
        if(c.view_only) out += ", view only";
        if(s.client_connected()) out += " - a viewer is connected";
        return out;
    }
    std::vector<SettingField> fields() override
    {
        std::vector<SettingField> out;
        const VncSettings& c = vnc_server().settings();
        auto add = [&](const char* key, const char* label, SettingField::Type type, const std::string& value, bool password = false) {
            SettingField f; f.key = key; f.label = label; f.type = type; f.value = value; f.password = password; out.push_back(f);
        };
        // (the switch showed ON while the state said "Off (the project does not use it)": on only when it can be)
        add("enabled", "Remote access (VNC)", SettingField::Type::Bool, c.wanted && c.allowed ? "1" : "0");
        // (never shown, not even as dots: empty means "leave it as it is")
        add("password", "Password (empty: unchanged)", SettingField::Type::Text, "", true);
        add("view_only", "View only", SettingField::Type::Bool, c.view_only ? "1" : "0");
        add("has_password", "Password", SettingField::Type::Info, c.password.empty() ? "Not set: only this device itself can connect" : "Set (the first 8 characters count)");
        // what the viewer shows of the device's certificate the first time: compare it before trusting it (#620)
        if(!c.password.empty()) {
            const std::string pin = vnc_server().tls_pin();
            add("pin", "Certificate (pin-sha256)", SettingField::Type::Info, pin.empty() ? "None: viewers from the network cannot connect (see the log)" : pin);
        }
        shown_ = state();
        add("state", "State", SettingField::Type::Info, shown_);
        return out;
    }
    std::string apply(const std::map<std::string, std::string>& v) override
    {
        auto get = [&](const char* k) { auto it = v.find(k); return it == v.end() ? std::string() : it->second; };
        const VncSettings c = vnc_server().settings();
        // the project does not use it: the device's own choice stays as it was (the switch shows off) - and says why
        const bool on = c.wanted ? get("enabled") != "0" : c.allowed;
        const std::string err = vnc_server().set_local(on, get("password"), get("view_only") == "1");
        if(!err.empty()) return err;
        return c.wanted || get("enabled") == "0" ? "Saved." : "Saved. Remote display is not used by the project: it is switched on in the designer (Project > Remote display).";
    }
    std::vector<std::pair<std::string, std::string>> buttons() const override { return { { "Remove the password", "remove_password" } }; }
    void command(const std::string& cmd, const std::string&) override
    {
        if(cmd != "remove_password") { HML_WARN("system: remote: unknown command '%s'", cmd.c_str()); return; }
        const VncSettings c = vnc_server().settings();
        if(c.password.empty()) {
            if(Tag* t = tags().find(SystemSettings::tag_name(id(), "status"))) t->set_string("No password is set: only this device itself can connect.", nullptr);
            return;
        }
        const std::string err = vnc_server().set_local(c.allowed, "", c.view_only, true);
        if(Tag* t = tags().find(SystemSettings::tag_name(id(), "status"))) t->set_string(err.empty() ? "The password was removed: only this device itself can connect." : err, nullptr);
    }
    // A viewer comes and goes: only the line that shows it is written.
    bool poll() override
    {
        const std::string now = state();
        if(now == shown_) return false;
        shown_ = now;
        if(Tag* t = tags().find(SystemSettings::tag_name(id(), "state"))) t->set_string(now, nullptr);
        return false;
    }

private:
    std::string shown_;
};

} // namespace

std::unique_ptr<SettingsPage> make_remote_page() { return std::make_unique<RemotePage>(); }

VncServer& vnc_server()
{
    static VncServer s;
    return s;
}

} // namespace hml
