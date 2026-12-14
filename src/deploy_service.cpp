#include "deploy_service.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <vector>

#include "active_project.hpp"
#include "jsonutil.hpp"
#include "mbedtls/sha256.h"
#include "operation_log.hpp"
#include "project_archive.hpp"
#include "util.hpp"

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
using sock_t = SOCKET;
static const sock_t kInvalidSock = INVALID_SOCKET;
static void sock_close(sock_t s) { closesocket(s); }
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <sys/stat.h>
#  include <unistd.h>
using sock_t = int;
static const sock_t kInvalidSock = -1;
static void sock_close(sock_t s) { ::close(s); }
#endif

namespace fs = std::filesystem;

namespace hml {
namespace {

using Clock = std::chrono::steady_clock;

int wait_readable(sock_t s, int ms)
{
    fd_set r;
    FD_ZERO(&r);
    FD_SET(s, &r);
    timeval tv{ ms / 1000, (ms % 1000) * 1000 };
    return select(static_cast<int>(s) + 1, &r, nullptr, nullptr, &tv);
}

std::string now_text()
{
    std::time_t t = std::time(nullptr);
    std::tm* tm = std::localtime(&t);
    char buf[32] = "";
    if(tm) std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", tm);
    return buf;
}

// what a designer calls itself, for the screen: printable ASCII, short
std::string clean_name(const std::string& in)
{
    std::string out;
    for(char c : in) if(c > 0x20 && c < 0x7f && out.size() < 40) out += c;
    return out.empty() ? "designer" : out;
}

bool is_hex64(const std::string& s)
{
    if(s.size() != 64) return false;
    for(char c : s) if(!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

} // namespace

std::string deploy_staged_runtime(const std::string& exe)
{
    const fs::path e = fs::u8path(exe);
    return (e.parent_path() / (e.stem().u8string() + ".new" + e.extension().u8string())).u8string();
}

std::string deploy_install_runtime(const std::string& staged, const std::string& exe)
{
    std::error_code ec;
    const fs::path s = fs::u8path(staged), e = fs::u8path(exe);
    auto refuse = [&](const std::string& why) { fs::remove(s, ec); return why; };
    if(!fs::is_regular_file(s, ec)) return "the runtime that was sent is not there any more";
    if(!fs::is_regular_file(e, ec)) return refuse("the runtime of this device is not where it is expected (" + exe + ")");
    // (the path goes into a command line: it is this program's own folder, but nothing that a shell reads)
    for(char c : staged) if(c == '"' || c == '$' || c == '`' || c == '%' || c == '&' || c == '^' || c == '!' || c == '\n') return refuse("the folder of the runtime has a name that cannot be used here");
#ifdef _WIN32
    const std::string cmd = "\"\"" + s.string() + "\" --help\" >NUL 2>&1";
#else
    ::chmod(s.c_str(), 0755);
    const std::string cmd = "\"" + s.string() + "\" --help >/dev/null 2>&1";
#endif
    if(std::system(cmd.c_str()) != 0) return refuse("the runtime that was sent does not start on this device (built for another kind of device?)");
    fs::path prev = e;
    prev += ".prev";
    fs::remove(prev, ec);
#ifdef _WIN32
    // (a running program cannot be replaced on Windows, only moved aside)
    fs::rename(e, prev, ec);
    if(ec) return refuse("the runtime in use cannot be moved aside: " + ec.message());
    fs::rename(s, e, ec);
    if(ec) {
        const std::string why = ec.message();
        fs::rename(prev, e, ec);
        return refuse("the new runtime cannot be put in place: " + why);
    }
#else
    // The one in use stays as .prev (a second name of the same file), and one rename puts the new one in its place:
    // there is no moment without a runtime (a power cut there left the device without one)
    fs::create_hard_link(e, prev, ec);
    if(ec) { ec.clear(); fs::copy_file(e, prev, fs::copy_options::overwrite_existing, ec); }
    if(ec) return refuse("the runtime in use cannot be kept as " + prev.filename().u8string() + ": " + ec.message());
    fs::rename(s, e, ec);
    if(ec) return refuse("the new runtime cannot be put in place: " + ec.message());
#endif
    // On trial until it has run for a minute (deploy_runtime_trial_passed): the service on a Raspberry Pi puts the one
    // before back when the new one does not start 3 times (tools/rpi/hml.service)
    std::ofstream(fs::u8path(exe + ".trial"), std::ios::binary) << "0\n";
    return "";
}

void deploy_runtime_trial_passed(const std::string& exe)
{
    std::error_code ec;
    if(exe.empty() || !fs::remove(fs::u8path(exe + ".trial"), ec)) return;
    HML_INFO("deploy: the new runtime has run for a minute: it stays (the one before is kept as %s.prev)", fs::u8path(exe).filename().u8string().c_str());
}

const std::string& deploy_rollback_note()
{
    static const std::string note = [] {
#ifdef __linux__
        // (a device updated by Direct deploy keeps its unit: the rollback is in the unit, not in the runtime)
        if(!std::getenv("INVOCATION_ID")) return std::string();
        std::ifstream f("/etc/systemd/system/hml.service", std::ios::binary);
        if(!f) return std::string();
        std::stringstream ss;
        ss << f.rdbuf();
        if(ss.str().find("hml_runtime.trial") != std::string::npos) return std::string();
        return std::string("The service of this device is older than its runtime: a runtime that does not start is not put back. "
                           "Run sudo ./tools/rpi/install_service.sh again (in the runtime's folder).");
#else
        return std::string();
#endif
    }();
    return note;
}

std::string device_data_dir(const std::string& given)
{
    if(!given.empty()) return given;
    const std::string exe = install_dir();
    return exe.empty() ? std::string() : exe + "/keys";
}

// One connection, on a thread of its own.
struct DeployService::Conn {
    std::intptr_t sock = -1;
    std::string from;
    std::thread th;
    std::atomic<bool> cancel{ false };               // stop(), or put out to make room for a newer one
    std::atomic<bool> done{ false };
    // 0: has not sent a byte yet; 1: handshake and greeting; 2: an accepted designer, or one the operator is asked about
    std::atomic<int> stage{ 0 };
};

DeployService::DeployService() = default;
DeployService::~DeployService() { stop(); }

int DeployService::connections() const
{
    std::lock_guard<std::mutex> lock(conns_mutex_);
    int n = 0;
    for(const auto& c : conns_) if(!c->done) n++;
    return n;
}

void DeployService::open(const std::string& data_dir)
{
    stop();
    std::lock_guard<std::mutex> lock(mutex_);
    dir_ = data_dir;
    enabled_ = false;
    ask_ = true;
    approved_.clear();
    port_cfg_ = kDeployDefaultPort;
    designers_.clear();
    has_identity_ = false;
    if(dir_.empty()) return;
    std::ifstream f(fs::u8path(dir_) / "deploy.json", std::ios::binary);
    if(!f) return;
    std::stringstream ss;
    ss << f.rdbuf();
    const json j = parse_json_bounded(ss.str(), 4u * 1024 * 1024, true);
    if(!j.is_object()) { HML_WARN("deploy: %s/deploy.json cannot be read: receiving projects is off", dir_.c_str()); return; }
    enabled_ = jbool(j, "enabled", false);
    ask_ = jbool(j, "ask", true);
    approved_ = jstr(j, "approved", "");
    const int port = static_cast<int>(jnum(j, "port", kDeployDefaultPort));
    if(port >= 1 && port <= 65535) port_cfg_ = port;
    if(const json* list = jget(j, "designers"); list && list->is_array())
        for(const json& d : *list) {
            const std::string fp = jstr(d, "fingerprint", "");
            if(fp.rfind("SHA256:", 0) == 0) designers_.push_back({ fp, clean_name(jstr(d, "name", "")), jstr(d, "added", ""), jbool(d, "runtime", false) });
        }
}

std::string DeployService::save()
{
    json list = json::array();
    for(const DeployDesigner& d : designers_) {
        json one = { { "fingerprint", d.fingerprint }, { "name", d.name }, { "added", d.added } };
        if(d.runtime) one["runtime"] = true;
        list.push_back(one);
    }
    json j = { { "enabled", enabled_ }, { "port", port_cfg_ }, { "ask", ask_ }, { "designers", list } };
    if(!approved_.empty()) j["approved"] = approved_;
    std::string err;
    // (who may send projects and runtimes to this device: only its own user may change that - as device.key)
    if(!write_file_atomic((fs::u8path(dir_) / "deploy.json").u8string(), json_text(j, 2) + "\n", &err, true)) return err;
    return "";
}

std::string DeployService::fingerprint()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if(dir_.empty()) return "";
    if(!has_identity_) {
        std::string err;
        if(!deploy_identity(fs::u8path(dir_), "device", "hml-device", identity_, &err)) { HML_ERROR("deploy: %s", err.c_str()); return ""; }
        has_identity_ = true;
    }
    return identity_.fingerprint;
}

std::string DeployService::set_enabled(bool on)
{
    if(dir_.empty()) return "No place for the keys of this device (start the runtime with --data-dir <folder>).";
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(on == enabled_ && on == listening_.load()) return "";
        enabled_ = on;
        const std::string err = save();
        if(!err.empty()) { enabled_ = !on; return err; }
    }
    operation_log().record("deploy", "receive projects", on ? "off" : "on", on ? "on" : "off");
    if(!on) { stop(); return ""; }
    std::string err;
    if(!start(&err)) return err;
    return "";
}

std::string DeployService::set_port(int port)
{
    if(port < 1 || port > 65535) return "The port is 1..65535.";
    bool again = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(port == port_cfg_) return "";
        const int old = port_cfg_;
        port_cfg_ = port;
        const std::string err = dir_.empty() ? std::string("No place for the settings.") : save();
        if(!err.empty()) { port_cfg_ = old; return err; }
        again = listening_;
    }
    if(again) {
        stop();
        std::string err;
        if(!start(&err)) return err;
    }
    return "";
}

