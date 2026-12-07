// MQTT client driver (MQTT 3.1.1; TLS by default): tag values to a broker, commands from it.
//
// {
//   "type": "mqtt", "host": "broker.example.com", "port": 8883,
//   "tls": true,                    // default; false = plaintext (port 1883), only on a closed network
//   "ca_file": "certs/ca.pem",      // the broker's CA (Linux default: the system's CA bundle)
//   "verify": true,                 // check the broker's certificate and host name (false: warned)
//   "cert_file": "", "key_file": "",          // client certificate (optional)
//   "username": "", "password": "",           // better in project.local.json (System > Driver)
//   "client_id": "hml-pump1", "keepalive_s": 30, "timeout_ms": 5000, "reconnect_ms": 1000,
//   "topic_prefix": "plant/pump1/",
//   "status_topic": "status",       // "online" (retained) on connect, "offline" as the last will
//   "status_tag": "mqtt_online",
//   "qos": 0, "retain": false, "payload": "value",          // defaults of "publish"; payload "json": {"v":..,"ts":..}
//   "publish": [ { "tag": "temp", "topic": "temp", "mode": "change" },        // or "interval" + "interval_ms"
//                { "tag": "state", "qos": 1, "retain": true } ],           // topic default: the tag name
//   "subscribe": [ { "tag": "speed_sp", "topic": "cmd/speed_sp" } ],         // only these tags can be written
//   "accept_retained": false        // default of the "subscribe" entries (each can say its own): see below
// }
// JSON messages of several tags (the format of the other side: a cloud, an MES ...):
//   publish:   { "topic": "line1/status", "fields": { "/oven/temp": "oven_temperature", "/count": "production_count" },
//                "const": { "/device": "line1" }, "ts": "/ts", "mode": "change" | "interval", "interval_ms": 1000 }
//              -> {"device":"line1","oven":{"temp":211.5},"count":3420,"ts":1763800000000}; sent again when any of
//              its tags changes (or at the interval)
//   subscribe: { "topic": "line1/cmd", "fields": { "/oven/setpoint": "oven_sp", "/mixer/rpm": "mixer_rpm_sp" } }
//              -> each field that is in a message goes to its tag, with the checks below; missing or null: unchanged
// The keys of "fields" are JSON pointers (RFC 6901: "/a/b", "/list/0"), the values tag names.
//
// A value that arrives for a subscribed tag is checked (a number for numeric tags, true / false /
// 1 / 0 for bools, at most 256 bytes of text, the tag's min / max) and written; anything else is
// refused and logged. Then the one write pipeline (write_tag.hpp, from the network; queued on this driver's thread and
// written by the UI thread in the order the messages came - network_writes.hpp): a tag the runtime reports or a
// field of a system page, a row its PLC does not write ("ro", outside "write_ranges"), a PLC that is away or not read
// yet - refused, the tag keeps its value; there is nobody to answer, so it is said in the log, once per topic and
// reason (again after a write of it went through). A RETAINED message on a subscribed topic is ignored (logged once per topic): the broker
// hands its copy out again at every connect, so an old command would be written to the PLC after each
// reconnect or restart. "accept_retained": true (driver or entry) takes them, for a topic that holds a state
// (a set point that is to be restored), not a command. While the broker cannot be reached the newest value of each "change"
// topic is kept and sent when the connection is back (older ones are dropped). QoS 1 messages
// that were not acknowledged are sent again after a reconnect.
#include "driver.hpp"
#include "logdb.hpp"
#include "mqtt.hpp"
#include "network_writes.hpp"
#include "project.hpp"
#include "project_files.hpp"
#include "tag.hpp"
#include "util.hpp"
#include "write_tag.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <thread>

