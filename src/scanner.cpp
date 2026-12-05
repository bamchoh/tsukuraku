#include "scanner.hpp"

#include <vector>

#include "lvgl.h"
#include "tag.hpp"
#include "operation_log.hpp"
#include "pcsc_reader.hpp"
#include "system_settings.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "jsonutil.hpp"
#include "util.hpp"

#include <algorithm>

namespace hml {

// ---------------------------------------------------------------- what a scan is
std::optional<std::string> ScanDetector::character(char32_t c, uint32_t now)
{
    if(!buf_.empty() && now - last_ > gap_ms) buf_.clear();     // (a person's typing, or what was left)
    if(c < 0x80) buf_ += static_cast<char>(c);
    else if(c < 0x800) { buf_ += static_cast<char>(0xC0 | (c >> 6)); buf_ += static_cast<char>(0x80 | (c & 0x3F)); }
    else { buf_ += static_cast<char>(0xE0 | (c >> 12)); buf_ += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); buf_ += static_cast<char>(0x80 | (c & 0x3F)); }
    last_ = now;
    return std::nullopt;
}

std::optional<std::string> ScanDetector::enter(uint32_t now)
{
    std::optional<std::string> out;
    if(end_enter && buf_.size() >= min_length && now - last_ <= gap_ms) out = buf_;
    buf_.clear();
    return out;
}

std::optional<std::string> ScanDetector::idle(uint32_t now)
{
    if(end_enter || buf_.empty() || now - last_ <= gap_ms) return std::nullopt;
    std::optional<std::string> out;
    if(buf_.size() >= min_length) out = buf_;
    buf_.clear();
    return out;
}

// ---------------------------------------------------------------- Linux key codes (linux/input-event-codes.h), US layout
bool evdev_is_shift(int code) { return code == 42 || code == 54; }    // KEY_LEFTSHIFT, KEY_RIGHTSHIFT

char evdev_char(int code, bool shift)
{
    static const char* const row1 = "1234567890-=";                    // KEY_1 (2) .. KEY_EQUAL (13)
    static const char* const row1s = "!@#$%^&*()_+";
    static const char* const row2 = "qwertyuiop[]";                    // KEY_Q (16) .. KEY_RIGHTBRACE (27)
    static const char* const row2s = "QWERTYUIOP{}";
    static const char* const row3 = "asdfghjkl;'`";                    // KEY_A (30) .. KEY_GRAVE (41)
    static const char* const row3s = "ASDFGHJKL:\"~";
    static const char* const row4 = "\\zxcvbnm,./";                    // KEY_BACKSLASH (43) .. KEY_SLASH (53)
    static const char* const row4s = "|ZXCVBNM<>?";
    if(code >= 2 && code <= 13) return (shift ? row1s : row1)[code - 2];
    if(code >= 16 && code <= 27) return (shift ? row2s : row2)[code - 16];
    if(code >= 30 && code <= 41) return (shift ? row3s : row3)[code - 30];
    if(code >= 43 && code <= 53) return (shift ? row4s : row4)[code - 43];
    if(code == 57) return ' ';                                          // KEY_SPACE
    // the number block (KEY_KP7 71 .. KEY_KPDOT 83, KEY_KPMINUS 74, KEY_KPPLUS 78, KEY_KPASTERISK 55, KEY_KPSLASH 98)
    static const char kp[] = { '7', '8', '9', '-', '4', '5', '6', '+', '1', '2', '3', '0', '.' };
    if(code >= 71 && code <= 83) return kp[code - 71];
    if(code == 55) return '*';
    if(code == 98) return '/';
    return 0;
}

// ---------------------------------------------------------------- the scanner
Scanner& scanner()
{
    static Scanner s;
    return s;
}

namespace {
struct Watched { lv_indev_t* indev; lv_indev_read_cb_t read; };
std::vector<Watched>& watched() { static std::vector<Watched> w; return w; }

void read_and_watch(lv_indev_t* indev, lv_indev_data_t* data)
{
    for(const Watched& w : watched()) {
        if(w.indev != indev) continue;
        w.read(indev, data);
        scanner().key(data->key, data->state == LV_INDEV_STATE_PRESSED, lv_tick_get());
        return;
    }
}

void make_tags()
{
    auto make = [](const char* name, TagType t) {
        if(tags().find(name)) return;
        Value v = t == TagType::String ? Value::string("") : Value::number(0, t);
        tags().create(name, t, &v, false, 0, 0);
    };
    make("sys.scan.code", TagType::String);
    make("sys.scan.count", TagType::Int);
}
} // namespace

void Scanner::configure(const nlohmann::json* cfg)
{
    clear();
    if(!cfg || !cfg->is_object() || !jbool(*cfg, "enabled", true)) return;
    enabled_ = true;
    det_.gap_ms = static_cast<uint32_t>(std::clamp(jnum(*cfg, "gap_ms", 50), 5.0, 1000.0));
    det_.min_length = static_cast<size_t>(std::clamp(jnum(*cfg, "min_length", 3), 1.0, 1000.0));
    det_.end_enter = jstr(*cfg, "end", "enter") != "timeout";
    tag_ = jstr(*cfg, "tag", "");
    if(const nlohmann::json* a = jget(*cfg, "on_scan")) on_scan_ = *a;
    pcsc_ = jbool(*cfg, "pcsc", false);
    if(devices_ && pcsc_) pcsc_reader().start();
    make_tags();
    start();
    HML_INFO("scanner: a reader that types is read (%s ends a code, %u ms between characters, %u or more)", det_.end_enter ? "Enter" : "a pause",
             static_cast<unsigned>(det_.gap_ms), static_cast<unsigned>(det_.min_length));
}