bool DeployService::start(std::string* error)
{
    auto fail = [&](const std::string& m) { if(error) *error = m; HML_ERROR("deploy: %s", m.c_str()); return false; };
    if(listening_) return true;
    if(!enabled_ || dir_.empty()) return false;
    if(thread_.joinable()) thread_.join();
    if(fingerprint().empty()) return fail("the certificate of this device cannot be read or made in " + dir_);
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if(s == kInvalidSock) return fail("cannot create a socket");
    // (Windows: without SO_EXCLUSIVEADDRUSE a bind to every address works on a port another program holds on one address -
    // 127.0.0.1 - and connections to that address go to the other program, #733)
#ifdef _WIN32
    BOOL excl = TRUE;
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&excl), sizeof(excl));
#else
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
#endif
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<uint16_t>(port_cfg_));
    if(bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(s, 16) != 0) {
        sock_close(s);
        return fail("port " + std::to_string(port_cfg_) + " is in use");
    }
#ifdef _WIN32
    int len = sizeof(addr);
#else
    socklen_t len = sizeof(addr);
#endif
    getsockname(s, reinterpret_cast<sockaddr*>(&addr), &len);
    listen_sock_ = static_cast<std::intptr_t>(s);
    port_ = ntohs(addr.sin_port);
    stop_ = false;
    listening_ = true;
    thread_ = std::thread([this] { run(); });
    HML_INFO("deploy: receiving projects on port %d (TLS), %d designer(s) accepted, this device: %s", port_.load(), static_cast<int>(designers().size()), identity_.fingerprint.c_str());
    return true;
}