namespace hml {
namespace {

// a place in a JSON message and the tag it belongs to ("fields": { "/oven/temp": "oven_temperature" })
struct Field { json::json_pointer at; std::string path; Tag* tag = nullptr; };

struct Pub {
    Tag* tag = nullptr;                 // one tag per topic, or (message) several in one JSON:
    bool message = false;
    std::vector<Field> fields;
    json constants;                     // "const": { "/device": "line1" }, put into every message
    std::string ts;                     // "ts": "/ts": the time (ms since 1970) at this place
    std::string topic;
    bool interval = false;
    uint32_t interval_ms = 1000, last_ms = 0;
    uint8_t qos = 0;
    bool retain = false;
};
struct Sub {
    Tag* tag = nullptr;                 // one tag per topic, or (message) the fields of a JSON message
    bool message = false;
    std::vector<Field> fields;
    std::string topic;
    bool accept_retained = false;       // a retained message (the broker's copy, sent at every subscribe) is a command too
    bool retained_said = false;         // "ignored" is logged once per topic
};

// A message of the broker is nested a few levels (the places of "fields"); one nested thousands deep is an attack
// on whatever walks it.
constexpr int kMaxDepth = 32;

class MqttDriver final : public Driver {
public:
    explicit MqttDriver(const json& cfg);
    ~MqttDriver() override { stop(); }
    bool ok() const { return ok_; }
    const char* type() const override { return "mqtt"; }
    bool start() override;
    void stop() override;

private:
    std::string payload_of(const Value& v) const;
    std::string message_of(const Pub& p) const;
    bool apply_command(const Sub& s, const std::string& payload);
    bool apply_text(Tag* t, const std::string& from, const std::string& payload);
    void apply_message(const Sub& s, const std::string& payload);
    bool session();                 // one connection, until it breaks or stop()
    bool send(const MqttBytes& b) { return link_.write(b); }
    void set_online(bool on);
    void thread_main();

    std::string host_;
    uint16_t port_ = 8883;
    MqttTls tls_;
    mqtt::Connect connect_;
    std::string prefix_, status_topic_;
    bool json_payload_ = false;
    uint32_t timeout_ms_ = 5000;
    uint32_t reconnect_ms_ = 1000;              // first wait before connecting again (doubles up to 30 s)
    uint32_t online_since_ = 0;                 // millis() when the session came up
    Tag* status_tag_ = nullptr;
    std::vector<Pub> pubs_;
    std::vector<Sub> subs_;

    MqttLink link_;
    std::thread thread_;
    std::atomic<bool> running_{ false };
    int online_ = -1;

