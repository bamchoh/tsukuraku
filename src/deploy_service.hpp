// Receiving a project from the designer without SSH (deploy_link.hpp has the protocol).
//
// The device decides everything, and nothing here can be turned on by a project:
//   - Off unless the operator has switched it on (System > Deploy). The port is closed then.
//   - A designer is known by the fingerprint of its certificate. A new one is only offered to
//     the operator while "Add a designer" is on (a few minutes), and waits until the operator
//     has compared the fingerprint and pressed Accept. Until then it is told nothing about
//     the device and nothing is taken from it.
//   - An accepted designer may send a project file. It is written next to the keys, compared
//     with the checksum it came with, and handed to the UI thread, which checks and installs
//     it like one from a USB memory (transfer.hpp) and restarts.
//   - A project that can do more or other things than the one it replaces (capabilities.hpp:
//     another device to write to, another address to send to, another port, another script
//     that runs by itself) is not installed by itself: the operator sees the list and decides
//     (System > Deploy; "Ask before ..." can be switched off there). What was agreed to is
//     remembered by its fingerprint, so the next project with the same list just goes in.
//   - An accepted designer may also ask for the project the device runs ("GET"), to compare it with its own before a
//     deploy: whoever may replace the project may read it. Logs, the device's own settings and certificates are not in it;
//     that it was read goes into the security log.
//   - The runtime itself (the program) is taken only from a designer that the operator has
//     allowed to replace it, one by one (System > Deploy > Runtime; off for every designer
//     until then): whoever may replace the program can do anything on the device. What
//     arrives is compared with its checksum and started once ("--help") before it is put in
//     place, so that a file for another kind of device changes nothing; the runtime it
//     replaces stays next to it as "<name>.prev".
//
// Connections: each one is served on a thread of its own, so that one that says nothing, or sends a byte now and
// then, keeps nobody else out (review 4 SEC7: the handshake was done on the one accepting thread). Before a
// designer has shown who it is, only a few connections are held (kMaxPreAuth, kMaxPreAuthPerAddress); when one more
// comes, the oldest of them goes - a silent one first. A connection must send its first byte within a few seconds.
// One accepted designer is served at a time: a second one is told that the device is busy instead of waiting
// without a word. While the device waits for its operator (or for the installing), it notices that the designer
// has left, and stops waiting (SEC8).
//
// What the device keeps for this lies in its data folder (never in a project, never in
// ~/.ssh): the folder given with --data-dir, else "keys" next to the executable.
//   device.crt, device.key     the device's own certificate and private key
//   deploy.json                { "enabled", "port", "ask", "approved", "designers": [ { "fingerprint", "name", "added", "runtime" } ] }
//   incoming.hmlproj           a project that was received and is being installed
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "deploy_link.hpp"

namespace hml {

// The data folder of this device: `given` (--data-dir) or <folder of the executable>/keys.
std::string device_data_dir(const std::string& given = "");

struct DeployDesigner {
    std::string fingerprint, name, added;      // added: "YYYY-MM-DD HH:MM"
    bool        runtime = false;               // may replace the runtime of the device
};

// Where a runtime that arrives is written before it replaces `exe`: next to it (the same file
// system, so that putting it in place is one rename).
std::string deploy_staged_runtime(const std::string& exe);
// Put a runtime that was received (`staged`) in the place of `exe`: it must start here
// ("<staged> --help" ends with 0), the one it replaces is kept as "<exe>.prev". Returns "" or
// why not; then `exe` is what it was and `staged` is gone. The caller restarts afterwards.
std::string deploy_install_runtime(const std::string& staged, const std::string& exe);
// A runtime put in place by deploy_install_runtime is on trial (<exe>.trial) until this is called: it has run for a
// minute. Before that, tools/rpi/hml.service puts the one before (<exe>.prev) back when it does not start 3 times.
void deploy_runtime_trial_passed(const std::string& exe);
// "" - or, started by a systemd service whose unit is older than the runtime trial (installed before 0.5.0, a runtime
// updated by deploy since): a note that a runtime that does not start is not put back, and what to run
const std::string& deploy_rollback_note();

class DeployService {
public:
    static constexpr uint64_t kMaxBytes = 512ull * 1024 * 1024;
    static constexpr uint64_t kMaxRuntimeBytes = 256ull * 1024 * 1024;
    static constexpr int kMaxPreAuth = 12;             // connections that have not shown an accepted certificate yet
    static constexpr int kMaxPreAuthPerAddress = 4;    // ... from one address
    static constexpr int kMaxConnections = 32;         // all of them, those that are just ending too (one more is closed)

    DeployService();
    ~DeployService();
    DeployService(const DeployService&) = delete;
    DeployService& operator=(const DeployService&) = delete;

    // Where the device keeps its keys and settings; reads deploy.json. "" = not available
    // (the page says so). Does not start anything.
    void open(const std::string& data_dir);
    const std::string& data_dir() const { return dir_; }
    bool available() const { return !dir_.empty(); }