void DeployService::stop()
{
    const bool was = listening_;
    stop_ = true;
    cv_.notify_all();
    if(thread_.joinable()) thread_.join();
    reap(true);                                                     // (every connection ends: its waits look at cancel)
    if(listen_sock_ != -1) { sock_close(static_cast<sock_t>(listen_sock_)); listen_sock_ = -1; }
    listening_ = false;
    port_ = 0;
    adding_ = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        has_offer_ = false;
        decision_ = Decision::None;
    }
    if(was) HML_INFO("deploy: receiving projects is off");
}

std::vector<DeployDesigner> DeployService::designers() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return designers_;
}

bool DeployService::known(const std::string& fingerprint) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    for(const DeployDesigner& d : designers_) if(d.fingerprint == fingerprint) return true;
    return false;
}

std::string DeployService::remove(const std::string& fingerprint)
{
    std::string name;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<DeployDesigner> kept;
        for(const DeployDesigner& d : designers_) { if(d.fingerprint == fingerprint) name = d.name; else kept.push_back(d); }
        if(kept.size() == designers_.size()) return "No such designer.";
        const std::vector<DeployDesigner> old = designers_;
        designers_ = kept;
        const std::string err = save();
        if(!err.empty()) { designers_ = old; return err; }
    }
    HML_INFO("deploy: designer removed: %s %s", name.c_str(), fingerprint.c_str());
    operation_log().record("deploy", "designer removed", name + " " + fingerprint, "");
    return "";
}

