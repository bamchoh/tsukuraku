// HML Designer host: deploy over SSH. Packing the project (tar), looking at the target (check),
// sending and installing (deploy), the key for the login (key_info / key_send: offered to the
// target's key management), and the serial ports of this PC and of the target.
#include "host.hpp"
#include "jsonutil.hpp"

namespace designer_host {

namespace {

// ---------------------------------------------------------------- deploy helpers
// Minimal tar (ustar) writer: the project folder is packed here, so that deploying needs
// nothing but ssh / scp on this machine and tar on the target.
struct TarWriter {
    std::ofstream f;
    int files = 0;
    uintmax_t bytes = 0;
    std::vector<std::string> skipped;

    explicit TarWriter(const fs::path& p) : f(p, std::ios::binary | std::ios::trunc) {}

    static void octal(char* dst, size_t len, uintmax_t v) { std::snprintf(dst, len, "%0*llo", static_cast<int>(len - 1), static_cast<unsigned long long>(v)); }

    // name: path inside the archive, '/' separated
    bool add_file(const fs::path& src, const std::string& name)
    {
        std::string base = name, prefix;
        if(base.size() > 100) {                              // split at a '/' into prefix (<=155) + name (<=100)
            size_t cut = std::string::npos;
            for(size_t i = 0; i < name.size(); i++) if(name[i] == '/' && i <= 155 && name.size() - i - 1 <= 100) cut = i;
            if(cut == std::string::npos) { skipped.push_back(name); return true; }
            prefix = name.substr(0, cut);
            base = name.substr(cut + 1);
        }
        std::ifstream in(src, std::ios::binary);
        if(!in) return false;
        std::error_code ec;
        uintmax_t size = fs::file_size(src, ec);
        if(ec) return false;
        char h[512] = {};
        std::memcpy(h, base.data(), base.size());
        octal(h + 100, 8, 0644);
        octal(h + 108, 8, 0);
        octal(h + 116, 8, 0);
        octal(h + 124, 12, size);
        octal(h + 136, 12, static_cast<uintmax_t>(std::time(nullptr)));
        std::memset(h + 148, ' ', 8);
        h[156] = '0';
        std::memcpy(h + 257, "ustar", 6);
        h[263] = '0'; h[264] = '0';
        std::memcpy(h + 345, prefix.data(), prefix.size());
        unsigned sum = 0;
        for(unsigned char c : h) sum += c;
        std::snprintf(h + 148, 8, "%06o", sum);
        h[155] = ' ';
        f.write(h, sizeof(h));
        char buf[65536];
        uintmax_t left = size;
        while(left > 0) {
            in.read(buf, static_cast<std::streamsize>(std::min<uintmax_t>(left, sizeof(buf))));
            std::streamsize n = in.gcount();
            if(n <= 0) return false;                         // the file shrank while it was read
            f.write(buf, n);
            left -= static_cast<uintmax_t>(n);
        }
        static const char zero[512] = {};
        if(size % 512) f.write(zero, static_cast<std::streamsize>(512 - size % 512));
        files++;
        bytes += size;
        return f.good();
    }

