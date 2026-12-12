// HML Designer host: the files on this PC. The designer's settings, finding hml_runtime, reading
// and writing a project (folder or .hmlproj with its working folder), and what the designer can
// put into a project or install: fonts, icons, images, the AI skill.
#include "host.hpp"

namespace designer_host {

// The name a project file gets on a target (a folder there): its file name without the
// extension, reduced to what is allowed there (letters, digits, . _ -).
std::string target_name(const fs::path& archive)
{
    std::string out;
    for(unsigned char c : hml::archive_project_name(archive)) {
        if(std::isalnum(c) || c == '_' || c == '.' || c == '-') out += static_cast<char>(c);
        else if(!out.empty() && out.back() != '-') out += '-';
    }
    while(!out.empty() && (out.back() == '-' || out.back() == '.')) out.pop_back();
    while(!out.empty() && (out.front() == '-' || out.front() == '.')) out.erase(out.begin());
    return out.empty() ? "project" : out;
}

// What else lies in a folder besides a project's own files and folders: a project wants a
// folder of its own.
std::vector<std::string> foreign_entries(const fs::path& dir)
{
    std::vector<std::string> out;
    std::error_code ec;
    for(const auto& e : fs::directory_iterator(dir, ec)) {
        std::string name = ustr(e.path().filename());
        if(name == "project.json" || name == "project.local.json" || name == "screens" || name == "assets" || name == "logs" || name == ".git" || name == ".gitignore") continue;
        out.push_back(name);
    }
    std::sort(out.begin(), out.end());
    return out;
}

void Host::load_settings()
{
    bool ok = false;
    std::string t = read_text(settings_path, &ok);
    if(ok) { json j = json::parse(t, nullptr, false, true); if(j.is_object()) settings = j; }
}
void Host::save_settings() { write_text(settings_path, settings.dump(2, ' ', false, json::error_handler_t::replace) + "\n"); }

void Host::find_runtime()
{
    std::error_code ec;
#ifdef _WIN32
    const char* name = "hml_runtime.exe";
#else
    const char* name = "hml_runtime";
#endif
    if(fs::exists(exe / name, ec)) { runtime = exe / name; return; }
    if(settings.contains("runtime") && settings["runtime"].is_string()) {
        fs::path p = upath(settings["runtime"].get<std::string>());
        if(fs::exists(p, ec)) { runtime = p; return; }
    }
    runtime.clear();
}

json Host::info()
{
    return json{
        { "platform",
#ifdef _WIN32
          "windows"
#else
          "linux"
#endif
        },
        { "exeDir", ustr(exe) }, { "rendererDir", ustr(renderer) },
        { "skillDir", skill.empty() ? json(nullptr) : json(ustr(skill)) },
        { "fontsDir", fonts.empty() ? json(nullptr) : json(ustr(fonts)) },
        { "iconsDir", icons.empty() ? json(nullptr) : json(ustr(icons)) },
        { "runtime", runtime.empty() ? json(nullptr) : json(ustr(runtime)) },
        { "argvProject", argv_project }, { "version", HML_DESIGNER_VERSION },
        { "targetRuntimes", target_runtimes() },
    };
}

// Linux builds of hml_runtime in the source tree this designer was built from
// (<root>/build-*/bin/hml_runtime), offered in the Deploy dialog.
json Host::target_runtimes()
{
    json out = json::array();
    std::error_code ec;
    for(const fs::path& root : { exe.parent_path().parent_path(), exe.parent_path() }) {
        if(root.empty() || !fs::is_directory(root, ec)) continue;
        for(const auto& e : fs::directory_iterator(root, ec)) {
            if(!e.is_directory(ec) || ustr(e.path().filename()).rfind("build-", 0) != 0) continue;
            fs::path rt = e.path() / "bin" / "hml_runtime";
            if(fs::is_regular_file(rt, ec)) out.push_back(ustr(rt));
        }
        if(!out.empty()) break;
    }
    return out;
}

// working_copy: a project file is not unpacked again; what is in its working folder is read
// (files changed there from outside, see project_stamp).
json Host::read_project(const std::string& path, bool working_copy)
{
    fs::path p = upath(path);
    // <name>.hmlproj: everything below works on the unpacked copy; "path" stays the file the user opened
    const bool archive = hml::is_project_archive(path);
    const fs::path opened = p;
    // what a Save that was stopped (a crash, the power) left in the folder: see save.cpp
    std::string interrupted;
    if(archive) {
        std::string e;
        fs::path work = hml::archive_work_dir(p);
        std::error_code wec;
        const bool unpack = !(working_copy && fs::exists(work / "project.json", wec));
        // (the project file is the project: what a stopped Save left in its working folder is dropped)
        if(unpack && fs::is_directory(work, wec) && !finish_interrupted_save(work, false).empty()) interrupted = "discarded";
        if(unpack && !hml::unpack_project(p, work, &e)) return err(e);
        p = work / "project.json";
    } else {
        std::error_code dec;
        if(fs::is_directory(p.parent_path(), dec)) interrupted = finish_interrupted_save(p.parent_path(), true);
    }
    bool ok = false;
    std::string text = read_text(p, &ok);
    if(!ok) return err("cannot read " + path);
    json proj = hml::parse_json_text(text);                     // (not nested deeper than hml::kMaxJsonDepth)
    if(proj.is_discarded() || !proj.is_object()) return err("project.json is not valid JSON");
    fs::path dir = p.parent_path();
    json screens = json::array();
    if(proj.contains("screens") && proj["screens"].is_array()) {
        // (a project from somebody else: the files it names are read here and written when it
        // is saved, so none of them may lie outside its folder)
        if(const std::string outside = screens_outside(proj); !outside.empty()) return err(outside);
        // One entry per entry of "screens", in its order: a file ({ file, text }; missing: the file cannot be read),
        // or a screen written in place ({ inline: true }: the page takes the object from project.json itself - it was
        // skipped here, and the next Save wrote the project without it, review 5 FR2).
        for(const auto& s : proj["screens"]) {
            if(!s.is_string()) { screens.push_back({ { "inline", true } }); continue; }
            bool sok = false;
            std::string st = read_text(dir / upath(s.get<std::string>()), &sok);
            json entry = { { "file", s.get<std::string>() }, { "text", sok ? st : "" } };
            if(!sok) entry["missing"] = true;
            screens.push_back(entry);
        }
    }
    // The code of the script files (only read: the page's advice on what a script names reads it, model_connect.js).
    // A file outside the folder, a missing one or one over 1 MiB is left out (the page then knows no code of it).
    json script_files = json::array();
    if(const auto sc = proj.find("scripts"); sc != proj.end() && sc->is_array())
        for(const auto& s : *sc) {
            if(!s.is_object() || !s.contains("file") || !s["file"].is_string()) continue;
            const std::string rel = s["file"].get<std::string>();
            if(!hml::project_rel_path(rel)) continue;
            std::error_code fec;
            const fs::path f = dir / upath(rel);
            if(fs::file_size(f, fec) > (1u << 20) || fec) continue;
            bool fok = false;
            std::string code = read_text(f, &fok);
            if(fok) script_files.push_back({ { "file", rel }, { "text", code } });
        }
    json recent = settings.value("recent", json::array());
    json nr = json::array({ ustr(opened) });
    for(const auto& r : recent) if(r.is_string() && r.get<std::string>() != ustr(opened) && nr.size() < 10) nr.push_back(r);
    settings["recent"] = nr;
    save_settings();
    json out{ { "ok", true }, { "path", ustr(opened) }, { "dir", ustr(dir) }, { "project", text }, { "screens", screens }, { "archive", archive },
              { "name", archive ? target_name(opened) : ustr(dir.filename()) }, { "script_files", script_files } };
    if(!interrupted.empty()) out["interrupted"] = interrupted;
    return out;
}

// What the project's own files look like now: "rel:size:time;" for project.json and the files
// named (the screens). The page compares it with what it was after its last load / save to
// notice changes made from outside (a text editor, an AI assistant).
json Host::project_stamp(const std::string& dir, const json& files)
{
    const fs::path d = upath(dir);
    std::string out;
    auto add = [&](const std::string& rel) {
        std::error_code ec;
        if(!hml::project_rel_path(rel)) { out += rel + ":-;"; return; }
        const fs::path f = d / upath(rel);
        const auto size = fs::file_size(f, ec);
        if(ec) { out += rel + ":-;"; return; }
        const auto t = fs::last_write_time(f, ec).time_since_epoch().count();
        out += rel + ":" + std::to_string(size) + ":" + std::to_string(static_cast<long long>(t)) + ";";
    };
    add("project.json");
    if(files.is_array()) for(const auto& f : files) if(f.is_string()) add(f.get<std::string>());
    return json{ { "ok", true }, { "stamp", out } };
}

json Host::open_folder(const std::string& path)
{
    const fs::path p = upath(path);
    std::error_code ec;
    if(!fs::is_directory(p, ec)) return err("no such folder: " + path);
#ifdef _WIN32
    ShellExecuteW(nullptr, L"open", p.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
    std::string e;
    if(!launch_detached("xdg-open", { ustr(p) }, p, &e)) return err(e);
#endif
    return json{ { "ok", true } };
}

// Put the font that comes with the designer into a project: assets/fonts/<file> and its
// license next to it. Returns the path to write into "font": { "file": ... }.
// which: "ja" = Noto Sans JP (Japanese; it has the letters of Western Europe too), "europe" =
// Noto Sans (accented Latin of all of Europe, Greek, Cyrillic, the euro sign; small), "sc" =
// Noto Sans SC (Simplified Chinese: the hanzi of GB 2312).
json Host::add_font(const std::string& project_dir, const std::string& which)
{
    const bool europe = which == "europe", sc = which == "sc";
    const char* file = europe ? "NotoSans-subset.ttf" : sc ? "NotoSansSC-subset.otf" : "NotoSansJP-subset.otf";
    const char* license = europe ? "OFL-NotoSans.txt" : sc ? "OFL-NotoSansSC.txt" : "OFL.txt";
    // (looked for apart: in a source tree they are in two folders)
    fs::path from = fonts;
    std::error_code ec;
    if(europe || sc) {
        from.clear();
        for(const fs::path& c : font_dirs_europe) if(fs::exists(c / file, ec)) { from = c; break; }
    }
    if(from.empty() || !fs::exists(from / file, ec)) return err("no font was found next to the designer");
    const fs::path to = upath(project_dir) / "assets" / "fonts";
    fs::create_directories(to, ec);
    for(const char* name : { file, license }) {
        fs::copy_file(from / name, to / name, fs::copy_options::overwrite_existing, ec);
        if(ec) return err(std::string("cannot copy ") + name + " into " + ustr(to) + ": " + ec.message());
    }
    return json{ { "ok", true }, { "rel", std::string("assets/fonts/") + file } };
}

// Put the preset icons that come with the designer into a project: assets/icons/<size>/<name>.png
// (all of them: a few hundred small files), with their list and license.
json Host::add_icons(const std::string& project_dir)
{
    if(icons.empty()) return err("no icons were found next to the designer");
    const fs::path to = upath(project_dir) / "assets" / "icons";
    std::error_code ec;
    fs::create_directories(to, ec);
    fs::copy(icons, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if(ec) return err("cannot copy the icons into " + ustr(to) + ": " + ec.message());
    return json{ { "ok", true }, { "rel", "assets/icons" } };
}

// Copy the skill to where Claude Code looks for the user's skills (~/.claude/skills/hml-screens).
json Host::install_skill()
{
    if(skill.empty()) return err("the skill folder was not found next to the designer");
#ifdef _WIN32
    const char* home = std::getenv("USERPROFILE");
#else
    const char* home = std::getenv("HOME");
#endif
    if(!home || !*home) return err("no home folder");
    const fs::path to = upath(home) / ".claude" / "skills" / "hml-screens";
    std::error_code ec;
    fs::create_directories(to, ec);
    fs::copy(skill, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if(ec) return err("cannot copy to " + ustr(to) + ": " + ec.message());
    return json{ { "ok", true }, { "path", ustr(to) } };
}

// The files of one Save. They are written as a set (save.cpp): a stop in the middle leaves every file whole, and
// the set either the old one or - completed when the project is opened next - the new one.
json Host::write_files(const std::string& dir, const json& files)
{
    // nothing at all is written when one of the names would leave the project's folder
    if(const std::string outside = files_outside(files); !outside.empty()) return err(outside);
    std::vector<std::pair<std::string, std::string>> list;
    for(const auto& f : files) {
        if(!f.is_object() || !f.contains("rel") || !f.contains("text")) continue;
        list.emplace_back(f["rel"].get<std::string>(), f["text"].get<std::string>());
    }
    // (a folder given without its place - "", "Q:" for the root of a drive - would be taken from where the designer
    // was started: the project was written into the designer's own working folder, review 5 D-U8)
    if(!upath(dir).is_absolute()) return err("cannot write: \"" + dir + "\" is not a folder (nothing was changed)");
    int written = 0;
    bool half = false;
    if(const std::string e = save_files(upath(dir), list, &written, 0, &half); !e.empty()) {
        json r = err(e);
        if(half) r["half"] = true;               // (some files are written, the rest waits: not "changed by another program")
        return r;
    }
    return json{ { "ok", true }, { "written", written } };
}

json Host::pick_image(const std::string& dir)
{
    std::string p = open_file_dialog(window(), "Choose an image", "Images (PNG, JPEG, BMP, GIF, SVG)", "*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.svg", dir);
    if(p.empty()) return json{ { "ok", false }, { "error", "cancelled" } };
    fs::path src = upath(p), d = upath(dir);
    std::error_code ec;
    fs::path rel = fs::relative(src, d, ec);
    std::string rels = ec ? "" : ustr(rel);
    if(rels.empty() || rels.rfind("..", 0) == 0 || rel.is_absolute()) {
        fs::path dst = d / "assets" / src.filename();
        fs::create_directories(dst.parent_path(), ec);
        fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        if(ec) return err("cannot copy into assets/: " + ec.message());
        rels = "assets/" + ustr(src.filename());
    }
    return json{ { "ok", true }, { "rel", rels } };
}

// project.local.json next to a project: the settings of this machine (not deployed).
// With `set` (an object) it is written first; an empty object removes the file.
json Host::local_settings(const std::string& project, const json* set)
{
    fs::path p = upath(project).parent_path() / "project.local.json";
    std::error_code ec;
    if(project.empty()) return err("save the project first");
    if(set && set->is_object()) {
        if(set->empty()) fs::remove(p, ec);
        else if(!write_text(p, set->dump(2, ' ', false, json::error_handler_t::replace) + "\n")) return err("cannot write " + ustr(p));
    }
    bool ok = false;
    std::string text = read_text(p, &ok);
    json j = ok ? json::parse(text, nullptr, false, true) : json::object();
    if(!j.is_object()) j = json::object();
    return json{ { "ok", true }, { "settings", j } };
}

// The working folder of a project file (created; emptied with `clean` when a new file is
// about to be saved there, so nothing of an older file with the same name survives).
json Host::archive_dir(const std::string& archive, bool clean)
{
    fs::path work = hml::archive_work_dir(upath(archive));
    std::error_code ec;
    if(clean) {
        for(const auto& e : fs::directory_iterator(work, ec)) {
            const std::string name = ustr(e.path().filename());
            if(name == "logs" || name == "project.local.json") continue;
            std::error_code rec;
            fs::remove_all(e.path(), rec);
        }
    }
    fs::create_directories(work, ec);
    if(ec) return err("cannot create " + ustr(work));
    return json{ { "ok", true }, { "dir", ustr(work) }, { "name", target_name(upath(archive)) } };
}

// Write the project in `dir` as the project file `archive`.
json Host::pack_project(const std::string& dir, const std::string& archive)
{
    // (packed next to the file, flushed, then put into its place in one step: a stop in the middle leaves the old file)
    std::string e;
    std::error_code ec;
    fs::path packed = upath(archive);
    packed += ".hmlsave";
    if(!hml::pack_project(upath(dir), packed, &e)) return err(e);
    if(!replace_flushed(packed, upath(archive))) { fs::remove(packed, ec); return err("cannot replace " + archive + " (in use by another program?)"); }
    return json{ { "ok", true }, { "bytes", fs::file_size(upath(archive), ec) } };
}

// "Save As" to another place: take the project's files along (images in assets/, script
// files ...). project.json and the screens are written by the page afterwards.
json Host::copy_project_files(const std::string& from, const std::string& to)
{
    fs::path src = upath(from), dst = upath(to);
    std::error_code ec;
    if(from.empty() || fs::equivalent(src, dst, ec)) return json{ { "ok", true }, { "copied", 0 } };
    int n = 0;
    for(const auto& [file, rel] : project_files(src)) {
        fs::path out = dst / upath(rel);
        fs::create_directories(out.parent_path(), ec);
        fs::copy_file(file, out, fs::copy_options::overwrite_existing, ec);
        if(ec) return err("cannot copy " + rel + too_long(out) + ": " + ec.message());
        n++;
    }
    return json{ { "ok", true }, { "copied", n } };
}

// Unsaved work kept aside, one file per project (key: what the page makes of the project's path) in
// <settings>/recovery. It was in the browser's storage of the page: written to the disk some seconds later, at most
// about 5 MB, and gone with the browser's profile. op:
//   "read"    -> { text, later }: the copy and the one put aside (null: none)
//   "write"   the copy (replaced in one step: a stop in the middle leaves the one before)
//   "remove"  the copy;  "remove-later"  the one put aside
//   "later"   the copy is put aside: not decided now, asked again the next time the project is opened
//   "list"    -> { copies: [{ id, later, size, time, path, title, claimed }] }: every copy there is - also those of
//             projects that were moved, renamed or deleted, and of windows that had no project file (they could not
//             be reached, and were never removed: review 5 D-U10). claimed: a designer that runs works with it.
//   "read-id" / "remove-id"   one of the list, by its id (key = the id)
// The copy a designer reads or writes is claimed by it until it takes another one or ends.
json Host::recovery(const std::string& op, const std::string& key, const std::string& text)
{
    const fs::path dir = settings_path.parent_path() / "recovery";
    std::error_code ec;
    if(op == "list") {
        json copies = json::array();
        for(const auto& e : fs::directory_iterator(dir, ec)) {
            const std::string id = ustr(e.path().filename());
            if(!copy_id_ok(id) || !e.is_regular_file(ec)) continue;
            bool ok = false;
            const std::string body = read_text(e.path(), &ok);
            if(!ok) continue;
            const json j = json::parse(body, nullptr, false);
            const bool obj = j.is_object();
            copies.push_back(json{ { "id", id }, { "later", id.size() > 21 }, { "size", body.size() }, { "claimed", copy_claimed(id.substr(0, 16)) },
                                   { "time", obj && j.contains("time") && j["time"].is_number() ? j["time"] : json(nullptr) },
                                   { "path", obj && j.contains("path") && j["path"].is_string() ? j["path"] : json("") },
                                   { "title", obj && j.contains("title") && j["title"].is_string() ? j["title"] : json("") } });
        }
        return json{ { "ok", true }, { "copies", copies } };
    }
    if(op == "read-id" || op == "remove-id") {
        if(!copy_id_ok(key)) return err("not a copy: " + key);
        if(op == "remove-id") { fs::remove(dir / upath(key), ec); return json{ { "ok", true } }; }
        bool ok = false;
        const std::string t = read_text(dir / upath(key), &ok);
        return json{ { "ok", true }, { "text", ok ? json(t) : json(nullptr) } };
    }
    const fs::path now = dir / (key_hash(key) + ".json"), later = dir / (key_hash(key) + ".later.json");
    if(op == "read" || op == "write") claim_copy(key_hash(key));
    if(op == "read") {
        bool a = false, b = false;
        const std::string t1 = read_text(now, &a), t2 = read_text(later, &b);
        return json{ { "ok", true }, { "text", a ? json(t1) : json(nullptr) }, { "later", b ? json(t2) : json(nullptr) } };
    }
    if(op == "write") return write_text(now, text) ? json{ { "ok", true } } : err("cannot write " + ustr(now));
    if(op == "remove") { fs::remove(now, ec); return json{ { "ok", true } }; }
    if(op == "remove-later") { fs::remove(later, ec); return json{ { "ok", true } }; }
    if(op == "later") {
        if(!fs::exists(now, ec)) return json{ { "ok", true } };
        fs::remove(later, ec);
        fs::rename(now, later, ec);
        return ec ? err("cannot keep " + ustr(now)) : json{ { "ok", true } };
    }
    return err("unknown operation");
}

// The copy with this name (16 hex characters) is the one this designer works with, until it claims another one or ends.
void Host::claim_copy(const std::string& hash)
{
    if(hash == copy_hash) return;
#ifdef _WIN32
    if(copy_handle) { CloseHandle(copy_handle); copy_handle = nullptr; }
    copy_handle = CreateMutexW(nullptr, FALSE, widen("Local\\hml_designer_copy_" + hash).c_str());
#else
    if(copy_fd >= 0) { ::close(copy_fd); copy_fd = -1; }
    std::error_code ec;
    const fs::path dir = settings_path.parent_path() / "open";
    fs::create_directories(dir, ec);
    copy_fd = ::open((dir / ("copy-" + hash + ".lock")).c_str(), O_RDWR | O_CREAT, 0600);
    if(copy_fd >= 0) {
        struct flock fl{};
        fl.l_type = F_WRLCK;
        fl.l_whence = SEEK_SET;
        ::fcntl(copy_fd, F_SETLK, &fl);
    }
#endif
    copy_hash = hash;
}

// Does a designer that runs - this one or another - work with the copy of this name?
bool Host::copy_claimed(const std::string& hash)
{
    if(hash == copy_hash) return true;
#ifdef _WIN32
    HANDLE h = OpenMutexW(SYNCHRONIZE, FALSE, widen("Local\\hml_designer_copy_" + hash).c_str());
    if(!h) return false;
    CloseHandle(h);
    return true;
#else
    const int fd = ::open((settings_path.parent_path() / "open" / ("copy-" + hash + ".lock")).c_str(), O_RDWR);
    if(fd < 0) return false;
    struct flock fl{};
    fl.l_type = F_WRLCK;
    fl.l_whence = SEEK_SET;
    const bool held = ::fcntl(fd, F_GETLK, &fl) == 0 && fl.l_type != F_UNLCK;
    ::close(fd);
    return held;
#endif
}

// Who has the project open: this designer says so for as long as it runs (or until it opens another project), and
// learns whether another designer on this PC said so before - two that edit the same project overwrite each other's
// Save. -> { other: true } then.
json Host::project_lock(const std::string& key)
{
    if(key == lock_key) return json{ { "ok", true }, { "other", lock_other } };
#ifdef _WIN32
    if(lock_handle) { CloseHandle(lock_handle); lock_handle = nullptr; }
#else
    if(lock_fd >= 0) { ::close(lock_fd); lock_fd = -1; }
#endif
    lock_key = key;
    lock_other = false;
    if(key.empty()) return json{ { "ok", true }, { "other", false } };
#ifdef _WIN32
    lock_handle = CreateMutexW(nullptr, FALSE, widen("Local\\hml_designer_project_" + key_hash(key)).c_str());
    lock_other = lock_handle && GetLastError() == ERROR_ALREADY_EXISTS;
#else
    std::error_code ec;
    const fs::path dir = settings_path.parent_path() / "open";
    fs::create_directories(dir, ec);
    lock_fd = ::open((dir / (key_hash(key) + ".lock")).c_str(), O_RDWR | O_CREAT, 0600);
    if(lock_fd >= 0) {
        struct flock fl{};
        fl.l_type = F_WRLCK;
        fl.l_whence = SEEK_SET;
        lock_other = ::fcntl(lock_fd, F_SETLK, &fl) != 0;
        if(lock_other) { ::close(lock_fd); lock_fd = -1; }
    }
#endif
    return json{ { "ok", true }, { "other", lock_other } };
}

} // namespace designer_host
