// Remote view and operation: a small VNC server (RFB 3.3 / 3.7 / 3.8, raw encoding), so that the
// screen of the device can be seen and touched from a PC or a phone with any VNC viewer.
//
// project.json:
//   "remote": {
//     "enabled": true,
//     "port": 5900,
//     "view_only": false           // true: the pointer of the viewer does nothing
//   }
//
// The project only says that it wants the server. Who may connect is the device's own decision
// (System > Remote, kept in project.local.json: "remote": { "password", "enabled", "view_only" }):
//   - the password is set on the device. A "password" in project.json is NOT used: whoever made
//     the project would know it, and a project from somebody else could open the device to them;
//   - without a password on the device only this machine itself (127.0.0.1) may connect, for
//     example through an SSH tunnel;
//   - the device can turn the server off ("enabled": false) or make it view only; it cannot be
//     made more open than the project asks for.
//
// Viewers from the network must use VeNCrypt (X509Vnc: TLS with the device's certificate - the one of Direct
// deploy - and the VNC password inside it; #620). Plain RFB, whose password check is weak (DES, 8 characters) and
// which is not encrypted, is only for this machine itself (127.0.0.1, an SSH tunnel). One viewer at a time; a second one is refused.
// Wrong passwords are counted per address the viewer comes from (5, then 30 s pause for that address), so that
// somebody who guesses does not keep the real viewer out; a short pause for everybody after 20 in a row from
// anywhere. A password shorter than kVncMinPassword in project.local.json (edited by hand) is not used.
//
// A press does not outlive its viewer: while a button is held the server sends a small update every second, which
// a viewer that is alive answers with its next request. When nothing comes from the viewer for
// kVncPressSilenceMs while a button is down (a tablet out of range, a frozen viewer), or the socket ends (TCP
// keep-alive is on), the press is released - a held "jog" button does not stay held.
//
// The screen is captured on the UI thread (the same picture a screenshot gives) while a viewer
// waits for an update; a thread of its own talks to the viewer. The pieces of the protocol that
// do no I/O are declared here so that every byte can be tested.
#pragma once
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "jsonutil.hpp"
#include "lvgl.h"

namespace hml {

// The 16 bytes a viewer answers to a challenge with: DES of the challenge, the key being the
// password (8 bytes, zero padded) with the bits of every byte mirrored.
std::vector<uint8_t> vnc_auth_response(const uint8_t challenge[16], const std::string& password);

// Wrong passwords, counted per address of the viewer: after kLimit of them that address waits kPauseMs - the others
// are let in meanwhile (one count for all let anybody keep the real viewer out for as long as they liked).
// Guessing from many addresses is braked, and nobody is kept out by it (review 5 SEC5: after kLimitAll wrong
// passwords in a row EVERY address was refused for a few seconds - whoever had a handful of addresses kept the real
// viewer out for most of the time): after kLimitAll in a row from anywhere, for kPauseAllMs, a wrong password gets
// its answer only after kWrongAllMs instead of kWrongMs. A handshake waits in one of a few places for that answer, so
// that is how many guesses a second there can be, from however many addresses; the right password is let in at once.
// At most kAddresses are remembered.
class VncLockout {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr int kLimit = 5, kPauseMs = 30000, kLimitAll = 20, kPauseAllMs = 60000;
    static constexpr int kWrongMs = 2000, kWrongAllMs = 10000;
    static constexpr size_t kAddresses = 256;
    bool locked(uint32_t addr, Clock::time_point now) const;       // this address waits (never because of another one)
    int  wrong_answer_ms(Clock::time_point now) const;             // how long a wrong password waits for its answer
    void wrong(uint32_t addr, Clock::time_point now);
    void right(uint32_t addr);                         // let in: its count starts again
    size_t remembered() const { return fails_.size(); }

private:
    struct Fail { int n = 0; Clock::time_point until{}, last{}; };
    std::map<uint32_t, Fail> fails_;
    int in_a_row_ = 0;
    Clock::time_point all_until_{};
};

// How a viewer wants its pixels (the 16 bytes of ServerInit / SetPixelFormat).
struct VncPixelFormat {
    uint8_t  bpp = 32, depth = 24, big_endian = 0, true_colour = 1;
    uint16_t r_max = 255, g_max = 255, b_max = 255;
    uint8_t  r_shift = 16, g_shift = 8, b_shift = 0;