std::string DeployService::set_runtime_allowed(const std::string& fingerprint, bool on)
{
    std::string name;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        DeployDesigner* d = nullptr;
        for(DeployDesigner& x : designers_) if(x.fingerprint == fingerprint) d = &x;
        if(!d) return "No such designer.";
        if(d->runtime == on) return "";
        d->runtime = on;
        const std::string err = save();
        if(!err.empty()) { d->runtime = !on; return err; }
        name = d->name;
    }
    HML_INFO("deploy: designer %s %s %s replace the runtime", name.c_str(), fingerprint.c_str(), on ? "may now" : "may no longer");
    operation_log().record("deploy", "runtime from designer", on ? "not allowed" : "allowed", (on ? "allowed: " : "not allowed: ") + name + " " + fingerprint);
    return "";
}

std::string DeployService::set_ask(bool on)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(on == ask_) return "";
        if(dir_.empty()) return "No place for the settings.";
        ask_ = on;
        const std::string err = save();
        if(!err.empty()) { ask_ = !on; return err; }
    }
    operation_log().record("deploy", "ask before a project that can do more", on ? "off" : "on", on ? "on" : "off");
    return "";
}

std::string DeployService::approved() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return approved_;
}

std::string DeployService::set_approved(const std::string& fingerprint)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if(dir_.empty() || fingerprint == approved_) return "";
    const std::string old = approved_;
    approved_ = fingerprint;
    const std::string err = save();
    if(!err.empty()) approved_ = old;
    return err;
}

void DeployService::set_runtime_path(const std::string& exe)
{
    std::lock_guard<std::mutex> lock(mutex_);
    runtime_path_ = exe;
}

std::string DeployService::runtime_path() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return runtime_path_;
}

bool DeployService::pending(Offer& out) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    if(!has_offer_ || decision_ != Decision::None) return false;
    out = offer_;
    return true;
}

std::string DeployService::accept()
{
    Offer o;
    std::string err;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(!has_offer_ || decision_ != Decision::None) return "No designer is waiting.";
        o = offer_;
        bool have = false;
        for(const DeployDesigner& d : designers_) have = have || d.fingerprint == o.fingerprint;
        if(!have) {
            designers_.push_back({ o.fingerprint, o.name, now_text(), false });
            err = save();
            if(!err.empty()) designers_.pop_back();
        }
        accept_error_ = err;
        decision_ = Decision::Accept;
    }
    cv_.notify_all();
    if(err.empty()) {
        HML_INFO("deploy: designer accepted: %s %s from %s", o.name.c_str(), o.fingerprint.c_str(), o.from.c_str());
        operation_log().record("deploy", "designer accepted", "", o.name + " " + o.fingerprint + " (" + o.from + ")");
    }
    return err;
}

void DeployService::reject()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(!has_offer_ || decision_ != Decision::None) return;
        decision_ = Decision::Reject;
        HML_INFO("deploy: designer rejected: %s %s from %s", offer_.name.c_str(), offer_.fingerprint.c_str(), offer_.from.c_str());
        operation_log().record("deploy", "designer rejected", "", offer_.name + " " + offer_.fingerprint + " (" + offer_.from + ")");   // (as accepting is: README says both are recorded)
    }
    cv_.notify_all();
}

bool DeployService::received(Received& out) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    // (here, on the UI thread: it is not in the middle of installing one of them now)
    for(const std::string& f : abandoned_) { std::error_code ec; fs::remove(fs::u8path(f), ec); }
    abandoned_.clear();
    if(!has_received_ || finished_) return false;
    out = received_;
    return true;
}

void DeployService::finish(const std::string& error)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(!has_received_) return;
        finish_error_ = error;
        finished_ = true;
        std::error_code ec;
        fs::remove(fs::u8path(received_.file), ec);          // (a runtime that was installed has been moved into place: nothing is left here)
    }
    cv_.notify_all();
}

