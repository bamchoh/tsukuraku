// HML Designer host, internal header: what the files of the host share.
//   - the includes of the platform and the libraries
//   - the helpers (strings / paths, processes, dialogs, the window), each defined in the file named
//   - Host: the state of the running designer and the native services behind window.hml_*(...)
//
// The files:
//   main.cpp           start-up: the command line (--deploy, --send-key ...), finding the page, the window
//   bindings.cpp       the JS bridge: window.hml_*(...) bound to the services (Host::bind_all)
//   project.cpp        settings, reading / writing the project files, fonts, icons, the skill
//   run.cpp            processes: run_capture, hml_runtime for "Run", previews, capabilities
//   deploy_ssh.cpp     deploy over SSH: check, send, keys, serial ports of the target
//   deploy_direct.cpp  deploy without SSH (to the runtime itself): identity, known devices, send
//   compare.cpp        the comparison before a deploy, the deploy record
//   window.cpp         file dialogs, the close button, showing the window
//   save.cpp           writing files so that a stop in the middle leaves them whole; a Save as a set of files
//   util.cpp           strings / paths, text files, base64
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>
#include "webview/webview.h"
#include "json_safe.hpp"           // parse_json_text: project files are not nested without end
#include "project_archive.hpp"     // the project file format and what a project is made of (shared with the runtime)

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <gtk/gtk.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

#include "deploy_link.hpp"

namespace designer_host {

using json = nlohmann::json;
namespace fs = std::filesystem;
using hml::project_files;

// ---------------------------------------------------------------- strings / paths (util.cpp)
#ifdef _WIN32
std::wstring widen(const std::string& s);
std::string narrow(const std::wstring& w);
#endif
fs::path upath(const std::string& utf8);
std::string ustr(const fs::path& p);
std::string read_text(const fs::path& p, bool* ok);
std::string key_hash(const std::string& key);
// ---------------------------------------------------------------- writing files (save.cpp)
// One file, replaced in one step: a stop in the middle (a kill, the power) leaves the file as it was or as it was meant.
bool write_text(const fs::path& p, const std::string& text);
// `text` in the form of the file it replaces (`old`): its UTF-8 mark at the start, its CR LF line ends.
std::string keep_form(const std::string& old, std::string text);
// The files of one Save ({ rel, text }, inside `dir`) as a set: "" or the message. A file whose content is the same is
// not touched. stop_after (tests): stop as a kill would - 1 after the new files are written beside the old ones, 2 after
// the note that they are complete, 3 after the first file took its place.
// half: a Save of several files that is not complete - some files took their place, the note stays (the next Save,
// or opening the project, completes it).
std::string save_files(const fs::path& dir, const std::vector<std::pair<std::string, std::string>>& files, int* written = nullptr, int stop_after = 0, bool* half = nullptr);
std::string too_long(const fs::path& p);
// the name of a copy of unsaved work in <settings>/recovery: 16 hex characters, ".json" or ".later.json"
bool copy_id_ok(const std::string& id);
// What a stopped Save left in a project's folder: "" (nothing), "completed" (everything was written: each file took its
// place now), "discarded" (not everything was written: the files are as before that Save), "failed" (cannot be
// completed now). complete = false: dropped in any case (a project file is unpacked over the folder).
std::string finish_interrupted_save(const fs::path& dir, bool complete = true);
// `packed` (written next to it) takes the place of `archive`, flushed to the disk first
bool replace_flushed(const fs::path& packed, const fs::path& archive);
fs::path exe_dir();
fs::path config_dir();
std::string base64(const std::string& in);
std::string trimmed(std::string s);
bool safe_token(const std::string& s, const char* extra);
bool remote_dir_ok(const std::string& dir);
struct RuntimeSwap { std::string functions, before, after; };      // (functions ends with "; ")
RuntimeSwap runtime_swap_commands();
// A project that is opened, files that are saved: every name is a file inside the project's folder. "" or the message.
std::string screens_outside(const json& project);
std::string files_outside(const json& files);
// keys/ next to the program (old; where versions up to 0.3.1 kept the identity): nothing of it is used. A list of
// devices there is removed; for a designer.crt / .key there that is not the user's own (mine), what to tell the user.
std::string keys_beside_program(const fs::path& old, const fs::path& mine);
std::string file_url(const fs::path& p);
bool same_page(const std::string& url, const std::string& page);
#ifdef _WIN32
std::wstring quote_arg(const std::string& a);
#endif

// ---------------------------------------------------------------- processes (run.cpp)
struct ProcResult {
    int code = -1;
    bool timed_out = false;
    std::string output, error;
};

ProcResult run_capture(const fs::path& exe, const std::vector<std::string>& args,
                       const std::vector<std::pair<std::string, std::string>>& env, const fs::path& cwd, int timeout_ms);

// ---------------------------------------------------------------- the runtime started by "Run"
// One run of hml_runtime. Its output (stdout + stderr) comes through a pipe - so there is no
// console window next to the HMI window - and is kept here for the log panel of the page. The
// reader thread holds a reference of its own; another Run makes another object.
struct RunSession {
    static constexpr size_t MAX_TEXT = 1024 * 1024;
    std::mutex m;
    std::string text;            // the output; the front is cut off when it grows over MAX_TEXT
    size_t base = 0;             // where text[0] is in the whole output
    bool running = false;
    int code = 0;
#ifdef _WIN32
    HANDLE proc = nullptr;       // valid while running
    DWORD pid = 0;
#else
    pid_t pid = 0;
#endif