    // ---- receiving projects: the setting is kept (deploy.json)
    bool enabled() const { return enabled_; }
    int  configured_port() const { return port_cfg_; }
    std::string set_enabled(bool on);                // "" or why not; starts / stops listening
    std::string set_port(int port);
    bool start(std::string* error = nullptr);        // listen if enabled (called once at startup)
    void stop();
    bool listening() const { return listening_; }
    int  port() const { return port_; }              // the port it listens on (0 = it does not)
    std::string fingerprint();                       // of the device's certificate (made when first asked for)

    // ---- the designers that may send
    std::vector<DeployDesigner> designers() const;
    std::string remove(const std::string& fingerprint);
    // May this designer replace the runtime? Kept in deploy.json. "" or why not.
    std::string set_runtime_allowed(const std::string& fingerprint, bool on);
    // The program file a runtime that arrives replaces ("" = this device cannot: nothing is taken).
    void set_runtime_path(const std::string& exe);
    // The folder of the project this device runs: what an accepted designer gets when it asks for it ("GET").
    void set_project_dir(const std::string& dir);
    std::string runtime_path() const;
    void set_adding(bool on) { adding_ = on; }       // new designers are offered to the operator
    // Answer as a runtime of 0.4.0 does: only the greeting "HML-DEPLOY 1" (a test of the designer's fallback)
    void set_greeting_v1_only(bool on) { greeting_v1_only_ = on; }
    bool adding() const { return adding_; }

    struct Offer { std::string fingerprint, name, from; };
    bool pending(Offer& out) const;                  // a new designer waits for the operator
    std::string accept();                            // "" or why it could not be kept
    void reject();
    void set_offer_timeout(int seconds) { offer_timeout_s_ = seconds; }

    // ---- a project that can do more than the one before: ask the operator first?
    bool ask() const { return ask_; }
    std::string set_ask(bool on);
    // The fingerprint of what the operator agreed to last ("" = nothing yet: what runs now counts).
    std::string approved() const;
    std::string set_approved(const std::string& fingerprint);
    // The page is asking the operator about what arrived: the designer is told that it waits.
    void set_asking(bool on) { asking_ = on; }

    // ---- a project that arrived (UI thread)
    // clear_local: remove project.local.json too. allowed: a runtime from a designer allowed to replace it at
    // any time (System > Deploy > Runtime); else the operator of the device is asked when it arrives
    struct Received { std::string file, name, from, designer; bool runtime = false; bool clear_local = false; bool allowed = true; unsigned long long size = 0; };
    bool received(Received& out) const;              // waits to be installed
    bool serving() const { return serving_; }        // a designer is connected (more may follow: restart afterwards)
    // Tell the sender how it went ("" = installed) and forget the file.
    void finish(const std::string& error);
    void set_install_timeout(int seconds) { install_timeout_s_ = seconds; }
    // How long a connection may stay silent before its first byte (default 3000 ms)
    void set_first_byte_timeout(int ms) { first_byte_ms_ = ms; }
    int  connections() const;                        // connections being served now

private:
    struct Conn;
    void run();
    void admit(std::intptr_t client, const std::string& from);
    void reap(bool all);
    void serve(Conn& conn);
    void give_project(DeployConn& c, const std::string& designer, const std::string& from);
    std::string save();
    bool known(const std::string& fingerprint) const;

    std::string project_dir_;                        // (mutex_)
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::string dir_;
    bool enabled_ = false;
    int  port_cfg_ = kDeployDefaultPort;
    std::vector<DeployDesigner> designers_;
    DeployIdentity identity_;
    bool has_identity_ = false;

    std::thread thread_;
    std::atomic<bool> listening_{ false };
    std::atomic<bool> stop_{ false };
    std::atomic<bool> adding_{ false };
    std::atomic<bool> greeting_v1_only_{ false };
    std::atomic<bool> serving_{ false };
    std::atomic<bool> asking_{ false };
    bool        ask_ = true;
    std::string approved_;
    std::string runtime_path_;
    std::atomic<int>  port_{ 0 };
    std::atomic<int>  offer_timeout_s_{ 120 };
    std::atomic<int>  install_timeout_s_{ 300 };     // (the operator may have to answer first)
    std::atomic<int>  first_byte_ms_{ 3000 };

    mutable std::mutex conns_mutex_;
    std::list<std::unique_ptr<Conn>> conns_;         // (conns_mutex_) oldest first
    bool session_ = false;                           // (mutex_) an accepted designer is being served: one at a time
    // (mutex_) files of a transfer that was given up: removed by the UI thread, which may be reading one (received())
    mutable std::vector<std::string> abandoned_;
    std::intptr_t listen_sock_ = -1;

    bool  has_offer_ = false;
    Offer offer_;
    enum class Decision { None, Accept, Reject } decision_ = Decision::None;
    std::string accept_error_;

    bool     has_received_ = false, finished_ = false;
    Received received_;
    std::string finish_error_;
};

DeployService& deploy_service();

} // namespace hml