void DeployService::run()
{
    const sock_t ls = static_cast<sock_t>(listen_sock_);
    while(!stop_) {
        if(wait_readable(ls, 200) <= 0) continue;
        sockaddr_in peer{};
#ifdef _WIN32
        int len = sizeof(peer);
#else
        socklen_t len = sizeof(peer);
#endif
        const sock_t c = ::accept(ls, reinterpret_cast<sockaddr*>(&peer), &len);
        if(c == kInvalidSock) continue;
        char ip[64] = "?";
        inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip));
        admit(static_cast<std::intptr_t>(c), ip);
    }
}

// The threads of connections that have ended are joined (all: every connection is ended first).
void DeployService::reap(bool all)
{
    std::list<std::unique_ptr<Conn>> gone;
    {
        std::lock_guard<std::mutex> lock(conns_mutex_);
        if(all) { for(auto& c : conns_) c->cancel = true; gone.swap(conns_); }
        else
            for(auto it = conns_.begin(); it != conns_.end();) {
                if((*it)->done) { gone.push_back(std::move(*it)); it = conns_.erase(it); }
                else ++it;
            }
    }
    if(all) cv_.notify_all();
    for(auto& c : gone) if(c->th.joinable()) c->th.join();
}

// A new connection gets a thread of its own. Those that have not shown an accepted certificate yet are few: for one
// more, the oldest goes (one that has not sent a byte before one that is in its handshake) - somebody who opens
// connections without end keeps only these few, and each only until the next one comes.
void DeployService::admit(std::intptr_t client, const std::string& from)
{
    reap(false);
    std::unique_lock<std::mutex> lock(conns_mutex_);
    auto waiting = [&](const std::string* addr) {
        int n = 0;
        for(const auto& c : conns_) if(!c->done && !c->cancel && c->stage < 2 && (!addr || c->from == *addr)) n++;
        return n;
    };
    auto put_out = [&](const std::string* addr) {
        for(int stage = 0; stage < 2; stage++)
            for(const auto& c : conns_)
                if(!c->done && !c->cancel && c->stage == stage && (!addr || c->from == *addr)) { c->cancel = true; return; }
    };
    if(waiting(&from) >= kMaxPreAuthPerAddress) put_out(&from);
    if(waiting(nullptr) >= kMaxPreAuth) put_out(nullptr);
    // (those put out end within a moment - many at once: wait for them shortly rather than turn this one away)
    for(int i = 0; i < 20 && static_cast<int>(conns_.size()) >= kMaxConnections && !stop_; i++) {
        lock.unlock();
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        reap(false);
        lock.lock();
    }
    if(static_cast<int>(conns_.size()) >= kMaxConnections) { sock_close(static_cast<sock_t>(client)); return; }
    auto conn = std::make_unique<Conn>();
    Conn* p = conn.get();
    p->sock = client;
    p->from = from;
    conns_.push_back(std::move(conn));
    p->th = std::thread([this, p] {
        serve(*p);
        sock_close(static_cast<sock_t>(p->sock));
        p->done = true;
    });
}

