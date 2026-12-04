// HML Designer host: the comparison before a deploy - the project as saved against an older
// version (what the target runs, Git HEAD, a file), every screen rendered by hml_runtime - and
// saving the record of a deploy.
#include "host.hpp"

namespace designer_host {

// ---- the comparison before a deploy ------------------------------------------------------
// One version of a project rendered: every screen as a PNG (hml_runtime --check --render, the clock fixed so that
// two renders do not differ by it), with the screen files and project.json as text for the comparison of the JSON.
json Host::render_version(const fs::path& proj, const fs::path& out_dir, const std::string& tag)
{
    bool ok = false;
    const std::string text = read_text(proj, &ok);
    if(!ok) return err("cannot read " + ustr(proj));
    json pj = hml::parse_json_text(text);                       // (not nested deeper than hml::kMaxJsonDepth)
    if(!pj.is_object()) return err(ustr(proj) + ": not a project (JSON)");
    json screens = json::array();
    std::vector<std::string> args{ ustr(proj), "--check", "--time", "2026-01-01 08:00:00" };
    std::error_code ec;
    fs::create_directories(out_dir, ec);
    int i = 0;
    if(pj.contains("screens") && pj["screens"].is_array())
        for(const json& sref : pj["screens"]) {
            if(!sref.is_string()) continue;
            std::string rel;
            if(!hml::project_rel_path(sref.get<std::string>(), &rel)) continue;
            bool sok = false;
            const std::string st = read_text(proj.parent_path() / upath(rel), &sok);
            json sj = sok ? hml::parse_json_text(st) : json();
            std::string name = sj.is_object() && sj.contains("name") && sj["name"].is_string() ? sj["name"].get<std::string>() : ustr(upath(rel).stem());
            const fs::path png = out_dir / (tag + "_" + std::to_string(i++) + ".png");
            args.push_back("--render");
            args.push_back(name + "," + ustr(png));
            screens.push_back(json{ { "name", name }, { "file", rel }, { "text", sok ? st : std::string() }, { "png", ustr(png) } });
        }
    ProcResult pr = run_capture(runtime, args, { { "SDL_VIDEODRIVER", "dummy" } }, proj.parent_path(), 120000);
    if(!pr.error.empty()) return err(pr.error);
    if(pr.timed_out) return err("hml_runtime did not finish rendering (timeout)");
    for(json& sc : screens) {
        bool iok = false;
        const std::string data = read_text(upath(sc["png"].get<std::string>()), &iok);
        sc["image"] = iok && !data.empty() ? "data:image/png;base64," + base64(data) : "";
        sc.erase("png");
    }
    return json{ { "ok", true }, { "project", text }, { "screens", screens }, { "log", pr.output } };
}

// The project as saved (o.project) against an older version of it: o.old = { kind: "device", + the deploy options }
// (what the target runs now) | { kind: "git" } (HEAD of the repository the project is in) | { kind: "file", path }
// (.hmlproj or project.json).
// -> { ok, label, old: {project, screens, log}, new: {...} }
json Host::compare_render(const json& o)
{
    if(runtime.empty()) return err("hml_runtime not found");
    const fs::path proj = upath(opt_str(o, "project"));
    std::error_code ec;
    if(!fs::is_regular_file(proj, ec)) return err("project.json not found (save the project first)");
    const json old = o.contains("old") && o["old"].is_object() ? o["old"] : json::object();
    const std::string kind = opt_str(old, "kind");
    static std::atomic<int> seq{ 0 };
    const fs::path tmp = fs::temp_directory_path(ec) / ("hml_compare_" + std::to_string(static_cast<long long>(std::time(nullptr))) + "_" + std::to_string(++seq));
    struct Cleanup { fs::path p; ~Cleanup() { std::error_code c; fs::remove_all(p, c); } } cleanup{ tmp };
    fs::create_directories(tmp, ec);
    const fs::path old_dir = tmp / "old";
    fs::path old_proj = old_dir / "project.json";
    std::string label, e;
    if(kind == "device") {
        const std::string e2 = fetch_from_device(old, tmp, old_dir);
        if(!e2.empty()) return err(e2);
        label = "on the target now";
    }
    else if(kind == "file") {
        const fs::path f = upath(opt_str(old, "path"));
        if(hml::is_project_archive(ustr(f))) { if(!hml::unpack_project(f, old_dir, &e)) return err(e); }
        else if(f.filename() == "project.json" && fs::is_regular_file(f, ec)) old_proj = f;
        else return err("choose a project file (.hmlproj) or a project.json");
        label = ustr(f);
    }
    else if(kind == "git") {
        const fs::path dir = proj.parent_path();
        ProcResult top = run_capture("git", { "rev-parse", "--show-toplevel" }, {}, dir, 15000);
        if(!top.error.empty() || top.code != 0) return err("not in a Git repository (or git is not installed): " + (top.error.empty() ? top.output : top.error));
        std::string root = top.output;
        while(!root.empty() && (root.back() == '\n' || root.back() == '\r' || root.back() == ' ')) root.pop_back();
        fs::path rel = fs::relative(dir, upath(root), ec);
        std::string relp = ec ? std::string() : rel.generic_u8string();
        if(relp == ".") relp.clear();
        const fs::path zip = tmp / "old.zip";
        ProcResult ar = run_capture("git", { "archive", "--format=zip", "-o", ustr(zip), relp.empty() ? "HEAD" : "HEAD:" + relp }, {}, upath(root), 60000);
        if(!ar.error.empty() || ar.code != 0) return err("git archive: " + (ar.error.empty() ? ar.output : ar.error) + " (is the project committed?)");
        if(!hml::unpack_project(zip, old_dir, &e)) return err(e);
        ProcResult lg = run_capture("git", { "log", "-1", "--format=%h %ad %s", "--date=short" }, {}, upath(root), 15000);
        label = "Git HEAD " + (lg.code == 0 ? lg.output : std::string());
        while(!label.empty() && (label.back() == '\n' || label.back() == '\r')) label.pop_back();
    }
    else return err("unknown comparison: " + kind);
    if(!fs::is_regular_file(old_proj, ec)) return err("the older version has no project.json");
    json a = render_version(old_proj, tmp / "png", "old");
    if(!a.value("ok", false)) return a;
    json b = render_version(proj, tmp / "png", "new");
    if(!b.value("ok", false)) return b;
    return json{ { "ok", true }, { "label", label }, { "old", a }, { "new", b } };
}
// The project the target runs, into `dir`: Direct asks the runtime for it ("GET", deploy_link.hpp); over SSH it is
// packed there with tar (without logs/, pki/ and the target's own settings), copied with scp and unpacked here.
std::string Host::fetch_from_device(const json& o, const fs::path& tmp, const fs::path& dir)
{
    std::error_code ec;
    if(opt_str(o, "method") == "ssh") {
        Target t = target_of(o);
        if(!t.error.empty()) return t.error;
        std::vector<std::string> a = t.ssh_options();
        const std::string rdir = (t.remote == "." ? std::string(".") : t.remote) + "/" + t.pdir();
        a.insert(a.end(), { "-p", std::to_string(t.port), t.dest(),
            "F=$(mktemp /tmp/hml_fetch.XXXXXX) || exit 1; cd " + rdir + " 2>/dev/null || { echo HML_NO_PROJECT; exit 0; };"
            " tar czf \"$F\" --exclude=./logs --exclude=./pki --exclude=./project.local.json . && echo HML_FETCH \"$F\"" });
        ProcResult pr = run_capture(ssh_tool("ssh"), a, {}, {}, 60000);
        std::string failure = ssh_failure(pr, "connect", t.host);
        if(!failure.empty()) return failure;
        if(pr.output.find("HML_NO_PROJECT") != std::string::npos) return "the target has no copy of this project yet";
        const size_t at = pr.output.find("HML_FETCH ");
        if(at == std::string::npos) return "the target could not pack its project: " + trimmed(pr.output);
        std::string remote_file = pr.output.substr(at + 10);
        remote_file = remote_file.substr(0, remote_file.find_first_of("\r\n"));
        if(!safe_token(remote_file, "/._-")) return "unexpected answer from the target";
        std::vector<std::string> c = t.ssh_options();
        c.insert(c.end(), { "-P", std::to_string(t.port), "-q", t.dest() + ":" + remote_file, "./old.tgz" });
        ProcResult cp = run_capture(ssh_tool("scp"), c, {}, tmp, 180000);
        std::vector<std::string> rm = t.ssh_options();
        rm.insert(rm.end(), { "-p", std::to_string(t.port), t.dest(), "rm -f " + remote_file });
        run_capture(ssh_tool("ssh"), rm, {}, {}, 30000);
        failure = ssh_failure(cp, "copy", t.host);
        if(!failure.empty()) return failure;
        fs::create_directories(dir, ec);
        ProcResult x = run_capture("tar", { "xzf", ustr(tmp / "old.tgz"), "-C", ustr(dir) }, {}, tmp, 60000);
        if(!x.error.empty() || x.code != 0) return "cannot unpack what came from the target: " + (x.error.empty() ? trimmed(x.output) : x.error);
        return "";
    }
    const Direct d = direct_of(o);
    if(!d.error.empty()) return d.error;
    const json known = known_devices();
    const std::string expect = known.contains(d.key) && known[d.key].is_string() ? known[d.key].get<std::string>() : std::string();
    if(expect.empty()) return "the target is not confirmed yet: press Check in the deploy dialog first";
    hml::DeployIdentity me;
    std::string e;
    if(!hml::deploy_identity(keys_dir(), "designer", pc_name(), me, &e)) return e;
    hml::DeploySend req;
    req.host = d.host;
    req.port = d.port;
    req.expect_fingerprint = expect;
    req.client_name = pc_name();
    req.fetch_file = ustr(tmp / "device.hmlproj");
    const hml::DeployOutcome out = hml::deploy_send(req, me);
    if(!out.ok) return out.error;
    if(!hml::unpack_project(tmp / "device.hmlproj", dir, &e)) return e;
    return "";
}

// A deploy record: the user chooses where, the text (an HTML page made by the designer) is written there.
json Host::save_record(const std::string& name, const std::string& text)
{
    const std::string p = save_file_dialog(window(), "Save the record of this deploy", name, "");
    if(p.empty()) return json{ { "ok", false }, { "error", "cancelled" } };
    if(!write_text(upath(p), text)) return err("cannot write " + p);
    return json{ { "ok", true }, { "path", p } };
}

} // namespace designer_host