    void append(const char* p, size_t n)
    {
        std::lock_guard<std::mutex> lk(m);
        text.append(p, n);
        if(text.size() <= MAX_TEXT) return;
        size_t cut = text.find('\n', text.size() - MAX_TEXT / 2);          // whole lines only
        cut = cut == std::string::npos ? text.size() - MAX_TEXT / 2 : cut + 1;
        text.erase(0, cut);
        base += cut;
    }
    bool is_running() { std::lock_guard<std::mutex> lk(m); return running; }
};

std::shared_ptr<RunSession> start_run(const fs::path& exe, const std::vector<std::string>& args, const fs::path& cwd, std::string* err);
void stop_run(const std::shared_ptr<RunSession>& run);
#ifndef _WIN32
bool launch_detached(const fs::path& exe, const std::vector<std::string>& args, const fs::path& cwd, std::string* err);
#endif

// ---------------------------------------------------------------- project helpers (project.cpp)
std::string target_name(const fs::path& archive);
std::vector<std::string> foreign_entries(const fs::path& dir);

// ---------------------------------------------------------------- deploy helpers (deploy_ssh.cpp)
fs::path ssh_tool(const char* name);

// ---------------------------------------------------------------- file dialogs (window.cpp)
std::string open_file_dialog(void* parent, const std::string& title, const std::string& desc, const std::string& pattern, const std::string& initial_dir);
std::string save_file_dialog(void* parent, const std::string& title, const std::string& default_name, const std::string& initial_dir);

// ---------------------------------------------------------------- the close button, the window (window.cpp)
#ifdef _WIN32
extern WNDPROC          g_prev_proc;
extern webview::webview* g_close_w;
extern bool             g_close_allowed;
extern bool             g_close_waiting;
extern bool             g_close_japanese;       // the language of the question "the designer does not answer"
// while the web view is made: after 30 s without it, a box says so and asks whether to go on waiting
void start_watchdog(bool japanese);
void stop_watchdog();
constexpr UINT_PTR kCloseTimer = 0x484D;

LRESULT CALLBACK close_guard_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
LRESULT CALLBACK offscreen_window(int code, WPARAM wp, LPARAM lp);
void show_maximized(HWND hwnd);
#endif
// The window shows the designer's page and nothing else: see window.cpp
void lock_page(webview::webview& w, const std::string& page);
std::string current_page(webview::webview& w);

// Are the host's own boxes shown in Japanese? The language chosen in the designer, else the one of the system.
bool ui_japanese(const json& settings);
// "The window cannot be shown": said in a box (Windows) and on stderr. -> the exit code (1)
int no_web_view(bool japanese, const std::string& reason);

// ---------------------------------------------------------------- the host
struct Host {
    webview::webview* w = nullptr;
    fs::path exe, renderer, runtime, settings_path;
    std::string page;                  // the address of the designer's page (renderer/index.html): the only document that may use the bridge
    fs::path fonts;                    // fonts shipped with the designer (<exe dir>/fonts), or empty
    fs::path icons;                    // preset icons shipped with the designer (<exe dir>/icons), or empty
    std::vector<fs::path> font_dirs_europe;   // where NotoSans-subset.ttf may be
    fs::path skill;                    // the AI skill shipped with the designer (<exe dir>/skills/hml-screens), or empty
    std::string argv_project;
    json settings = json::object();
    int preview_seq = 0;
    // (deploy without SSH) the folder given with --data-dir: see keys_dir()
    fs::path data_dir_arg;
    std::string keys_note;             // keys next to the program that are not used (set by keys_dir(); "" = none)
    // "Run": one runtime at a time (two of the same project would fight over its ports and its
    // log files), so the one started before is stopped first.
    std::shared_ptr<RunSession> session;
    int run_id = 0;