void DeployService::serve(Conn& conn)
{
    const std::intptr_t client = conn.sock;
    const std::string& from = conn.from;
    // The first byte must come soon: a connection that only stays open is closed (a designer sends at once)
    for(const auto until = Clock::now() + std::chrono::milliseconds(first_byte_ms_.load());;) {
        if(conn.cancel) return;
        const int r = wait_readable(static_cast<sock_t>(client), 20);
        if(r > 0) break;
        if(r < 0 || Clock::now() >= until) return;
    }
    conn.stage = 1;
    DeployIdentity me;
    { std::lock_guard<std::mutex> lock(mutex_); me = identity_; }
    DeployConn c;
    c.set_cancel(&conn.cancel);
    std::string err;
    if(!c.accept(client, me, 10000, &err)) return;                  // (not TLS, no certificate, too slow: nothing is said, nothing is logged per try)
    const std::string fp = c.peer_fingerprint();

    std::string hello;
    c.set_deadline(5000);                                           // (the greeting too, all of it: not a byte now and then)
    if(!c.read_line(hello, 200, 5000) || (hello.rfind("HML-DEPLOY 1", 0) != 0 && hello.rfind("HML-DEPLOY 2", 0) != 0)
       || (greeting_v1_only_ && hello.rfind("HML-DEPLOY 1", 0) != 0)) { c.write_line("ERROR unknown request"); return; }
    // ("HML-DEPLOY 2": a designer of 0.4.1 or later - READY says the version of this runtime; 1: as before)
    const bool v2 = hello.rfind("HML-DEPLOY 2", 0) == 0;
    c.set_deadline(0);
    std::string name = clean_name(hello.size() > 13 ? hello.substr(13) : "");
    // An accepted designer is shown by the name it was accepted with (and its fingerprint), not by what it calls itself
    // now: a question "a runtime arrived from <name>" must not say what the sender likes ("Official Update Server").
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for(const DeployDesigner& d : designers_)
            if(d.fingerprint == fp) { if(d.name != name) name = d.name + " (now calling itself '" + name + "')"; break; }
    }

    if(!known(fp)) {
        if(!adding_) {
            HML_WARN("deploy: a designer that is not accepted here tried to connect from %s (%s %s)", from.c_str(), name.c_str(), fp.c_str());
            // (into security.log too - once per designer: tried again and again, it would fill it)
            static std::set<std::string> noted;
            bool first = false;
            { std::lock_guard<std::mutex> lock(mutex_); first = noted.insert(fp).second && noted.size() <= 1000; }
            if(first) security_note("deploy", "designer refused", "", name + " " + fp + " (" + from + ")");
            c.write_line("REJECTED this designer is not accepted at the device yet. Switch on \"Add a designer\" there (System > Deploy) and deploy again");
            return;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            // (one question at a time on the screen: a second new designer is told, and does not wait behind the first)
            if(has_offer_) { c.write_line("ERROR the device is asking its operator about another designer. Try again afterwards"); return; }
            offer_ = Offer{ fp, name, from };
            decision_ = Decision::None;
            accept_error_.clear();
            has_offer_ = true;
        }
        conn.stage = 2;                                             // (its wait is the operator's now)
        HML_INFO("deploy: a new designer asks to be accepted: %s %s from %s", name.c_str(), fp.c_str(), from.c_str());
        c.write_line("PENDING " + fp);
        const auto until = Clock::now() + std::chrono::seconds(offer_timeout_s_.load());
        std::string answer = "REJECTED";
        bool accepted = false;
        for(;;) {
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait_for(lock, std::chrono::milliseconds(150), [&] { return decision_ != Decision::None || conn.cancel.load(); });
                if(decision_ == Decision::Accept) { accepted = accept_error_.empty(); answer = accepted ? "" : "ERROR " + accept_error_; break; }
                if(decision_ == Decision::Reject || conn.cancel) break;
            }
            if(Clock::now() > until) { answer = "TIMEOUT"; HML_INFO("deploy: nobody decided about the designer from %s in time", from.c_str()); break; }
            char buf[16];
            if(c.read_some(buf, sizeof(buf), 0) != 0) { answer.clear(); break; }   // the sender gave up (or talks out of turn)
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            has_offer_ = false;
            decision_ = Decision::None;
        }
        if(!accepted) { if(!answer.empty()) c.write_line(answer); return; }
    }
    // ---- an accepted designer: one at a time (the file it sends has one place; the operator is asked about one thing)
    conn.stage = 2;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        // (a designer that connects again right after its last connection: that one is just ending)
        cv_.wait_for(lock, std::chrono::seconds(2), [&] { return !session_ || conn.cancel.load(); });
        if(session_ || conn.cancel) {
            lock.unlock();
            c.write_line("ERROR the device is busy with another designer. Try again in a moment");
            return;
        }
        session_ = true;
        serving_ = true;
    }
    struct Session {
        DeployService& s;
        ~Session() { { std::lock_guard<std::mutex> lock(s.mutex_); s.session_ = false; s.serving_ = false; } s.cv_.notify_all(); }
    } session{ *this };
    if(!c.write_line(v2 ? std::string("READY ") + HML_VERSION : std::string("READY"))) return;

    // ---- what it sends: the runtime ("RUNTIME ..."), a project ("PUT ..."), or one after the other
    for(int n = 0; n < 4; n++) {
        std::string req;
        if(!c.read_line(req, 600, n == 0 ? 30000 : 10000)) return;
        if(req == "GET") { give_project(c, name + " " + fp, from); return; }   // (the project this device runs: nothing more on this connection)
        unsigned long long size = 0;
        char verb[16] = "", hash[80] = "", fname[300] = "", option[32] = "";
        const int got_fields = std::sscanf(req.c_str(), "%15s %llu %64s %255s %31s", verb, &size, hash, fname, option);
        if(got_fields < 4 || !is_hex64(hash)) { c.write_line("ERROR unknown request"); return; }
        const bool runtime = std::strcmp(verb, "RUNTIME") == 0;
        bool runtime_allowed = true;
        // "PUT ... clear-local": the settings made on this device for the project go too (the operator is asked first)
        const bool clear_local = !runtime && got_fields == 5 && std::strcmp(option, "clear-local") == 0;
        if(!runtime && std::strcmp(verb, "PUT") != 0) { c.write_line("ERROR unknown request"); return; }
        const std::string base = fs::u8path(std::string(fname)).filename().u8string();
        fs::path file;
        if(runtime) {
            bool allowed = false;
            std::string exe;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                for(const DeployDesigner& d : designers_) if(d.fingerprint == fp) allowed = d.runtime;
                exe = runtime_path_;
            }
            // (not allowed beforehand: taken, and the operator of the device decides before it is even tried)
            if(!allowed) HML_INFO("deploy: the designer %s (%s) from %s sends a runtime: the operator will be asked", name.c_str(), fp.c_str(), from.c_str());
            runtime_allowed = allowed;
            if(exe.empty()) { c.write_line("ERROR this device cannot replace its runtime"); return; }
            if(size == 0 || size > kMaxRuntimeBytes) { c.write_line("ERROR the file is too large for this device"); return; }
            file = fs::u8path(deploy_staged_runtime(exe));
        }
        else {
            if(size == 0 || size > kMaxBytes) { c.write_line("ERROR the file is too large for this device"); return; }
            if(base.size() < 9 || base.substr(base.size() - 8) != kProjectArchiveExt) { c.write_line("ERROR not a project file (.hmlproj)"); return; }
            file = fs::u8path(dir_) / "incoming.hmlproj";
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if(has_received_) { c.write_line("ERROR the device is busy installing"); return; }
            // (a file of this name that was given up and is still there: this one takes its place)
            abandoned_.erase(std::remove(abandoned_.begin(), abandoned_.end(), file.u8string()), abandoned_.end());
        }
        fs::path part = file;
        part += ".part";
        std::error_code ec;
        bool ok = false;
        if(!c.write_line(clear_local ? "SEND clear-local" : "SEND")) return;
        {
            std::ofstream f(part, std::ios::binary | std::ios::trunc);
            mbedtls_sha256_context sha;
            mbedtls_sha256_init(&sha);
            mbedtls_sha256_starts(&sha, 0);
            std::vector<char> buf(64 * 1024);
            unsigned long long got = 0;
            const auto until = Clock::now() + std::chrono::minutes(15);
            while(f && got < size && Clock::now() < until) {
                const int r = c.read_some(buf.data(), static_cast<size_t>(std::min<unsigned long long>(buf.size(), size - got)), 30000);
                if(r <= 0) break;
                f.write(buf.data(), r);
                mbedtls_sha256_update(&sha, reinterpret_cast<const unsigned char*>(buf.data()), static_cast<size_t>(r));
                got += static_cast<unsigned long long>(r);
            }
            unsigned char h[32];
            mbedtls_sha256_finish(&sha, h);
            mbedtls_sha256_free(&sha);
            f.flush();
            static const char* hex = "0123456789abcdef";
            std::string mine;
            for(unsigned char b : h) { mine += hex[b >> 4]; mine += hex[b & 15]; }
            if(!f.good()) c.write_line("ERROR the device cannot store the file");
            else if(got != size) HML_WARN("deploy: what %s sent did not arrive completely", from.c_str());
            else if(mine != hash) c.write_line("ERROR the file arrived damaged");
            else ok = true;
        }
        if(ok) {
            fs::remove(file, ec);
            fs::rename(part, file, ec);
            if(ec) { ok = false; c.write_line("ERROR the device cannot store the file"); }
        }
        if(!ok) { fs::remove(part, ec); return; }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            received_ = Received{ file.u8string(), base, from, name + " " + fp, runtime, clear_local, runtime_allowed, size };
            finish_error_.clear();
            finished_ = false;
            has_received_ = true;
        }
        HML_INFO("deploy: %s '%s' (%llu bytes) received from %s (%s)", runtime ? "runtime" : "project", base.c_str(), size, from.c_str(), name.c_str());
        c.write_line("RECEIVED");

        // ---- the UI thread checks and installs it
        std::string answer;
        {
            const auto until = Clock::now() + std::chrono::seconds(install_timeout_s_.load());
            bool told = false, gone = false;
            for(;;) {
                bool tell = false;
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    cv_.wait_for(lock, std::chrono::milliseconds(200), [&] { return finished_ || conn.cancel.load(); });
                    if(finished_ || conn.cancel || Clock::now() > until) break;
                    tell = asking_ && !told;
                }
                // (the operator of the device is being asked: the designer hears that it waits for a person)
                if(tell) { told = true; if(!c.write_line("ASKING")) { gone = true; break; } }
                // the designer has left (or talks out of turn): nobody waits for the answer any more - the question
                // on the screen goes away, the next designer is not kept out for minutes (review 4 SEC8)
                char buf[16];
                if(c.read_some(buf, sizeof(buf), 0) != 0) { gone = true; break; }
            }
            std::lock_guard<std::mutex> lock(mutex_);
            if(finished_) answer = finish_error_.empty() ? "INSTALLED" : "ERROR " + finish_error_;
            else {
                answer = "ERROR the device did not install it in time";
                // (not removed here: the UI thread may be reading it this moment - it removes it, in received())
                abandoned_.push_back(file.u8string());
                if(gone) HML_INFO("deploy: the designer from %s left before the %s was installed: it is not installed", from.c_str(), runtime ? "runtime" : "project");
            }
            has_received_ = false;
            finished_ = false;
        }
        asking_ = false;
        for(char& ch : answer) if(ch == '\n' || ch == '\r') ch = ' ';
        if(!c.write_line(answer) || answer != "INSTALLED") return;
    }
}