void Scanner::start()
{
    if(timer_ || !enabled_ || !lv_is_initialized()) return;
    timer_ = lv_timer_create([](lv_timer_t*) { scanner().poll(lv_tick_get()); }, 20, nullptr);
}

void Scanner::start_devices()
{
    devices_ = true;
    if(enabled_ && pcsc_) pcsc_reader().start();
}

void Scanner::clear()
{
    pcsc_reader().stop();
    pcsc_ = false;
    if(timer_) { lv_timer_delete(static_cast<lv_timer_t*>(timer_)); timer_ = nullptr; }
    std::lock_guard<std::mutex> lock(mutex_);
    pending_.clear();
    waiting_.clear();
    dropped_ = 0;
    enabled_ = false;
    det_ = ScanDetector{};
    tag_.clear();
    on_scan_ = nullptr;
    shift_ = false;
}

void Scanner::watch(lv_indev_t* keypad)
{
    if(!keypad) return;
    for(const Watched& w : watched()) if(w.indev == keypad) return;
    watched().push_back({ keypad, lv_indev_get_read_cb(keypad) });
    lv_indev_set_read_cb(keypad, &read_and_watch);
}

void Scanner::key(uint32_t key, bool pressed, uint32_t now)
{
    // a press is a key that goes down (the driver repeats the state of the last key on every read)
    const bool down = pressed && (!last_pressed_ || key != last_key_);
    const bool evdev = key >= 0xFFFF;
    if(evdev && evdev_is_shift(static_cast<int>(key - 0xFFFF))) shift_ = pressed;
    last_key_ = key;
    last_pressed_ = pressed;
    if(!enabled_ || !down) return;
    if(key == LV_KEY_ENTER || (evdev && (key - 0xFFFF == 96))) { enter(now); return; }     // (96: KEY_KPENTER)
    if(!evdev) return;
    if(const char c = evdev_char(static_cast<int>(key - 0xFFFF), shift_)) character(static_cast<unsigned char>(c), now);
}

void Scanner::character(char32_t c, uint32_t now)
{
    if(!enabled_) return;
    std::lock_guard<std::mutex> lock(mutex_);
    det_.character(c, now);
}

void Scanner::enter(uint32_t now)
{
    if(!enabled_) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if(auto code = det_.enter(now)) pending_.push_back(*code);
}

void Scanner::deliver(const std::string& code)
{
    if(!enabled_ || code.empty()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    pending_.push_back(code);
}

void Scanner::poll(uint32_t now)
{
    std::vector<std::string> codes;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(auto code = det_.idle(now)) pending_.push_back(*code);
        codes.swap(pending_);
    }
    // Codes that are nobody's card are braked (users.hpp: kCardFree): while the brake is on, what was read waits
    // here, in its order - a code is not handed on as a scan before it is known not to be a card.
    auto drain = [this] {
        while(!waiting_.empty() && users().card_check_ready()) {
            const std::string c = std::move(waiting_.front());
            waiting_.pop_front();
            scanned(c);
        }
    };
    drain();
    for(std::string& c : codes) {
        if(waiting_.empty() && users().card_check_ready()) { scanned(c); continue; }      // (the usual way: at once)
        if(waiting_.size() >= kMaxWaiting) {
            if(!dropped_) HML_WARN("scanner: more than %d codes wait to be looked at (see \"card login slowed\"): what is read now is dropped", static_cast<int>(kMaxWaiting));
            dropped_++;
            continue;
        }
        waiting_.push_back(std::move(c));
    }
    if(waiting_.empty() && dropped_) {
        HML_WARN("scanner: %d code(s) were dropped while the codes before them waited", dropped_);
        operation_log().record("user", "", "", "card login slowed: " + std::to_string(dropped_) + " code(s) dropped");
        dropped_ = 0;
    }
}

void Scanner::scanned(const std::string& code)
{
    // a card: registered for the user waiting on System > Users, or its user logs in. Never handed on as a scan: the
    // number of a person's card is not shown, logged or sent anywhere.
    if(users().enabled()) {
        if(!users().awaiting_card().empty()) {
            const std::string msg = users().take_card(code);
            system_settings().refresh("users");
            if(Tag* t = tags().find(SystemSettings::tag_name("users", "status"))) { TagGuardPass page_writes; t->set_string(msg, nullptr); }
            return;
        }
        if(users().login_card(code) != Users::CardResult::NotACard) return;
    }
    if(Tag* t = tags().find("sys.scan.code")) t->set(Value::string(code), nullptr);
    if(Tag* t = tags().find("sys.scan.count")) t->set_number(t->get_number() + 1, nullptr);
    if(!tag_.empty()) {
        // (into a number tag a code that is no number was written as 0 - or as the digits it starts with - and one
        // outside the limits as the nearest limit: not written, said without the code itself - review 4, SAF17)
        if(Tag* t = tags().find(tag_)) {
            // (and a fraction for an int tag was rounded: Tag::from_text, the checks of every writer - review 5, SAF7)
            ValueFit fit = ValueFit::Ok;
            const auto v = t->from_text(code, &fit);
            // (a tag of a PLC that is away: not written, and said on the screen - as every other writer; the tag showed
            // the code as if the PLC had it, and it went out when the connection was back: review 5)
            if(v) { if(!write_refused_offline(*t)) t->set(*v, nullptr); }
            else HML_WARN("scanner: the code scanned is %s tag '%s' (%s) - not written",
                          fit == ValueFit::NotWhole ? "not a whole number, as needed for" : fit == ValueFit::OutOfRange ? "outside the limits of" : "not a value for",
                          tag_.c_str(), type_name(t->type()));
        }
    }
    if(!on_scan_.is_null()) ui().run_actions(on_scan_);
}

} // namespace hml
