#include "device_state.hpp"
#include "os/fs.hpp"
#include "util.hpp"
#include "mbedtls/sha256.h"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

namespace hml {

namespace fs = std::filesystem;

std::string device_file_key(const std::string& path);

namespace {

constexpr size_t kMaxStateBytes = 1024 * 1024;
constexpr size_t kMaxLocalFiles = 64;            // project.local.json files remembered (the oldest goes)
const char* kLocalSettings = "local_settings.json";

std::string& state_dir() { static std::string d; return d; }
std::mutex& state_mutex() { static std::mutex m; return m; }

std::string hex_sha256(const std::string& s)
{
    unsigned char h[32];
    mbedtls_sha256(reinterpret_cast<const unsigned char*>(s.data()), s.size(), h, 0);
    static const char* hex = "0123456789abcdef";
    std::string out;
    for(unsigned char b : h) { out += hex[b >> 4]; out += hex[b & 15]; }
    return out;
}

bool read_bytes(const std::string& path, std::string& out)
{
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if(!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

std::string file_key(const std::string& path) { return device_file_key(path); }

} // namespace

std::string device_file_key(const std::string& path)
{
    std::error_code ec;
    fs::path p = fs::weakly_canonical(fs::absolute(fs::u8path(path), ec), ec);
    std::string s = ec ? fs::u8path(path).generic_u8string() : p.generic_u8string();
    if(os::paths_ignore_case)
        for(char& c : s) if(c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

namespace {

// "remote" of a project.local.json text, as one line ("" = none); *others: the names of its other parts.
std::string remote_part(const std::string& text, std::string* others = nullptr)
{
    const json j = parse_json_bounded(text, 16u * 1024 * 1024, true);
    if(!j.is_object()) return "";
    if(others)
        for(auto it = j.begin(); it != j.end(); ++it) if(it.key() != "remote") *others += (others->empty() ? "" : ", ") + it.key();
    const json* r = jget(j, "remote");
    return r ? json_text(*r) : std::string();
}

// What is kept of a file: the hash of its "remote" part as this device wrote it ("" = none kept).
std::string kept_remote(const json& state, const std::string& key)
{
    const json* files = jget(state, "files");
    const json* rec = files ? jget(*files, key.c_str()) : nullptr;
    return rec && rec->is_object() ? jstr(*rec, "remote", "") : std::string();
}

} // namespace

void device_state_set_dir(const std::string& dir)
{
    std::lock_guard<std::mutex> lock(state_mutex());
    state_dir() = dir;
}

const std::string& device_state_dir() { return state_dir(); }

json device_state_read(const std::string& name)
{
    if(state_dir().empty()) return json::object();
    std::string text;
    if(!read_bytes((fs::u8path(state_dir()) / name).u8string(), text)) return json::object();
    json j = parse_json_bounded(text, kMaxStateBytes, false);
    return j.is_object() ? j : json::object();
}

bool device_state_write(const std::string& name, const json& j)
{
    if(state_dir().empty()) return false;
    std::string err;
    const std::string path = (fs::u8path(state_dir()) / name).u8string();
    if(write_file_atomic(path, json_text(j, 1) + "\n", &err, true)) return true;
    HML_WARN("%s is not kept: %s", name.c_str(), err.c_str());
    return false;
}

bool local_remote_trusted(const std::string& path)
{
    std::string text;
    if(state_dir().empty() || !read_bytes(path, text)) return false;
    const std::string remote = remote_part(text);
    return !remote.empty() && kept_remote(device_state_read(kLocalSettings), file_key(path)) == hex_sha256(remote);
}

LocalFile local_file_info(const std::string& path)
{
    LocalFile f;
    std::string text;
    if(!read_bytes(path, text)) return f;
    f.present = true;
    const json j = parse_json_bounded(text, 16u * 1024 * 1024, true);
    if(j.is_object())
        for(auto it = j.begin(); it != j.end(); ++it) f.parts += (f.parts.empty() ? "" : ", ") + it.key();
    const json* r = jget(j, "remote");
    f.remote = r != nullptr;
    f.remote_open = r && r->is_object() && jbool(*r, "enabled", true) && !jstr(*r, "password", "").empty();
    f.remote_used = f.remote && local_remote_trusted(path);
    return f;
}

std::string LocalFile::note() const
{
    if(!remote || remote_used) return "";
    return std::string("project.local.json in the folder has ") + (remote_open ? "remote viewing (VNC) allowed, with a password" : "settings of remote viewing (VNC)") +
           " that this device did not set (the file came with the folder, or was edited by hand): not used until it is set at System > Remote. "
           "The rest of the file is used; it sets: " + parts + ".";
}

void local_settings_writing(const std::string& path, const std::string& data)
{
    if(state_dir().empty()) return;
    std::string old;
    const bool had = read_bytes(path, old);
    const std::string key = file_key(path);
    json state = device_state_read(kLocalSettings);
    const std::string kept = kept_remote(state, key);
    const std::string remote_new = remote_part(data), remote_old = had ? remote_part(old) : std::string();
    // the file as it is now: when its "remote" is not this device's and this write leaves that part as it is (another
    // page was applied: the sound, a user), it stays not this device's - only setting it at System > Remote adopts it
    const bool old_own = !remote_old.empty() && kept == hex_sha256(remote_old);
    if(!remote_new.empty() && remote_new == remote_old && !old_own) return;
    const std::string want = remote_new.empty() ? std::string() : hex_sha256(remote_new);
    if(want == kept) return;                                     // (nothing new to keep: no write for every setting)
    if(!state.contains("files") || !state["files"].is_object()) state["files"] = json::object();
    json& files = state["files"];
    if(want.empty()) files.erase(key);
    else files[key] = { { "remote", want }, { "at", static_cast<int64_t>(std::time(nullptr)) } };
    while(files.size() > kMaxLocalFiles) {
        auto oldest = files.begin();
        for(auto it = files.begin(); it != files.end(); ++it) if(jnum(it.value(), "at", 0) < jnum(oldest.value(), "at", 0)) oldest = it;
        files.erase(oldest);
    }
    device_state_write(kLocalSettings, state);
}

void local_settings_adopt(const std::string& path, bool deployed)
{
    std::error_code ec;
    if(state_dir().empty() || !fs::is_directory(fs::u8path(state_dir()), ec)) return;      // (a new device: nothing to keep)
    if(fs::exists(fs::u8path(state_dir()) / kLocalSettings, ec)) return;                   // (done before)
    json state = { { "files", json::object() } };
    std::string text;
    if(deployed && read_bytes(path, text))
        if(const std::string remote = remote_part(text); !remote.empty()) {
            state["files"][file_key(path)] = { { "remote", hex_sha256(remote) }, { "at", static_cast<int64_t>(std::time(nullptr)) } };
            HML_INFO("%s: the remote viewing settings made on this device before are kept", path.c_str());
        }
    device_state_write(kLocalSettings, state);
}

} // namespace hml
