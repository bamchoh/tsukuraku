// HML Designer host: deploy without SSH - the project goes as one file to the runtime itself
// (deploy_link.hpp). The designer's identity and the devices it knows, asking a device who it
// is (direct_info), sending (direct_deploy).
#include "host.hpp"

namespace designer_host {

// ---------------------------------------------------------------- deploy without SSH
// (deploy_link.hpp) The designer's own certificate and the devices it knows are kept in its
// data folder, never in ~/.ssh: the folder given with --data-dir, else "keys" next to the
// executable, else (when that cannot be written, e.g. under Program Files) the settings folder.

// The designer's identity for deploying without SSH (designer.crt / .key, known_devices.json): one per
// user of this PC, in the settings folder (%APPDATA%\hml_designer\keys) - a designer unpacked again, or
// a newer version in another folder, is the same designer to the devices that accepted it. (It was
// keys/ next to the program: every new folder was a new designer to accept.) --data-dir chooses another place.
fs::path Host::keys_dir()
{
    std::error_code ec;
    if(!data_dir_arg.empty()) { fs::create_directories(data_dir_arg, ec); return data_dir_arg; }
    const fs::path mine = config_dir() / "keys";
    fs::create_directories(mine, ec);
    // Taken over once from keys/ next to the program, where earlier versions kept them - and then removed there: a
    // private key left in a folder others may read let them pose as this designer, and a known_devices.json there,
    // merged on every start, let anybody who may write that folder add a device to trust.
    const fs::path old = exe / "keys";
    if(fs::exists(old / "designer.key", ec) || fs::exists(old / "known_devices.json", ec)) {
        bool kept = true;
        if(!fs::exists(mine / "designer.crt", ec) && fs::exists(old / "designer.crt", ec) && fs::exists(old / "designer.key", ec)) {
            for(const char* f : { "designer.crt", "designer.key" }) {
                std::error_code cec;
                fs::copy_file(old / f, mine / f, fs::copy_options::skip_existing, cec);
                if(cec) kept = false;
            }
            if(kept) hml::deploy_owner_only(ustr(mine / "designer.key"));
        }
        if(fs::exists(old / "known_devices.json", ec)) {             // (devices confirmed there: added, what is here wins)
            bool ok1 = false, ok2 = false;
            json have = json::parse(read_text(mine / "known_devices.json", &ok1), nullptr, false, true);
            const json was = json::parse(read_text(old / "known_devices.json", &ok2), nullptr, false, true);
            if(!have.is_object()) have = json::object();
            bool added = false;
            if(was.is_object()) for(auto it = was.begin(); it != was.end(); ++it) if(!have.contains(it.key())) { have[it.key()] = it.value(); added = true; }
            if(added && !write_text(mine / "known_devices.json", have.dump(2, ' ', false, json::error_handler_t::replace) + "\n")) kept = false;
        }
        // (only once all is safe here: else they stay and the next start tries again)
        if(kept) for(const char* f : { "designer.crt", "designer.key", "known_devices.json" }) fs::remove(old / f, ec);
    }
    return mine;
}
std::string Host::pc_name()
{
#ifdef _WIN32
    const char* n = std::getenv("COMPUTERNAME");
#else
    const char* n = std::getenv("HOSTNAME");
#endif
    return n && *n ? n : "designer";
}
// the devices whose fingerprint the user has confirmed: { "<host>:<port>": "SHA256:..." }
json Host::known_devices()
{
    bool ok = false;
    json j = json::parse(read_text(keys_dir() / "known_devices.json", &ok), nullptr, false, true);
    return ok && j.is_object() ? j : json::object();
}
Host::Direct Host::direct_of(const json& o)
{
    Direct d;
    d.host = opt_str(o, "host");
    if(auto it = o.find("directPort"); it != o.end()) {
        if(it->is_number()) d.port = it->get<int>();
        else if(it->is_string() && !trimmed(it->get<std::string>()).empty()) d.port = std::atoi(it->get<std::string>().c_str());
    }
    if(!safe_token(d.host, ".-:_")) d.error = "host: enter the target's address or host name";
    else if(d.port < 1 || d.port > 65535) d.error = "port: must be 1..65535";
    d.key = d.host + ":" + std::to_string(d.port);
    return d;
}

// Who the device at host:port says it is, and who this designer is. Nothing is sent.
// { ok, mine, device, known, changed, keys }
json Host::direct_info(const json& o)
{
    const Direct d = direct_of(o);
    if(!d.error.empty()) return err(d.error);
    hml::DeployIdentity me;
    std::string e;
    if(!hml::deploy_identity(keys_dir(), "designer", pc_name(), me, &e)) return err(e);
    hml::DeploySend req;
    req.host = d.host;
    req.port = d.port;
    req.probe = true;
    const hml::DeployOutcome out = hml::deploy_send(req, me);
    if(!out.ok) { json r = err(out.error); r["mine"] = me.fingerprint; return r; }
    const json known = known_devices();
    const std::string was = known.contains(d.key) && known[d.key].is_string() ? known[d.key].get<std::string>() : std::string();
    return json{ { "ok", true }, { "mine", me.fingerprint }, { "device", out.device_fingerprint }, { "known", was == out.device_fingerprint },
                 { "changed", !was.empty() && was != out.device_fingerprint }, { "keys", ustr(keys_dir()) } };
}

// Send the project as one file to the runtime itself. o.trust: the fingerprint of the device
// the user has just confirmed (remembered from then on). { ok, log } or { ok: false, error, log }
json Host::direct_deploy(const json& o)
{
    std::string log;
    auto fail = [&](const std::string& m) { json r = err(m); r["log"] = log; return r; };
    auto step = [&](const std::string& m) { log += "> " + m + "\n"; };
    const Direct d = direct_of(o);
    if(!d.error.empty()) return fail(d.error);
    const fs::path proj = upath(opt_str(o, "project"));
    std::error_code ec;
    if(!fs::is_regular_file(proj, ec)) return fail("project.json not found (save the project first)");
    std::string name = opt_str(o, "name");
    if(name.empty()) name = ustr(proj.parent_path().filename());
    if(!safe_token(name, "._-") || name[0] == '-' || name[0] == '.') return fail("project name: only letters, digits and . _ - are allowed (rename the project folder or file)");

    hml::DeployIdentity me;
    std::string e;
    if(!hml::deploy_identity(keys_dir(), "designer", pc_name(), me, &e)) return fail(e);
    json known = known_devices();
    const std::string trust = opt_str(o, "trust");
    if(!trust.empty()) {
        known[d.key] = trust;
        if(!write_text(keys_dir() / "known_devices.json", known.dump(2, ' ', false, json::error_handler_t::replace) + "\n")) return fail("cannot write into " + ustr(keys_dir()));
    }
    const std::string expect = known.contains(d.key) && known[d.key].is_string() ? known[d.key].get<std::string>() : std::string();
    if(expect.empty()) return fail("the device is not known yet: its fingerprint has to be confirmed first");
    // the runtime for the device, when it is to be sent too (the device takes it only from a
    // designer it allows to: System > Deploy > Runtime)
    const std::string rt = opt_str(o, "runtime");
    if(!rt.empty() && !fs::is_regular_file(upath(rt), ec)) return fail("runtime file not found: " + rt);

    // ---- pack the project (not the logs recorded here, not this PC's local overrides)
    const fs::path tmp = fs::temp_directory_path(ec) / ("hml_deploy_" + std::to_string(static_cast<long long>(std::time(nullptr))));
    fs::create_directories(tmp, ec);
    struct Cleanup { fs::path p; ~Cleanup() { std::error_code c; fs::remove_all(p, c); } } cleanup{ tmp };
    const fs::path file = tmp / (name + hml::kProjectArchiveExt);
    if(!hml::pack_project(proj.parent_path(), file, &e)) return fail(e);
    step("packed " + ustr(proj.parent_path()) + " (" + std::to_string((fs::file_size(file, ec) + 1023) / 1024) + " KB)");

    hml::DeploySend req;
    req.host = d.host;
    req.port = d.port;
    req.expect_fingerprint = expect;
    req.file = ustr(file);
    req.runtime_file = rt;
    req.client_name = pc_name();
    req.clear_local = o.contains("clearLocal") && o["clearLocal"].is_boolean() && o["clearLocal"].get<bool>();
    if(req.clear_local) step("asking the device to remove its own settings of the project (project.local.json); its operator confirms");
    req.on_state = [&](const std::string& s) {
        if(s == "sending runtime") step("sending the runtime (" + std::to_string((fs::file_size(upath(rt), ec) + 1023) / 1024) + " KB)");
        else if(s == "runtime received") step("the device has the runtime, trying it and putting it in place");
        else if(s == "runtime installed") step("the runtime was replaced (the one before is kept as .prev)");
        else if(s == "connected") step("connected to " + d.key + " (TLS), the device is the one confirmed: " + expect);
        else if(s.rfind("pending", 0) == 0) step("waiting for the operator of the device to accept this designer (" + me.fingerprint + ")");
        else if(s == "sending") step("sending the project");
        else if(s == "received") step("the device has the file, checking and installing it");
        else if(s == "asking") step("the device asks its operator first (System > Deploy on its screen): a runtime, a project that can do other things than the one that runs there, or one that removes the device's own settings");
    };
    const hml::DeployOutcome out = hml::deploy_send(req, me);
    if(!out.ok) return fail(out.error);
    // (keep the designer and the runtimes of the devices at the same version until 1.0: README "Versions")
    const std::string mine = HML_DESIGNER_VERSION;
    // (what needs a look is said above the log too, not only in it: the result was a green "Deployed.")
    std::string warning;
    auto warn = [&](const std::string& s) { step("! " + s); warning += (warning.empty() ? "" : "\n") + s; };
    // (the version comes with the greeting, from the runtime that ran before: when a runtime went along it was
    // replaced - "send the runtime along" was said exactly when it had been sent)
    if(!req.runtime_file.empty())
        step("before the runtime sent along, the device ran " + (out.device_version.empty() ? std::string("0.4.0 or older") : out.device_version));
    else if(out.device_version.empty()) warn("the device runs 0.4.0 or older (it does not say its version): send the runtime along (Options > send runtime)");
    else {
        step("the device runs " + out.device_version + " (this designer: " + mine + ")");
        if(!hml::deploy_minor(mine).empty() && hml::deploy_minor(out.device_version) != hml::deploy_minor(mine))
            warn("the versions differ: the device runs " + out.device_version + ", this designer is " + mine + " - send the runtime along (Options > send runtime)");
    }
    if(out.local_kept) warn("the device's runtime is older: it kept its own settings (project.local.json). Send the runtime too, or use SSH");
    else if(req.clear_local) step("the device's own settings of the project were removed");
    step("installed: the runtime restarts with the project");
    json res{ { "ok", true }, { "log", log } };
    if(!warning.empty()) res["warning"] = warning;
    return res;
}

} // namespace designer_host