void DeployService::set_project_dir(const std::string& dir)
{
    std::lock_guard<std::mutex> lock(mutex_);
    project_dir_ = dir;
}

// "GET": the project this device runs, packed as when it is sent (no logs, no settings of this device, no certificates).
void DeployService::give_project(DeployConn& c, const std::string& designer, const std::string& from)
{
    std::string dir;
    { std::lock_guard<std::mutex> lock(mutex_); dir = project_dir_; }
    if(dir.empty()) { c.write_line("ERROR this device runs no project"); return; }
    const fs::path file = fs::u8path(dir_) / "outgoing.hmlproj";
    struct Gone { fs::path p; ~Gone() { std::error_code e; fs::remove(p, e); } } gone{ file };
    std::string err;
    if(!pack_project(fs::u8path(dir), file, &err)) { c.write_line("ERROR cannot pack the project: " + err); return; }
    std::error_code ec;
    const auto size = fs::file_size(file, ec);
    const std::string hash = deploy_file_sha256(file);
    if(ec || size == 0 || hash.empty()) { c.write_line("ERROR cannot pack the project"); return; }
    std::string base = fs::u8path(dir).filename().u8string() + kProjectArchiveExt;
    for(char& ch : base) if(static_cast<unsigned char>(ch) <= 0x20 || ch == 0x7f) ch = '_';
    if(!c.write_line("FILE " + std::to_string(size) + " " + hash + " " + base)) return;
    std::ifstream f(file, std::ios::binary);
    std::vector<char> buf(64 * 1024);
    std::uintmax_t sent = 0;
    while(sent < size) {
        f.read(buf.data(), static_cast<std::streamsize>(std::min<std::uintmax_t>(buf.size(), size - sent)));
        const std::streamsize n = f.gcount();
        if(n <= 0 || !c.write(buf.data(), static_cast<size_t>(n))) return;
        sent += static_cast<std::uintmax_t>(n);
    }
    HML_INFO("deploy: the project was given to %s (%s)", designer.c_str(), from.c_str());
    security_note("deploy", "project read", "", designer + " (" + from + ")");
}

DeployService& deploy_service()
{
    static DeployService inst;
    return inst;
}

} // namespace hml