    std::mutex mu_;
    // pub index -> newest value not sent yet, in the order they were written (a topic written again goes to the end with
    // its newest value): "set sp, set go" is published sp first, not in the order of "publish" (issue #452 P8)
    using Pending = std::vector<std::pair<size_t, Value>>;
    Pending pending_;
    static void put(Pending& q, size_t i, Value v)
    {
        q.erase(std::remove_if(q.begin(), q.end(), [i](const std::pair<size_t, Value>& p) { return p.first == i; }), q.end());
        q.emplace_back(i, std::move(v));
    }
    std::map<uint16_t, MqttBytes> inflight_;         // QoS 1 not acknowledged (worker thread only)
    std::map<std::string, std::string> refused_said_; // topic -> tag: why the pipeline refused it, as said (UI thread only: NetworkWrites::run)
    uint16_t next_id_ = 1;
    bool ok_ = false;
};

// a certificate or key file of the project: inside its folder, or "" and an error (project_files.hpp)
std::string resolve(const std::string& p, const char* what) { return project_file_path(p, project().info().dir, what); }

MqttDriver::MqttDriver(const json& cfg)
{
    link_set(false);
    host_ = jstr(cfg, "host", "");
    if(host_.empty()) { HML_ERROR("mqtt: \"host\" is needed"); return; }
    tls_.enabled = jbool(cfg, "tls", true);
    tls_.verify = jbool(cfg, "verify", true);
    port_ = static_cast<uint16_t>(driver_number(cfg, "mqtt", "port", tls_.enabled ? 8883 : 1883));
    // (a file that was refused: the driver does not start - not the system's CAs, or no client certificate, in its place)
    const std::pair<const char*, std::string*> files[]{ { "ca_file", &tls_.ca_file }, { "cert_file", &tls_.cert_file }, { "key_file", &tls_.key_file } };
    for(const auto& [key, to] : files) {
        const std::string name = jstr(cfg, key, "");
        *to = resolve(name, (std::string("mqtt: ") + key).c_str());
        if(!name.empty() && to->empty()) return;
    }
#ifndef _WIN32
    if(tls_.enabled && tls_.verify && tls_.ca_file.empty()) {
        for(const char* c : { "/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt" })
            if(std::filesystem::exists(c)) { tls_.ca_file = c; break; }
    }
#endif
    if(!tls_.enabled) HML_WARN("mqtt %s: plaintext (\"tls\": false): user name, password and values can be read on the network", host_.c_str());
    else if(!tls_.verify) HML_WARN("mqtt %s: the broker's certificate is not checked (\"verify\": false): anybody on the way can pretend to be the broker", host_.c_str());
    if(!tls_.cert_file.empty() && tls_.key_file.empty()) { HML_ERROR("mqtt: cert_file needs key_file"); return; }

    connect_.client_id = jstr(cfg, "client_id", "hml-" + std::to_string(static_cast<unsigned>(std::hash<std::string>()(project().info().title) % 100000)));
    connect_.keepalive_s = static_cast<uint16_t>(driver_number(cfg, "mqtt", "keepalive_s", 30));
    if(auto u = jstr_opt(cfg, "username"); u && !u->empty()) { connect_.username = *u; connect_.has_username = true; }
    if(auto pw = jstr_opt(cfg, "password"); pw && !pw->empty()) { connect_.password = *pw; connect_.has_password = true; }
    if(connect_.has_password && !connect_.has_username) HML_WARN("mqtt: a password without a user name is not sent (MQTT 3.1.1)");
    timeout_ms_ = static_cast<uint32_t>(driver_number(cfg, "mqtt", "timeout_ms", 5000));
    reconnect_ms_ = static_cast<uint32_t>(driver_number(cfg, "mqtt", "reconnect_ms", 1000));
    prefix_ = jstr(cfg, "topic_prefix", "");
    json_payload_ = iequals(jstr(cfg, "payload", "value"), "json");
    status_topic_ = jstr(cfg, "status_topic", "");
    if(!status_topic_.empty()) {
        status_topic_ = prefix_ + status_topic_;
        if(!mqtt::valid_topic(status_topic_)) { HML_WARN("mqtt: status_topic '%s' is not a valid topic", status_topic_.c_str()); status_topic_.clear(); }
        else { connect_.will_topic = status_topic_; connect_.will_payload = "offline"; connect_.will_retain = true; }
    }
    if(auto st = jstr_opt(cfg, "status_tag"); st && !st->empty()) {
        status_tag_ = tags().find(*st);
        if(!status_tag_) HML_WARN("mqtt: unknown status_tag '%s'", st->c_str());
        link_status_tag(status_tag_);
    }
    const uint8_t qos = static_cast<uint8_t>(std::clamp(jnum(cfg, "qos", 0), 0.0, 1.0));
    const bool retain = jbool(cfg, "retain", false);
    const bool accept_retained = jbool(cfg, "accept_retained", false);
    // "fields": { "<JSON pointer>": "<tag>" } of a message (a pointer that is wrong, a tag that does not exist: left out)
    auto fields_of = [](const json& f, const char* what, std::vector<Field>& out) {
        for(auto it = f.begin(); it != f.end(); ++it) {
            if(!it.value().is_string()) { HML_WARN("mqtt: %s: field '%s': the value is a tag name", what, it.key().c_str()); continue; }
            Field fd;
            fd.path = it.key();
            fd.tag = tags().find(it.value().get<std::string>());
            if(!fd.tag) { HML_WARN("mqtt: %s: field '%s': unknown tag '%s'", what, it.key().c_str(), it.value().get<std::string>().c_str()); continue; }
            try { fd.at = json::json_pointer(fd.path); }
            catch(const json::exception&) { HML_WARN("mqtt: %s: '%s' is not a JSON pointer (\"/a/b\", \"/list/0\")", what, fd.path.c_str()); continue; }
            if(fd.path.empty()) { HML_WARN("mqtt: %s: a field needs a place (\"/name\"), not the whole message", what); continue; }
            out.push_back(std::move(fd));
        }
    };
    if(const json* pl = jget(cfg, "publish"); pl && pl->is_array()) {
        for(const json& p : *pl) {
            Pub pub;
            if(const json* f = p.is_object() ? jget(p, "fields") : nullptr) {
                // one JSON message of several tags
                pub.message = true;
                if(f->is_object()) fields_of(*f, "publish", pub.fields);
                pub.topic = prefix_ + jstr(p, "topic", "");
                if(jstr(p, "topic", "").empty() || !mqtt::valid_topic(pub.topic)) { HML_WARN("mqtt: publish: a message needs a \"topic\" (no + #)"); continue; }
                if(pub.fields.empty()) { HML_WARN("mqtt: publish '%s': no fields", pub.topic.c_str()); continue; }
                if(const json* c = jget(p, "const"); c && c->is_object()) {
                    for(auto it = c->begin(); it != c->end(); ++it) {
                        try { pub.constants[json::json_pointer(it.key())] = it.value(); }
                        catch(const json::exception&) { HML_WARN("mqtt: publish '%s': const '%s' is not a JSON pointer", pub.topic.c_str(), it.key().c_str()); }
                    }
                }
                pub.ts = jstr(p, "ts", "");
                if(!pub.ts.empty()) { try { (void)json::json_pointer(pub.ts); } catch(const json::exception&) { HML_WARN("mqtt: publish '%s': ts '%s' is not a JSON pointer", pub.topic.c_str(), pub.ts.c_str()); pub.ts.clear(); } }
                pub.interval = iequals(jstr(p, "mode", "change"), "interval");
                pub.interval_ms = static_cast<uint32_t>(std::clamp(jnum(p, "interval_ms", 1000), 100.0, 86400000.0));
                pub.qos = static_cast<uint8_t>(std::clamp(jnum(p, "qos", qos), 0.0, 1.0));
                pub.retain = jbool(p, "retain", retain);
                pubs_.push_back(std::move(pub));
                continue;
            }
            std::string tn = p.is_string() ? p.get<std::string>() : jstr(p, "tag", "");
            pub.tag = tags().find(tn);
            if(!pub.tag) { HML_WARN("mqtt: publish: unknown tag '%s'", tn.c_str()); continue; }
            pub.topic = prefix_ + (p.is_object() ? jstr(p, "topic", tn) : tn);
            if(!mqtt::valid_topic(pub.topic)) { HML_WARN("mqtt: publish: '%s' is not a topic (no + #, UTF-8)", pub.topic.c_str()); continue; }
            pub.interval = p.is_object() && iequals(jstr(p, "mode", "change"), "interval");
            pub.interval_ms = static_cast<uint32_t>(std::clamp(p.is_object() ? jnum(p, "interval_ms", 1000) : 1000.0, 100.0, 86400000.0));
            pub.qos = static_cast<uint8_t>(std::clamp(p.is_object() ? jnum(p, "qos", qos) : qos, 0.0, 1.0));
            pub.retain = p.is_object() ? jbool(p, "retain", retain) : retain;
            pubs_.push_back(pub);
        }
    }
    if(const json* sl = jget(cfg, "subscribe"); sl && sl->is_array()) {
        for(const json& sj : *sl) {
            Sub s;
            if(const json* f = sj.is_object() ? jget(sj, "fields") : nullptr) {
                // values taken out of a JSON message: only the tags named here can be written
                s.message = true;
                if(f->is_object()) fields_of(*f, "subscribe", s.fields);
                s.topic = prefix_ + jstr(sj, "topic", "");
                if(jstr(sj, "topic", "").empty() || !mqtt::valid_topic(s.topic)) { HML_WARN("mqtt: subscribe: a message needs an exact \"topic\" (wildcards are not allowed)"); continue; }
                if(s.fields.empty()) { HML_WARN("mqtt: subscribe '%s': no fields", s.topic.c_str()); continue; }
                s.accept_retained = jbool(sj, "accept_retained", accept_retained);
                subs_.push_back(std::move(s));
                continue;
            }
            std::string tn = sj.is_string() ? sj.get<std::string>() : jstr(sj, "tag", "");
            s.tag = tags().find(tn);
            if(!s.tag) { HML_WARN("mqtt: subscribe: unknown tag '%s'", tn.c_str()); continue; }
            s.topic = prefix_ + (sj.is_object() ? jstr(sj, "topic", tn) : tn);
            // exact topics only: every tag that can be written from outside is listed by name
            if(!mqtt::valid_topic(s.topic)) { HML_WARN("mqtt: subscribe: '%s' is not an exact topic (wildcards are not allowed)", s.topic.c_str()); continue; }
            s.accept_retained = sj.is_object() ? jbool(sj, "accept_retained", accept_retained) : accept_retained;
            subs_.push_back(s);
        }
    }
    ok_ = true;
}

bool MqttDriver::start()
{
    for(size_t i = 0; i < pubs_.size(); i++) {
        if(pubs_[i].interval) continue;
        if(pubs_[i].message) {
            // any of its tags changes: the message goes out again (built from all of them when sent)
            for(const Field& f : pubs_[i].fields)
                f.tag->subscribe(SubGroup::Driver, [this, i](Tag&, const Value&, const void* src) {
                    if(src == this) return;
                    std::lock_guard<std::mutex> l(mu_);
                    put(pending_, i, Value());
                });
            std::lock_guard<std::mutex> l(mu_);
            put(pending_, i, Value());
            continue;
        }
        pubs_[i].tag->subscribe(SubGroup::Driver, [this, i](Tag&, const Value& v, const void* src) {
            if(src == this) return;                      // (a command we wrote: not sent back)
            std::lock_guard<std::mutex> l(mu_);
            put(pending_, i, v);                         // only the newest value per topic
        });
        std::lock_guard<std::mutex> l(mu_);
        put(pending_, i, pubs_[i].tag->get());           // the value at start
    }
    running_ = true;
    link_.set_keep_going([this] { return running_.load(); });
    thread_ = std::thread([this] { thread_main(); });
    return true;
}

void MqttDriver::stop()
{
    if(!running_) return;
    running_ = false;
    if(thread_.joinable()) thread_.join();
    network_writes().forget(this);                   // (what it queued and was not written yet: never written now)
}

std::string MqttDriver::payload_of(const Value& v) const
{
    std::string val = v.type == TagType::Bool ? (v.num != 0 ? "true" : "false") : v.format();
    if(!json_payload_) return val;
    json o = { { "ts", LogDb::now_ms() } };
    if(v.is_string()) o["v"] = v.str;
    else if(v.type == TagType::Bool) o["v"] = v.num != 0;
    else o["v"] = v.num;
    return json_text(o);                              // (a text tag that is not UTF-8: dump() throws, in the driver's thread)
}

std::string MqttDriver::message_of(const Pub& p) const
{
    json o = p.constants.is_null() ? json::object() : p.constants;
    for(const Field& f : p.fields) {
        const Value v = f.tag->get();
        if(v.is_string()) o[f.at] = v.str;
        else if(v.type == TagType::Bool) o[f.at] = v.num != 0;
        else if(v.type == TagType::Int) o[f.at] = static_cast<long long>(std::llround(v.num));
        else o[f.at] = v.num;
    }
    if(!p.ts.empty()) o[json::json_pointer(p.ts)] = LogDb::now_ms();
    return json_text(o);
}

// A JSON message: each field that is in it goes to its tag (with the checks of a command); the
// fields that are not in it, or null, leave their tags as they are.
void MqttDriver::apply_message(const Sub& s, const std::string& payload)
{
    json j = parse_json_bounded(payload, mqtt::kMaxIncoming, false, kMaxDepth);
    if(j.is_discarded() || !(j.is_object() || j.is_array())) { HML_WARN("mqtt: '%s' refused: not a JSON object", s.topic.c_str()); return; }
    for(const Field& f : s.fields) {
        if(!j.contains(f.at)) continue;
        const json& v = j.at(f.at);
        if(v.is_null()) continue;
        if(v.is_object() || v.is_array()) { HML_WARN("mqtt: '%s' %s -> %s refused: not a value", s.topic.c_str(), f.path.c_str(), f.tag->name().c_str()); continue; }
        apply_text(f.tag, s.topic + " " + f.path, v.is_string() ? v.get<std::string>() : json_text(v));
    }
}

bool MqttDriver::apply_command(const Sub& s, const std::string& raw)
{
    std::string payload = raw;
    // a JSON object {"v": ...} is taken too (what payload "json" sends)
    if(!payload.empty() && payload.front() == '{') {
        json j = parse_json_bounded(payload, mqtt::kMaxIncoming, false, kMaxDepth);
        if(j.is_object() && j.contains("v") && (j["v"].is_object() || j["v"].is_array())) {
            HML_WARN("mqtt: '%s' -> %s refused: \"v\" is not a value", s.topic.c_str(), s.tag->name().c_str());
            return false;
        }
        if(j.is_object() && j.contains("v")) payload = j["v"].is_string() ? j["v"].get<std::string>() : json_text(j["v"]);
    }
    return apply_text(s.tag, s.topic, payload);
}

bool MqttDriver::apply_text(Tag* t, const std::string& from, const std::string& payload)
{
    std::string why;
    Value v;
    if(payload.size() > 256) why = "longer than 256 bytes";
    else if(!mqtt::valid_utf8(payload)) why = "not UTF-8 text";
    else if(t->type() == TagType::String) v = Value::string(payload);
    else {
        // the whole text is the number, in decimal ("42abc" gave 42, "0x10" 16, "3,14" 3), a whole number for an int
        // tag (12.7 was rounded to 13), inside the limits of the tag: Tag::from_text, the checks of every writer of
        // what comes from outside
        ValueFit fit = ValueFit::Ok;
        if(const auto parsed = t->from_text(payload, &fit, &why)) v = *parsed;
        else if(fit == ValueFit::NotAValue) why = t->type() == TagType::Bool ? "not a bool" : "not a number";   // (without the text a peer sent)
    }
    if(!why.empty()) { HML_WARN("mqtt: '%s' -> %s refused: %s", from.c_str(), t->name().c_str(), why.c_str()); return false; }
    // the one write pipeline: the tag, its PLC's row, its PLC's connection (write_tag.hpp) - on the UI thread: queued here
    // (network_writes.hpp), written there in the order the messages came. Nobody to answer: the log says a refusal once
    // per topic and reason - a peer that sends every second while the PLC is away is one line.
    const std::string key = from + " -> " + t->name();
    NetworkWrites::Lost lost = NetworkWrites::Lost::None;
    const bool queued = network_writes().post(this, *t, v, { WriteFrom::Mqtt, this }, [this, t, key, from](const hml::WriteResult& r) {
        if(!r.ok()) {
            auto said = refused_said_.find(key);
            if(said == refused_said_.end() || said->second != r.why)
                HML_WARN("mqtt: '%s' -> %s refused: %s", from.c_str(), t->name().c_str(), r.why.c_str());
            refused_said_[key] = r.why;
            return;
        }
        refused_said_.erase(key);
        HML_INFO("mqtt: %s = %s (from '%s')", t->name().c_str(), t->get().format().c_str(), from.c_str());
    }, &lost) != nullptr;
    // (full: counted, said by the system log - NetworkWrites::run; stopping: the drivers go, nothing is written now)
    if(!queued && lost == NetworkWrites::Lost::Stopping) HML_WARN("mqtt: '%s' -> %s not written: the drivers are stopping", from.c_str(), t->name().c_str());
    return queued;
}

void MqttDriver::set_online(bool on)
{
    link_set(on);
    if(online_ == (on ? 1 : 0)) return;
    if(on || online_ == 1) HML_INFO("mqtt %s %s", link_.describe().c_str(), on ? "connected" : "disconnected");
    online_ = on ? 1 : 0;
    if(on) online_since_ = millis();
    // (1: Driver::arm, once the map was read on this connection - a "PLC OK" lamp never lights for old values)
    if(status_tag_ && !on) status_tag_->set_number(0, this);
}

bool MqttDriver::session()
{
    if(!link_.open(host_, port_, tls_, timeout_ms_)) { HML_WARN("mqtt: %s", link_.error().c_str()); return false; }
    if(!send(mqtt::connect(connect_))) return false;
    // read packets: a small buffer of what came in, cut into whole packets
    std::vector<uint8_t> in;
    auto next_packet = [&](uint32_t wait_ms, std::optional<mqtt::Packet>& out) -> int {   // 1 packet, 0 none, -1 broken
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(wait_ms);
        for(;;) {
            if(in.size() >= 2) {
                size_t len = 0;
                const int lb = mqtt::remaining_length(in.data() + 1, in.size() - 1, &len);
                if(lb < 0) { HML_WARN("mqtt: the broker sent a packet that is too large or broken"); return -1; }
                if(lb > 0 && in.size() >= 1 + static_cast<size_t>(lb) + len) {
                    const size_t total = 1 + static_cast<size_t>(lb) + len;
                    std::string err;
                    out = mqtt::parse(in.data(), total, &err);
                    in.erase(in.begin(), in.begin() + static_cast<long>(total));
                    if(!out) { HML_WARN("mqtt: broken packet from the broker (%s)", err.c_str()); return -1; }
                    return 1;
                }
            }
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()).count();
            if(left <= 0 || !running_) return 0;
            uint8_t buf[2048];
            const int n = link_.read(buf, sizeof(buf), static_cast<uint32_t>(std::min<long long>(left, 50)));
            if(n < 0) { HML_WARN("mqtt: %s", link_.error().c_str()); return -1; }
            in.insert(in.end(), buf, buf + n);
            // (what waits here is less than one packet - remaining_length refuses a longer one - and what was just read:
            // a packet of the largest size followed at once by the next one was "too much data", and the driver reconnected)
            if(in.size() > mqtt::kMaxIncoming + 8 + sizeof(buf)) { HML_WARN("mqtt: too much data from the broker"); return -1; }
        }
    };
    std::optional<mqtt::Packet> p;
    int r = next_packet(timeout_ms_, p);
    if(r <= 0 || p->type != mqtt::CONNACK) { HML_WARN("mqtt %s: no CONNACK", link_.describe().c_str()); return false; }
    if(p->return_code != 0) { HML_WARN("mqtt %s: connection refused: %s", link_.describe().c_str(), mqtt::connack_text(p->return_code).c_str()); return false; }
    set_online(true);
    if(!status_topic_.empty()) send(mqtt::publish(status_topic_, "online", 0, true, 0));
    uint16_t sub_id = 0;
    if(!subs_.empty()) {
        std::vector<std::pair<std::string, uint8_t>> topics;
        for(const Sub& s : subs_) topics.emplace_back(s.topic, 1);
        sub_id = next_id_++;
        if(!next_id_) next_id_ = 1;
        if(!send(mqtt::subscribe(sub_id, topics))) return false;
    }
    for(auto& [id, b] : inflight_) {                      // QoS 1 not acknowledged before: again, as duplicates
        b[0] |= 0x08;
        if(!send(b)) return false;
    }
    auto last_send = std::chrono::steady_clock::now(), last_in = last_send;
    bool ping_out = false;
    while(running_) {
        // values to send: changes (the newest of each), then intervals that are due
        Pending todo;
        { std::lock_guard<std::mutex> l(mu_); todo.swap(pending_); }
        const uint32_t now_ms = millis();
        for(size_t i = 0; i < pubs_.size(); i++)
            if(pubs_[i].interval && now_ms - pubs_[i].last_ms >= pubs_[i].interval_ms) { pubs_[i].last_ms = now_ms; put(todo, i, pubs_[i].message ? Value() : pubs_[i].tag->get()); }
        for(auto& [i, v] : todo) {
            const Pub& pb = pubs_[i];
            uint16_t id = 0;
            if(pb.qos) { id = next_id_++; if(!next_id_) next_id_ = 1; }
            MqttBytes b = mqtt::publish(pb.topic, pb.message ? message_of(pb) : payload_of(v), pb.qos, pb.retain, id);
            if(pb.qos) {
                if(inflight_.size() >= 100) inflight_.erase(inflight_.begin());   // (bounded: the oldest goes)
                inflight_[id] = b;
            }
            if(!send(b)) {
                // not sent: keep the newest value for the next connection
                std::lock_guard<std::mutex> l(mu_);
                Pending keep;
                for(auto& kv : todo)
                    if(std::none_of(pending_.begin(), pending_.end(), [&kv](const std::pair<size_t, Value>& p) { return p.first == kv.first; })) keep.push_back(kv);
                keep.insert(keep.end(), pending_.begin(), pending_.end());      // (written since: after them)
                pending_.swap(keep);
                return false;
            }
            last_send = std::chrono::steady_clock::now();
        }
        // what the broker sends
        r = next_packet(50, p);
        if(r < 0) return false;
        const auto t = std::chrono::steady_clock::now();
        if(r > 0) {
            last_in = t;
            if(p->type == mqtt::PUBLISH) {
                for(Sub& s : subs_) {
                    if(s.topic != p->topic) continue;
                    if(p->retain && !s.accept_retained) {
                        // the broker's stored copy, not somebody's command now: it would be written again at every connect
                        if(!s.retained_said) HML_WARN("mqtt: '%s': a retained message is ignored (it would be written again at every connect); \"accept_retained\": true takes it", s.topic.c_str());
                        s.retained_said = true;
                        continue;
                    }
                    if(s.message) apply_message(s, p->payload); else apply_command(s, p->payload);
                }
                if(p->qos == 1 && !send(mqtt::puback(p->packet_id))) return false;
            }
            else if(p->type == mqtt::PUBACK) inflight_.erase(p->packet_id);
            else if(p->type == mqtt::SUBACK && p->packet_id == sub_id) {
                for(size_t i = 0; i < p->granted.size() && i < subs_.size(); i++)
                    if(p->granted[i] == 0x80) HML_WARN("mqtt: the broker refused the subscription to '%s'", subs_[i].topic.c_str());
            }
            else if(p->type == mqtt::PINGRESP) ping_out = false;
        }
        // keep alive: a ping when nothing was sent for half the time; no answer for a whole period = gone
        const auto keep = std::chrono::seconds(connect_.keepalive_s);
        if(t - last_send >= keep / 2 && !ping_out) { if(!send(mqtt::pingreq())) return false; ping_out = true; last_send = t; }
        if(ping_out && t - last_in >= keep) { HML_WARN("mqtt %s: no answer to the keep-alive", link_.describe().c_str()); return false; }
    }
    if(!status_topic_.empty()) send(mqtt::publish(status_topic_, "offline", 0, true, 0));
    send(mqtt::disconnect());
    return true;
}

void MqttDriver::thread_main()
{
    uint32_t backoff = reconnect_ms_;
    while(running_) {
        const bool clean = session();
        const bool was_online = online_ == 1;
        link_.close();
        set_online(false);
        if(!running_ || clean) break;
        // it worked: start again from the short wait - when it lasted (a broker that broke every session at
        // once, a retained message too large, was asked again every second without end)
        if(was_online && millis() - online_since_ > 30000) backoff = reconnect_ms_;
        for(uint32_t t = 0; t < backoff && running_; t += 50) sleep_ms(50);
        backoff = std::min<uint32_t>(backoff * 2, 30000);
    }
    set_online(false);
}

} // namespace

std::unique_ptr<Driver> make_mqtt_driver(const json& cfg)
{
    auto d = std::make_unique<MqttDriver>(cfg);
    if(!d->ok()) return nullptr;
    return d;
}

} // namespace hml