    void write(uint8_t out[16]) const;
    static VncPixelFormat read(const uint8_t in[16]);
    bool usable() const;                 // true colour, 8 / 16 / 32 bits per pixel
    int  bytes() const { return bpp / 8; }
};

// Pixels of our frame (XRGB8888: B, G, R, X in memory) in the format of the viewer, appended to out.
void vnc_convert(const uint8_t* xrgb, size_t pixels, const VncPixelFormat& f, std::vector<uint8_t>& out);

struct VncRect { int x, y, w, h; };
// Where two frames of the same size differ, as rectangles of whole tiles (runs of tiles in a
// row are one rectangle). Empty = the same picture.
std::vector<VncRect> vnc_diff(const uint8_t* a, const uint8_t* b, int width, int height, int tile = 32);

// The pointer a viewer draws by itself (the "Cursor" pseudo encoding, -239): one rectangle of a
// FramebufferUpdate (header, pixels in the format of the viewer, mask), appended to out. Without
// it some viewers (TigerVNC) show no pointer at all over the picture.
constexpr int kVncCursorW = 12, kVncCursorH = 18;
void vnc_cursor(const VncPixelFormat& f, std::vector<uint8_t>& out);

// What the server does: "remote" of project.json (section) with what the device has set (local:
// "remote" of project.local.json, or null).
struct VncSettings {
    bool        enabled = false;         // the project wants it and the device has not turned it off
    bool        wanted = false;          // "enabled" of the project
    bool        allowed = true;          // the device has not turned it off
    int         port = 5900;
    std::string password;                // the device's; empty = only 127.0.0.1 may connect
    bool        view_only = false;       // the project's or the device's
    bool        project_password = false;// project.json has a "password": it is not used
    bool        short_password = false;  // the device's is shorter than kVncMinPassword (edited by hand): not used
};
VncSettings vnc_settings(const json* section, const json* local);

constexpr size_t kVncMinPassword = 6;
constexpr int kVncPressSilenceMs = 3000;

class VncServer {
public:
    VncServer();
    ~VncServer();

    // Start listening (UI thread, LVGL and the display exist). section = "remote" of project.json
    // (nullptr or "enabled": false = nothing is started), local = "remote" of project.local.json
    // (or nullptr), store = the path of project.local.json for changes made on the device.
    // Returns true when it listens.
    bool start(const json* section, const json* local, lv_display_t* disp, const std::string& title, const std::string& store = "");
    void stop();
    bool running() const;
    int  port() const;                   // the port it listens on (0 = not running)
    bool client_connected() const;
    bool open_to_network() const;        // it listens for other machines (a password is set on the device)
    const VncSettings& settings() const; // what the last start() worked out
    bool pointer_pressed() const;        // a viewer holds a button down now
    // After how long without a word from the viewer a held button is released (tests; default kVncPressSilenceMs)
    void set_press_silence_ms(int ms);
    void set_wrong_answer_ms(int ms);
    void set_peers_remote(bool on);                   // (tests) a viewer from 127.0.0.1 is treated as one from the network
    // Where the device's certificate is (made there when missing): the keys folder (device_data_dir). Before start().
    void set_keys_dir(const std::string& dir);
    // The "pin-sha256" of that certificate, as TigerVNC shows it when it asks whether to trust the device ("" none)
    std::string tls_pin();                 // (tests) how long a wrong password waits for its answer, instead of VncLockout::kWrongMs

    // Changed on the device (System > Remote): kept in project.local.json, the server is started
    // again with it. An empty password leaves the one there is; remove_password takes it away
    // (then only this machine itself can connect). Returns "" or what is wrong.
    std::string set_local(bool allowed, const std::string& password, bool view_only, bool remove_password = false);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

VncServer& vnc_server();

// Fill xrgb (width * height * 4 bytes: B, G, R, X) with what the display shows now: the active
// screen with the top and system layers over it (screenshot.cpp). UI thread.
bool capture_display(lv_display_t* disp, std::vector<uint8_t>& xrgb, int& width, int& height);

} // namespace hml