    static json err(const std::string& msg) { return json{ { "ok", false }, { "error", msg } }; }

    // ---- project.cpp
    void load_settings();
    void save_settings();
    void find_runtime();
    json info();
    json target_runtimes();
    json read_project(const std::string& path, bool working_copy = false);
    json project_stamp(const std::string& dir, const json& files);
    json open_folder(const std::string& path);
    json add_font(const std::string& project_dir, const std::string& which = "ja");
    json add_icons(const std::string& project_dir);
    json install_skill();
    json write_files(const std::string& dir, const json& files);
    json pick_image(const std::string& dir);
    json local_settings(const std::string& project, const json* set);
    json archive_dir(const std::string& archive, bool clean);
    json pack_project(const std::string& dir, const std::string& archive);
    json copy_project_files(const std::string& from, const std::string& to);
    // unsaved work kept aside (one file per project in <settings>/recovery), and who has a project open
    json recovery(const std::string& op, const std::string& key, const std::string& text);
    json project_lock(const std::string& key);
    // (the copy this designer works with is "claimed" for as long as it runs: another designer does not offer it)
    void claim_copy(const std::string& hash);
    bool copy_claimed(const std::string& hash);
#ifdef _WIN32
    HANDLE lock_handle = nullptr, copy_handle = nullptr;
#else
    int lock_fd = -1, copy_fd = -1;
#endif
    std::string copy_hash;
    std::string lock_key;
    bool lock_other = false;

    // ---- run.cpp
    json launch(const std::string& project);
    json run_log(size_t from);
    json run_stop();
    void preview_async(const std::string& id, const std::string& project, const std::string& screen, const std::vector<std::string>& sets);
    json capabilities(const std::string& project);
    // The usability check of the saved project (hml_runtime --check --usability --json; #368): its "usability" object.
    // A run that a newer one overtook answers { "stale": true } (only the newest is drawn).
    json usability(const std::string& project, unsigned gen);
    std::atomic<unsigned> usability_gen{ 0 };

    // ---- deploy_ssh.cpp
    // Where a deploy goes, from the options of the Deploy dialog (validated: every part that
    // reaches the remote shell is a safe token).
    struct Target {
        std::string host, user, key, remote, pname, error;
        int port = 22;
        fs::path proj, dir;
        std::string dest() const { return user + "@" + host; }
        std::string pdir() const { return "projects/" + pname; }
        // does this hml_runtime command line run the project deployed here?
        bool runs_here(const std::string& cmdline) const
        {
            std::string path = (remote == "." ? "" : remote) + "/" + pdir() + "/project.json";
            if(path[0] != '/') path = "/" + path;              // relative to the home folder
            return cmdline.find(path) != std::string::npos;
        }
        std::vector<std::string> ssh_options() const
        {
            std::vector<std::string> a{ "-o", "BatchMode=yes", "-o", "ConnectTimeout=10", "-o", "StrictHostKeyChecking=accept-new" };
            if(!key.empty()) { a.push_back("-i"); a.push_back(key); a.push_back("-o"); a.push_back("IdentitiesOnly=yes"); }
            return a;
        }
    };
    static std::string opt_str(const json& o, const char* k, const char* def = "");
    static Target target_of(const json& o);
    static std::string ssh_failure(const ProcResult& pr, const std::string& what, const std::string& host, bool with_output = true);
    json check(const json& o);
    json key_info(const json& o);
    json key_send(const json& o);
    static json parse_ports(const std::string& text);
    json serial_ports(const json& o);
    json deploy(const json& o);

    // ---- deploy_direct.cpp
    fs::path keys_dir();
    static std::string pc_name();
    json known_devices();
    struct Direct { std::string host; int port = hml::kDeployDefaultPort; std::string key, error; };
    static Direct direct_of(const json& o);
    json direct_info(const json& o);
    json direct_deploy(const json& o);

    // ---- compare.cpp
    json render_version(const fs::path& proj, const fs::path& out_dir, const std::string& tag);
    json compare_render(const json& o);
    std::string fetch_from_device(const json& o, const fs::path& tmp, const fs::path& dir);
    json save_record(const std::string& name, const std::string& text);

    // ---- window.cpp
    void* window();
    bool page_is_ours();

    // ---- bindings.cpp
    void check_async(const std::string& id, const json& opts);
    void compare_async(const std::string& id, const json& opts);
    void capabilities_async(const std::string& id, const std::string& project);
    void usability_async(const std::string& id, const std::string& project);
    void direct_async(const std::string& id, const json& opts, bool info_only);
    void deploy_async(const std::string& id, const json& opts);
    void bind_all();
};

} // namespace designer_host