    bool finish()
    {
        static const char zero[1024] = {};
        f.write(zero, sizeof(zero));
        f.close();
        return !f.fail();
    }
};

// The checksum of POSIX cksum(1): what the target computes for its files with a tool that is
// always there. Returns "<crc> <size>", the first two columns of cksum's output.
std::string posix_cksum(const fs::path& p, bool* ok)
{
    static uint32_t tab[256];
    static bool init = false;
    if(!init) {
        for(uint32_t i = 0; i < 256; i++) {
            uint32_t c = i << 24;
            for(int k = 0; k < 8; k++) c = (c & 0x80000000u) ? (c << 1) ^ 0x04C11DB7u : c << 1;
            tab[i] = c;
        }
        init = true;
    }
    std::ifstream f(p, std::ios::binary);
    if(ok) *ok = static_cast<bool>(f);
    uint32_t crc = 0;
    uintmax_t size = 0;
    char buf[65536];
    while(f) {
        f.read(buf, sizeof(buf));
        std::streamsize n = f.gcount();
        for(std::streamsize i = 0; i < n; i++) crc = (crc << 8) ^ tab[((crc >> 24) ^ static_cast<unsigned char>(buf[i])) & 0xFF];
        size += static_cast<uintmax_t>(n);
    }
    for(uintmax_t n = size; n != 0; n >>= 8) crc = (crc << 8) ^ tab[((crc >> 24) ^ (n & 0xFF)) & 0xFF];
    return std::to_string(~crc) + " " + std::to_string(size);
}

// How project.local.json names a driver: its "name", else its "type"; "#2", "#3" for repeats
// (the same rule as driver_keys() in the runtime).
std::vector<std::string> driver_keys(const json& drivers)
{
    std::vector<std::string> keys;
    if(!drivers.is_array()) return keys;
    std::vector<std::pair<std::string, int>> seen;
    for(const json& cfg : drivers) {
        std::string key = "driver";
        if(cfg.is_object() && cfg.contains("name") && cfg["name"].is_string()) key = cfg["name"].get<std::string>();
        else if(cfg.is_object() && cfg.contains("type") && cfg["type"].is_string()) key = cfg["type"].get<std::string>();
        int n = 0;
        for(auto& s : seen) if(s.first == key) n = ++s.second;
        if(n == 0) { seen.emplace_back(key, 1); n = 1; }
        if(n > 1) key += "#" + std::to_string(n);
        keys.push_back(key);
    }
    return keys;
}

// Offer a public key to a target in key management mode (the runtime's KeyService: "HML-KEY 1",
// the key line; answers PENDING <fingerprint>, then ACCEPTED / REJECTED / TIMEOUT, or at once
// ALREADY / ERROR). Blocks until the operator has decided on the target's screen.
// Returns the last answer line; "" with *error set when there was no conversation.
std::string offer_key(const std::string& host, int port, const std::string& key_line, const std::string& fingerprint,
                      int wait_ms, std::string* error)
{
#ifdef _WIN32
    using sock_t = SOCKET;
#else
    using sock_t = int;
#endif
    // (the connect with a time limit the deploy uses - src/deploy_link.cpp)
    std::string why;
    const std::intptr_t sock = hml::tcp_connect_within(host, port, 5000, nullptr, &why);
    if(sock == -1) {
        *error = why.rfind("cannot connect", 0) == 0 ? "nothing answers on " + host + " port " + std::to_string(port) +
                                                         ": turn on Key management on the target's screen (System > Keys) and try again"
                                                     : why;
        return {};
    }
    const sock_t s = static_cast<sock_t>(sock);
    auto sclose = [](sock_t x) { hml::tcp_close(static_cast<std::intptr_t>(x)); };
    std::string out = "HML-KEY 1\n" + key_line + "\n";
    send(s, out.data(), static_cast<int>(out.size()), 0);

    std::string buf, last;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(wait_ms);
    bool pending = false;
    for(;;) {
        size_t nl = buf.find('\n');
        if(nl != std::string::npos) {
            last = trimmed(buf.substr(0, nl));
            buf.erase(0, nl + 1);
            if(last.rfind("PENDING ", 0) == 0) {
                // the target must be talking about the key we sent
                if(last.substr(8) != fingerprint) { last = "ERROR the target answered with another fingerprint: " + last.substr(8); break; }
                pending = true;
                continue;
            }
            break;
        }
        if(std::chrono::steady_clock::now() > deadline) { last = pending ? "TIMEOUT" : ""; if(!pending) *error = "the target did not answer"; break; }
        fd_set rd;
        FD_ZERO(&rd); FD_SET(s, &rd);
        timeval t2{ 0, 200000 };
        if(select(static_cast<int>(s) + 1, &rd, nullptr, nullptr, &t2) <= 0) continue;
        char b[512];
        int n = static_cast<int>(recv(s, b, sizeof(b), 0));
        if(n <= 0) { last.clear(); *error = pending ? "the target closed the connection (key management was switched off?)" : "the target closed the connection"; break; }
        buf.append(b, static_cast<size_t>(n));
    }
    sclose(s);
    return last;
}

} // namespace

// ssh / scp: on Windows the OpenSSH client that ships with the OS (not whatever PATH has first)
fs::path ssh_tool(const char* name)
{
#ifdef _WIN32
    wchar_t sys[MAX_PATH] = {};
    UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    std::error_code ec;
    fs::path p = fs::path(std::wstring(sys, n)) / "OpenSSH" / (std::string(name) + ".exe");
    if(fs::exists(p, ec)) return p;
    return std::string(name) + ".exe";
#else
    return name;
#endif
}

std::string Host::opt_str(const json& o, const char* k, const char* def)
{
    auto it = o.find(k);
    return trimmed(it != o.end() && it->is_string() ? it->get<std::string>() : std::string(def));
}

Host::Target Host::target_of(const json& o)
{
    Target t;
    t.host = opt_str(o, "host"); t.user = opt_str(o, "user"); t.key = opt_str(o, "key"); t.remote = opt_str(o, "remoteDir", "hml");
    if(auto it = o.find("port"); it != o.end()) {
        if(it->is_number()) t.port = it->get<int>();
        else if(it->is_string() && !trimmed(it->get<std::string>()).empty()) t.port = std::atoi(it->get<std::string>().c_str());
    }
    t.proj = upath(opt_str(o, "project"));
    std::error_code ec;
    if(!fs::is_regular_file(t.proj, ec)) { t.error = "project.json not found (save the project first)"; return t; }
    t.dir = t.proj.parent_path();
    t.pname = opt_str(o, "name");
    if(t.pname.empty()) t.pname = ustr(t.dir.filename());
    if(t.remote.rfind("~/", 0) == 0) t.remote = t.remote.substr(2);
    while(t.remote.size() > 1 && t.remote.back() == '/') t.remote.pop_back();
    if(t.remote.empty() || t.remote == "~") t.remote = ".";
    if(!safe_token(t.host, ".-:_")) t.error = "host: enter the target's address or host name";
    else if(!safe_token(t.user, "._-")) t.error = "user: enter the login name on the target";
    else if(t.port < 1 || t.port > 65535) t.error = "port: must be 1..65535";
    else if(!remote_dir_ok(t.remote)) t.error = "remote folder: only letters, digits and . _ - / are allowed, and no '..'";
    else if(!safe_token(t.pname, "._-") || t.pname[0] == '-' || t.pname[0] == '.')
        t.error = "the project folder name '" + t.pname + "' cannot be used on the target (only letters, digits and . _ - are allowed)";
    else if(!t.key.empty() && !fs::is_regular_file(upath(t.key), ec)) t.error = "private key file not found: " + t.key;
    return t;
}

// What ssh / scp said, as a message for the user ("" = it worked).
std::string Host::ssh_failure(const ProcResult& pr, const std::string& what, const std::string& host, bool with_output)
{
    if(!pr.error.empty()) return what + ": " + pr.error + " (is the OpenSSH client installed?)";
    if(pr.timed_out) return what + ": timed out";
    if(pr.code == 0) return {};
    std::string m = what + " failed (exit code " + std::to_string(pr.code) + ")";
    if(pr.output.find("Permission denied") != std::string::npos)
        m += ": the target refused the login. Deploy uses key authentication (no password prompt): choose the private key, or add your public key to ~/.ssh/authorized_keys on the target";
    else if(pr.output.find("REMOTE HOST IDENTIFICATION HAS CHANGED") != std::string::npos)
        m += ": the target's host key changed (reinstalled?). Remove the old entry with: ssh-keygen -R " + host;
    else if(with_output && !trimmed(pr.output).empty()) m += ": " + trimmed(pr.output);
    return m;
}

// Look at the target without changing it (the Deploy dialog shows this before sending):
//   running   command line of hml_runtime there ("" = not running)
//   local     settings in the target's project.local.json: [{ driver, key, target, project, same }]
//             (target = the value in effect there, project = what project.json says)
//   files     { changed, added, extra } against the project folder on this PC
//   exists    false when the project was never deployed there
json Host::check(const json& o)
{
    Target t = target_of(o);
    if(!t.error.empty()) return err(t.error);
    std::vector<std::string> a = t.ssh_options();
    std::string rdir = t.remote + "/" + t.pdir();
    a.insert(a.end(), { "-p", std::to_string(t.port), t.dest(),
        "echo HML_PS; ps -o args= -C hml_runtime | head -n 1; echo HML_END;"
        " echo HML_ACTIVE; cat " + t.remote + "/active_project 2>/dev/null; echo; echo HML_END;"
        // (only if written by the process that runs now: a file left behind by another runtime says nothing)
        " echo HML_RUNPROJ; P=$(pgrep -x hml_runtime | head -n 1); test ${P:-0} -gt 0 && test " + t.remote + "/running_project -nt /proc/$P && cat " + t.remote + "/running_project 2>/dev/null; echo; echo HML_END;"
        " cd " + rdir + " 2>/dev/null || { echo HML_NO_PROJECT; exit 0; };"
        " echo HML_LOCAL; cat project.local.json 2>/dev/null; echo; echo HML_END;"
        " echo HML_SUMS; find . -path ./logs -prune -o -type f ! -name project.local.json -exec cksum {} +; echo HML_END" });
    ProcResult pr = run_capture(ssh_tool("ssh"), a, {}, {}, 30000);
    std::string failure = ssh_failure(pr, "connect", t.host);
    if(!failure.empty()) return err(failure);

    auto section = [&](const std::string& mark) {
        size_t b = pr.output.find(mark + "\n");
        if(b == std::string::npos) return std::string();
        b += mark.size() + 1;
        size_t e = pr.output.find("HML_END", b);
        return pr.output.substr(b, e == std::string::npos ? std::string::npos : e - b);
    };
    json res{ { "ok", true }, { "target", t.dest() + ":" + rdir }, { "running", trimmed(section("HML_PS")) },
              { "exists", pr.output.find("HML_NO_PROJECT") == std::string::npos }, { "local", json::array() },
              { "files", { { "changed", json::array() }, { "added", json::array() }, { "extra", json::array() } } } };
    // the runtime says itself what it loaded (running_project); an older one only has its command line
    const std::string run_proj = trimmed(section("HML_RUNPROJ")), running = res["running"].get<std::string>();
    res["active"] = trimmed(section("HML_ACTIVE"));
    res["runningProject"] = run_proj;
    res["runsThis"] = !running.empty() && (run_proj.empty() ? t.runs_here(running) : run_proj == t.pdir() + "/project.json");

    // ---- local settings against project.json
    bool ok = false;
    json proj = json::parse(read_text(t.proj, &ok), nullptr, false, true);
    json drivers = proj.is_object() && proj.contains("drivers") ? proj["drivers"] : json::array();
    std::vector<std::string> keys = driver_keys(drivers);
    json overlay = hml::parse_json_bounded(section("HML_LOCAL"), 16u * 1024 * 1024, true);     // (the device's answer)
    if(overlay.is_object() && overlay.contains("drivers") && overlay["drivers"].is_object()) {
        for(auto& [dkey, entries] : overlay["drivers"].items()) {
            if(!entries.is_object()) continue;
            const json* cfg = nullptr;
            for(size_t i = 0; i < keys.size(); i++) if(keys[i] == dkey) cfg = &drivers[i];
            for(auto& [k, v] : entries.items()) {
                if(v.is_object() || v.is_array()) continue;
                json pv = cfg && cfg->contains(k) ? (*cfg)[k] : json(nullptr);
                if(k == "enabled" && cfg && pv.is_null()) pv = true;              // the default
                res["local"].push_back({ { "driver", dkey }, { "key", k }, { "target", v }, { "project", pv },
                                         { "same", cfg && pv == v }, { "unknown", cfg == nullptr } });
            }
        }
    }

    // users edited on the target (System > Users) replace the project's list there
    if(overlay.is_object() && overlay.contains("users") && overlay["users"].is_object() && overlay["users"].contains("list") &&
       overlay["users"]["list"].is_array())
        res["localUsers"] = overlay["users"]["list"].size();

    // ---- files
    std::vector<std::pair<std::string, std::string>> remote_sums;   // <path, "crc size">
    std::istringstream lines(section("HML_SUMS"));
    for(std::string line; std::getline(lines, line);) {
        line = trimmed(line);
        size_t s1 = line.find(' '), s2 = s1 == std::string::npos ? s1 : line.find(' ', s1 + 1);
        if(s2 == std::string::npos) continue;
        std::string name = line.substr(s2 + 1);
        if(name.rfind("./", 0) == 0) name = name.substr(2);
        remote_sums.emplace_back(name, line.substr(0, s2));
    }
    for(const auto& [file, rel] : project_files(t.dir)) {
        auto it = std::find_if(remote_sums.begin(), remote_sums.end(), [&](const auto& r) { return r.first == rel; });
        if(it == remote_sums.end()) { res["files"]["added"].push_back(rel); continue; }
        if(it->second != posix_cksum(file, nullptr)) res["files"]["changed"].push_back(rel);
        it->first.clear();                                           // seen
    }
    for(const auto& r : remote_sums) if(!r.first.empty()) res["files"]["extra"].push_back(r.first);
    return res;
}

// The public key that belongs to the Deploy dialog's private key, ready to be registered on
// a target. Without a key (empty field, or the file is not there) a new one is created:
// ~/.ssh/hml_deploy_ed25519, no passphrase. Returns { ok, key, pub, fingerprint, created }.
json Host::key_info(const json& o)
{
    std::string key = opt_str(o, "key");
    std::error_code ec;
    bool created = false;
    if(key.empty()) {
#ifdef _WIN32
        const char* home = std::getenv("USERPROFILE");
#else
        const char* home = std::getenv("HOME");
#endif
        if(!home) return err("cannot find the home folder: choose a private key file");
        key = ustr(upath(home) / ".ssh" / "hml_deploy_ed25519");
    }
    fs::path kp = upath(key), pubp = kp;
    pubp += ".pub";
    if(!fs::exists(kp, ec)) {
        fs::create_directories(kp.parent_path(), ec);
        ProcResult pr = run_capture(ssh_tool("ssh-keygen"), { "-q", "-t", "ed25519", "-N", "", "-C", "hml-designer", "-f", ustr(kp) }, {}, {}, 20000);
        if(!pr.error.empty() || pr.code != 0 || !fs::exists(pubp, ec))
            return err("cannot create a key with ssh-keygen: " + (pr.error.empty() ? trimmed(pr.output) : pr.error));
        created = true;
    }
    std::string pub;
    bool ok = false;
    if(fs::exists(pubp, ec)) pub = trimmed(read_text(pubp, &ok));
    if(pub.empty()) {                                    // no .pub next to it: derive it (fails for a key with a passphrase)
        ProcResult pr = run_capture(ssh_tool("ssh-keygen"), { "-y", "-f", ustr(kp) }, {}, {}, 10000);
        if(pr.code != 0 || pr.timed_out) return err("cannot read the public key of " + key + " (put its .pub file next to it)");
        pub = trimmed(pr.output);
    }
    if(pub.find('\n') != std::string::npos) pub = trimmed(pub.substr(0, pub.find('\n')));
    // the fingerprint as ssh-keygen prints it: "256 SHA256:... comment (ED25519)"
    fs::path tmp = fs::temp_directory_path(ec) / ("hml_key_" + std::to_string(static_cast<long long>(std::time(nullptr))) + ".pub");
    write_text(tmp, pub + "\n");
    ProcResult fp = run_capture(ssh_tool("ssh-keygen"), { "-l", "-f", ustr(tmp) }, {}, {}, 10000);
    fs::remove(tmp, ec);
    std::string fingerprint;
    size_t at = fp.output.find("SHA256:");
    if(fp.code == 0 && at != std::string::npos) fingerprint = fp.output.substr(at, fp.output.find(' ', at) - at);
    if(fingerprint.empty()) return err("'" + ustr(pubp) + "' is not a public key ssh-keygen understands");
    return json{ { "ok", true }, { "key", ustr(kp) }, { "pub", pub }, { "fingerprint", fingerprint }, { "created", created } };
}

// Offer the key to the target and wait for the operator there. Options: host, keyPort, pub,
// fingerprint (from key_info). Returns { ok, result: accepted | already | rejected | timeout, error? }.
json Host::key_send(const json& o)
{
    std::string hostn = opt_str(o, "host"), pub = opt_str(o, "pub"), fingerprint = opt_str(o, "fingerprint");
    int port = 4855;
    if(auto it = o.find("keyPort"); it != o.end() && it->is_number()) port = it->get<int>();
    if(!safe_token(hostn, ".-:_")) return err("host: enter the target's address or host name");
    if(pub.empty() || fingerprint.empty()) return err("no key to send");
    std::string e;
    std::string answer = offer_key(hostn, port, pub, fingerprint, 150000, &e);
    if(answer.empty()) return err(e.empty() ? "no answer from the target" : e);
    if(answer == "ACCEPTED") return json{ { "ok", true }, { "result", "accepted" } };
    if(answer.rfind("ALREADY", 0) == 0) return json{ { "ok", true }, { "result", "already" } };
    if(answer == "REJECTED") return json{ { "ok", false }, { "result", "rejected" }, { "error", "the key was rejected on the target" } };
    if(answer == "TIMEOUT") return json{ { "ok", false }, { "result", "timeout" }, { "error", "nobody answered on the target's screen in time" } };
    return err(answer.rfind("ERROR ", 0) == 0 ? "the target refused the key: " + answer.substr(6) : "unexpected answer: " + answer);
}

// "<device> TAB <stable name> TAB <description>" lines (hml_runtime --list-serial-ports), or
// bare device names (the fallback listing), as [{ device, stable, description }]
json Host::parse_ports(const std::string& text)
{
    json out = json::array();
    std::istringstream lines(text);
    for(std::string line; std::getline(lines, line);) {
        while(!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if(line.empty()) continue;
        std::vector<std::string> cols;
        size_t from = 0;
        for(size_t tab; (tab = line.find('\t', from)) != std::string::npos; from = tab + 1) cols.push_back(line.substr(from, tab - from));
        cols.push_back(line.substr(from));
        cols.resize(3);
        if(cols[0].empty() || cols[0].find(' ') != std::string::npos) continue;     // not a device name: some message
        out.push_back({ { "device", cols[0] }, { "stable", cols[1] }, { "description", cols[2] } });
    }
    return out;
}

// The serial ports of this PC and, with connection settings (the Deploy dialog's), of the
// target: what can be written into "device" of a serial driver on either machine.
// Returns { ok, local: [...], target: [...] | null, targetName, targetError }.
json Host::serial_ports(const json& o)
{
    json res{ { "ok", true }, { "local", json::array() }, { "target", nullptr }, { "targetName", "" }, { "targetError", "" } };
    if(!runtime.empty()) {
        ProcResult pr = run_capture(runtime, { "--list-serial-ports" }, {}, {}, 10000);
        if(pr.error.empty() && pr.code == 0) res["local"] = parse_ports(pr.output);
    }
    if(opt_str(o, "host").empty() || opt_str(o, "user").empty()) return res;
    Target t = target_of(o);
    if(!t.error.empty()) { res["targetError"] = t.error; return res; }
    res["targetName"] = t.dest();
    std::vector<std::string> a = t.ssh_options();
    // the runtime knows best (descriptions, stable names); a target with an older runtime
    // still has the device files
    a.insert(a.end(), { "-p", std::to_string(t.port), t.dest(),
        t.remote + "/hml_runtime --list-serial-ports 2>/dev/null || ls -1 /dev/serial/by-id/* /dev/ttyUSB* /dev/ttyACM* /dev/ttyAMA* 2>/dev/null; true" });
    ProcResult pr = run_capture(ssh_tool("ssh"), a, {}, {}, 25000);
    std::string failure = ssh_failure(pr, "connect", t.host);
    if(!failure.empty()) { res["targetError"] = failure; return res; }
    res["target"] = parse_ports(pr.output);
    return res;
}

// Deploy a project folder (and optionally a runtime binary) to a target over SSH and restart
// the runtime there. Options: project, host, user, port, key, remoteDir, runtime, restart.
// Layout on the target: <remoteDir>/hml_runtime, <remoteDir>/projects/<project folder>/.
// Blocking (call it from a worker thread). Returns { ok, log, error? }.
json Host::deploy(const json& o)
{
    auto S = [&](const char* k, const char* def = "") { return opt_str(o, k, def); };
    std::string log;
    auto fail = [&](const std::string& m) { json r = err(m); r["log"] = log; return r; };
    auto step = [&](const std::string& m) { log += "> " + m + "\n"; };

    Target t = target_of(o);
    if(!t.error.empty()) return fail(t.error);
    const std::string& hostn = t.host;
    const std::string& remote = t.remote;
    const std::string& pname = t.pname;
    const fs::path& dir = t.dir;
    int port = t.port;
    std::string rt = S("runtime");
    bool restart = !(o.contains("restart") && o["restart"].is_boolean() && !o["restart"].get<bool>());
    bool clear_local = o.contains("clearLocal") && o["clearLocal"].is_boolean() && o["clearLocal"].get<bool>();
    // make this the project the target runs (active_project next to the runtime), unless told not to
    bool activate = !(o.contains("activate") && o["activate"].is_boolean() && !o["activate"].get<bool>());
    std::error_code ec;
    (void)pname;
    fs::path rtp;
    if(!rt.empty()) {
        rtp = upath(rt);
        std::ifstream f(rtp, std::ios::binary);
        char magic[4] = {};
        f.read(magic, 4);
        if(!f || std::memcmp(magic, "\x7f" "ELF", 4) != 0) return fail("runtime: '" + rt + "' is not a Linux executable (pick the hml_runtime built for the target)");
    }

    // ---- pack the project (not the logs recorded here, not this PC's local overrides)
    fs::path tar = fs::temp_directory_path(ec) / ("hml_deploy_" + std::to_string(static_cast<long long>(std::time(nullptr))) + ".tar");
    struct Cleanup { fs::path p; ~Cleanup() { std::error_code e; fs::remove(p, e); } } cleanup{ tar };
    {
        TarWriter tw(tar);
        if(!tw.f) return fail("cannot create " + ustr(tar));
        for(const auto& [file, rel] : project_files(dir))
            if(!tw.add_file(file, rel)) return fail("cannot read " + ustr(file));
        if(!tw.finish()) return fail("cannot write " + ustr(tar));
        step("packed " + std::to_string(tw.files) + " files (" + std::to_string((tw.bytes + 1023) / 1024) + " KB) from " + ustr(dir));
        for(const auto& n : tw.skipped) step("skipped (path too long): " + n);
    }

    // ---- ssh / scp
    std::string dest = t.dest();
    std::vector<std::string> common = t.ssh_options();
    std::string failure;
    auto run = [&](const fs::path& tool, std::vector<std::string> args, const fs::path& cwd, int timeout_ms, const std::string& what) {
        ProcResult pr = run_capture(tool, args, {}, cwd, timeout_ms);
        std::string out = trimmed(pr.output);
        if(!out.empty()) log += out + "\n";
        failure = ssh_failure(pr, what, hostn, false);     // (the output is already in the log)
        return failure.empty() ? out : std::string();
    };
    auto ssh = [&](const std::string& cmd, int timeout_ms, const std::string& what) {
        std::vector<std::string> a = common;
        a.insert(a.end(), { "-p", std::to_string(port), dest, cmd });
        return run(ssh_tool("ssh"), a, {}, timeout_ms, what);
    };
    // scp runs in the file's folder and gets "./name": a Windows path ("C:\...") would be
    // taken for a remote host by some scp builds.
    auto scp = [&](const fs::path& file, const std::string& remote_path, const std::string& what) {
        std::vector<std::string> a = common;
        a.insert(a.end(), { "-P", std::to_string(port), "-q", "./" + ustr(file.filename()), dest + ":" + remote_path });
        run(ssh_tool("scp"), a, file.parent_path(), 180000, what);
    };

    std::string pdir = t.pdir();
    step("connecting to " + dest + (port != 22 ? " port " + std::to_string(port) : ""));
    ssh("mkdir -p " + remote + "/" + pdir + " && uname -sm", 25000, "connect");
    if(!failure.empty()) return fail(failure);

    step("sending the project to " + remote + "/" + pdir);
    scp(tar, remote + "/.hml_deploy.tar", "sending the project");
    if(!failure.empty()) return fail(failure);
    if(!rtp.empty()) {
        step("sending the runtime (" + std::to_string((fs::file_size(rtp, ec) + 1023) / 1024) + " KB) to " + remote + "/hml_runtime");
        scp(fs::absolute(rtp), remote + "/hml_runtime.new", "sending the runtime");
        if(!failure.empty()) return fail(failure);
    }

    // install: unpack over the project folder (files only on the target, such as logs/ and
    // project.local.json, stay), then put the new runtime in the place of the old one. The new runtime is started
    // once first (a runtime for another kind of device changes nothing), the old one stays as hml_runtime.prev and
    // the new one is on trial, as with a direct deploy (runtime_swap_commands).
    const RuntimeSwap swap = runtime_swap_commands();
    std::string cmd = (rtp.empty() ? std::string() : swap.functions) + "cd " + remote;
    if(!rtp.empty()) cmd += " && " + swap.before;
    cmd += " && tar -xf .hml_deploy.tar -C " + pdir + " && rm -f .hml_deploy.tar";
    // the settings changed on the target's own screens: back to what the project says
    if(clear_local) { cmd += " && rm -f " + pdir + "/project.local.json"; step("removing the target's local settings (project.local.json)"); }
    if(!rtp.empty()) cmd += " && " + swap.after;
    if(activate) cmd += " && echo " + pdir + "/project.json > active_project";
    cmd += " && rm -f running_project && echo HML_INSTALLED";
    // SIGUSR2 = restart (older runtimes are terminated by it and restarted by systemd)
    if(restart)
        cmd += " && if pgrep -x hml_runtime >/dev/null; then pkill -USR2 -x hml_runtime; sleep 5;"
               " if pgrep -x hml_runtime >/dev/null; then echo HML_RUNNING; ps -o args= -C hml_runtime | head -n 1;"
               " echo HML_RUNPROJ; cat running_project 2>/dev/null; echo; echo HML_RUNPROJ_END;"
               " else echo HML_STOPPED; fi; else echo HML_NOT_RUNNING; fi";
    step(restart ? "installing and restarting the runtime" : "installing");
    std::string out = ssh(cmd, 40000, "install");
    // (the words of the functions, for this function: the reader gets the sentence)
    for(const auto& [mark, text] : { std::pair<const char*, const char*>{ "HML_RUNTIME_BAD", "The runtime that was sent does not start on the target "
                                         "(built for another kind of device?): nothing was changed there." },
                                     { "HML_RUNTIME_KEEP", "The runtime in use on the target cannot be kept as hml_runtime.prev (is the disk full?): "
                                         "the runtime was not changed." } }) {
        size_t at = log.find(std::string(mark) + "\n");
        if(at == std::string::npos && log.size() >= std::strlen(mark) && log.compare(log.size() - std::strlen(mark), std::string::npos, mark) == 0) at = log.size() - std::strlen(mark);
        if(at == std::string::npos) continue;
        log.erase(at);
        return fail(text);
    }
    if(!failure.empty()) return fail(failure);
    if(out.find("HML_INSTALLED") == std::string::npos) return fail("install: unexpected answer from the target");
    // the markers are for this function, not for the reader
    for(const auto& [mark, text] : { std::pair<const char*, const char*>{ "HML_INSTALLED\n", "" }, { "HML_RUNNING\n", "running: " },
                                     { "HML_STOPPED\n", "" }, { "HML_NOT_RUNNING\n", "" } }) {
        size_t at = log.find(mark);
        if(at != std::string::npos) log.replace(at, std::strlen(mark), text);
    }
    if(size_t a = log.find("HML_RUNPROJ\n"), b = log.find("HML_RUNPROJ_END"); a != std::string::npos && b != std::string::npos && b > a) {
        size_t end = log.find('\n', b);
        log.erase(a, (end == std::string::npos ? log.size() : end + 1) - a);
    }

    json res{ { "ok", true } };
    std::string note;
    if(restart) {
        if(out.find("HML_NOT_RUNNING") != std::string::npos)
            note = "hml_runtime is not running on the target: the files were installed, start the runtime there.";
        else if(out.find("HML_STOPPED") != std::string::npos)
            note = "hml_runtime did not come back after the restart: check the log on the target.";
        else {
            // what the restarted runtime says it loaded; an older runtime says nothing
            std::string loaded;
            size_t a = out.find("HML_RUNPROJ\n"), b = out.find("HML_RUNPROJ_END");
            if(a != std::string::npos && b != std::string::npos && b > a) loaded = trimmed(out.substr(a + 12, b - a - 12));
            const std::string want = pdir + "/project.json";
            const bool runs = loaded.empty() ? t.runs_here(out) : loaded == want;
            // the command line of the service says nothing once the runtime chooses by itself
            if(!loaded.empty()) {
                size_t r0 = log.find("running: ");
                if(r0 != std::string::npos) {
                    size_t r1 = log.find('\n', r0);
                    log.erase(r0, (r1 == std::string::npos ? log.size() : r1 + 1) - r0);
                }
            }
            if(runs) log += "the target now runs " + want + "\n";
            else if(loaded.empty() && activate)
                note = "The files are installed, but the runtime on the target is too old to switch projects by itself: it still runs the project of its command line. "
                       "Tick \"send runtime\" and deploy again (or point the service at " + remote + "/" + want + ").";
            else if(!activate)
                note = "The files are installed. The target keeps running " + (loaded.empty() ? std::string("another project") : loaded) +
                       " (\"run on target\" is not ticked).";
            else note = "The runtime on the target was restarted, but it runs " + loaded + ", not " + want + ": check its log.";
        }
    }
    if(!note.empty()) { res["warning"] = note; log += "! " + note + "\n"; }
    step("done");
    res["log"] = log;
    return res;
}

} // namespace designer_host
