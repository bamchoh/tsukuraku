#include "transfer.hpp"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include "check.hpp"
#include "jsonutil.hpp"
#include "project_archive.hpp"
#include "util.hpp"

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <cstdio>
#  include <set>
#  include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace hml {
namespace {

std::string u8(const fs::path& p) { return p.generic_u8string(); }

std::string stamp()
{
    std::time_t t = std::time(nullptr);
    std::tm* tm = std::localtime(&t);
    char buf[32] = "";
    if(tm) std::strftime(buf, sizeof(buf), "%Y%m%d-%H%M%S", tm);
    return buf;
}

std::string safe_name(const std::string& s)
{
    std::string out;
    for(char c : s) out += (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') ? c : '_';
    return out.empty() ? "project" : out;
}

fs::path previous_path(const TransferTarget& t)
{
    if(!t.archive.empty()) return fs::u8path(t.archive + ".previous");
    fs::path dir = fs::u8path(t.dir);
    return dir.parent_path() / (dir.filename().u8string() + ".previous" + kProjectArchiveExt);
}

bool read_display(const fs::path& project_json, int& w, int& h, std::string& err)
{
    std::ifstream f(project_json, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    json j = parse_json_bounded(ss.str(), 64u * 1024 * 1024, true);
    if(!j.is_object()) { err = "project.json cannot be read"; return false; }
    const json* d = jget(j, "display");
    w = d ? static_cast<int>(jnum(*d, "width", 0)) : 0;
    h = d ? static_cast<int>(jnum(*d, "height", 0)) : 0;
    return true;
}

// Unpack into a folder next to the target and look at it. "" = fine.
std::string examine(const TransferTarget& t, const fs::path& file, const fs::path& tmp)
{
    std::error_code ec;
    fs::remove_all(tmp, ec);
    std::string err;
    if(!unpack_project(file, tmp, &err)) return "not a project file: " + err;
    if(!fs::exists(tmp / "project.json", ec)) return "there is no project.json in the file";
    int w = 0, h = 0;
    if(!read_display(tmp / "project.json", w, h, err)) return err;
    if(t.width > 0 && t.height > 0 && (w != t.width || h != t.height))
        return vformat("the project is made for %d x %d, this display is %d x %d", w, h, t.width, t.height);
    const std::vector<CheckProblem> problems = check_project(u8(tmp / "project.json"));
    if(!problems.empty())
        return vformat("the project has %d problem(s), the first: %s", static_cast<int>(problems.size()), problems[0].line().c_str());
    return "";
}

// A file copied a piece at a time, so that a stop of the runtime does not wait for a database of a gigabyte to reach
// a USB memory. False: stopped, or it could not be written (*why).
bool copy_file_in_pieces(const fs::path& from, const fs::path& to, const std::atomic<bool>* stop, std::string* why)
{
    std::ifstream in(from, std::ios::binary);
    if(!in) return true;                             // (gone meanwhile - the -wal of a database: nothing to copy)
    std::ofstream out(to, std::ios::binary | std::ios::trunc);
    std::vector<char> buf(1 << 20);
    while(out && in) {
        if(stop && *stop) return false;
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        if(in.gcount() > 0) out.write(buf.data(), in.gcount());
    }
    out.flush();
    if(out) return true;
    if(why) *why = "cannot write " + u8(to);
    return false;
}

bool copy_tree(const fs::path& from, const fs::path& to, const std::atomic<bool>* stop, std::string* why)
{
    std::error_code ec;
    if(!fs::exists(from, ec)) return true;
    fs::create_directories(to, ec);
    for(const auto& e : fs::directory_iterator(from, ec)) {
        // (the write-ahead files of a database that is open: the copy of the database itself is what counts)
        if(e.is_regular_file(ec)) { if(!copy_file_in_pieces(e.path(), to / e.path().filename(), stop, why)) return false; }
        else if(e.is_directory(ec)) { if(!copy_tree(e.path(), to / e.path().filename(), stop, why)) return false; }
    }
    return true;
}

} // namespace

namespace { std::string s_archive; }
#ifndef _WIN32
namespace { std::vector<UsbVolume> usb_volumes(int* rc_out = nullptr); }   // (below: lsblk)
#endif
void transfer_set_archive(const std::string& archive) { s_archive = archive; }
const std::string& transfer_archive() { return s_archive; }

std::vector<std::string> transfer_locations()
{
    std::vector<std::string> out;
    std::error_code ec;
    auto add = [&](const fs::path& p) {
        if(!fs::is_directory(p, ec)) return;
        const std::string s = u8(p);
        if(std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
    };
    if(const char* env = std::getenv("HML_TRANSFER_DIR"); env && *env) add(fs::u8path(env));
#ifdef _WIN32
    const DWORD drives = GetLogicalDrives();
    for(int i = 0; i < 26; i++) {
        if(!(drives & (1u << i))) continue;
        const char root[] = { static_cast<char>('A' + i), ':', '\\', '\0' };
        if(GetDriveTypeA(root) == DRIVE_REMOVABLE) add(fs::path(root));
    }
#else
    // What is mounted of the removable volumes (usb_volumes: a USB device or a card in a slot, never the disk the system
    // runs from). Listing the folders under /media and /mnt showed whatever was mounted there - an internal eMMC too.
    int rc = 0;
    const std::vector<UsbVolume> vols = usb_volumes(&rc);
    if(rc == 0) {
        for(const UsbVolume& v : vols) if(!v.mountpoint.empty()) add(fs::u8path(v.mountpoint));
        return out;
    }
    // (no lsblk - a system without util-linux: where desktops, udisks, an fstab or a udev rule usually mount)
    for(const char* base : { "/media", "/run/media", "/mnt" }) {
        for(const auto& e : fs::directory_iterator(base, ec)) {
            if(!e.is_directory(ec)) continue;
            bool has_sub = false;
            if(std::string(base) != "/mnt") {
                for(const auto& s : fs::directory_iterator(e.path(), ec)) if(s.is_directory(ec)) { add(s.path()); has_sub = true; }
            }
            if(!has_sub) add(e.path());
        }
    }
#endif
    return out;
}

namespace {
struct BlockDev { std::string path, pk, type, fstype, label, mountpoint, tran; bool rm = false, hotplug = false; };

void lsblk_flatten(const json& list, const std::string& parent, std::vector<BlockDev>& out)
{
    if(!list.is_array()) return;
    auto truth = [](const json& o, const char* key) {
        const json* v = jget(o, key);
        if(!v) return false;
        if(v->is_boolean()) return v->get<bool>();
        if(v->is_number()) return v->get<double>() != 0;
        return v->is_string() && (v->get<std::string>() == "1" || v->get<std::string>() == "true");
    };
    auto text = [](const json& o, const char* key) {
        const json* v = jget(o, key);
        return v && v->is_string() ? v->get<std::string>() : std::string();
    };
    for(const json& d : list) {
        if(!d.is_object()) continue;
        BlockDev b;
        b.path = text(d, "path");
        b.pk = text(d, "pkname");
        if(!b.pk.empty() && b.pk.rfind("/dev/", 0) != 0) b.pk = "/dev/" + b.pk;
        if(b.pk.empty()) b.pk = parent;
        b.type = text(d, "type");
        b.fstype = text(d, "fstype");
        b.label = text(d, "label");
        b.mountpoint = text(d, "mountpoint");
        b.tran = text(d, "tran");
        b.rm = truth(d, "rm");
        b.hotplug = truth(d, "hotplug");
        out.push_back(b);
        if(const json* c = jget(d, "children")) lsblk_flatten(*c, b.path, out);
    }
}

// Removable: a USB device, or a card in a slot (RM). An internal eMMC, NVMe or SATA disk is not, whatever its HOTPLUG says
// (a Raspberry Pi's own SD card and an eMMC say HOTPLUG 1); nor any disk the system runs from (/, /boot).
std::vector<UsbVolume> removable_volumes(const std::vector<BlockDev>& devs)
{
    std::map<std::string, const BlockDev*> by_path;
    for(const BlockDev& d : devs) by_path[d.path] = &d;
    auto root_of = [&](const BlockDev& d) {
        const BlockDev* r = &d;
        for(int i = 0; i < 8 && !r->pk.empty(); i++) { auto it = by_path.find(r->pk); if(it == by_path.end()) break; r = it->second; }
        return r;
    };
    std::set<std::string> system_disks;
    for(const BlockDev& d : devs)
        if(d.mountpoint == "/" || d.mountpoint == "/boot" || d.mountpoint.rfind("/boot/", 0) == 0) system_disks.insert(root_of(d)->path);
    std::vector<UsbVolume> out;
    for(const BlockDev& d : devs) {
        if(d.type != "part" && d.type != "disk") continue;
        if(d.fstype.empty() || d.fstype == "swap") continue;
        const BlockDev* root = root_of(d);
        if(system_disks.count(root->path)) continue;
        std::string tran = !d.tran.empty() ? d.tran : root->tran;
        if(tran.empty() && root->path.rfind("/dev/mmcblk", 0) == 0) tran = "mmc";
        if(tran.empty() && root->path.rfind("/dev/nvme", 0) == 0) tran = "nvme";
        const bool removable = tran == "usb" ? true : !tran.empty() ? (d.rm || root->rm) : (d.rm || d.hotplug || root->rm || root->hotplug);
        if(!removable) continue;
        // the device goes into a command line: nothing but what a device node is made of
        const bool plain = d.path.rfind("/dev/", 0) == 0 && d.path.size() <= 64 &&
                           d.path.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/_-") == std::string::npos &&
                           d.path.find("..") == std::string::npos;
        if(!plain) continue;
        UsbVolume v;
        v.device = d.path;
        v.fstype = d.fstype;
        v.label = d.label;
        v.mountpoint = d.mountpoint;
        out.push_back(std::move(v));
    }
    return out;
}

#ifndef _WIN32
std::string run(const std::string& cmd, int* rc)
{
    std::string out;
    FILE* p = popen((cmd + " 2>&1").c_str(), "r");
    if(!p) { if(rc) *rc = -1; return out; }
    char buf[512];
    while(size_t n = fread(buf, 1, sizeof(buf), p)) out.append(buf, n);
    const int st = pclose(p);
    if(rc) *rc = st;
    return out;
}
std::vector<UsbVolume> usb_volumes(int* rc_out)
{
    int rc = 0;
    const std::string text = run("lsblk -J -o PATH,PKNAME,RM,HOTPLUG,TRAN,TYPE,FSTYPE,LABEL,MOUNTPOINT", &rc);
    if(rc_out) *rc_out = rc;
    return rc == 0 ? transfer_parse_lsblk(text) : std::vector<UsbVolume>();
}
std::set<std::string>& usb_refused() { static std::set<std::string> s; return s; }    // could not be mounted: said once
std::set<std::string>& usb_ejected() { static std::set<std::string> s; return s; }    // taken out by the operator
#endif
} // namespace

std::vector<UsbVolume> transfer_parse_lsblk(const std::string& json_text)
{
    std::vector<BlockDev> devs;
    const json j = parse_json_bounded(json_text, 4u * 1024 * 1024);
    if(j.is_object()) if(const json* list = jget(j, "blockdevices")) lsblk_flatten(*list, "", devs);
    return removable_volumes(devs);
}

std::string transfer_mount_problem(const UsbVolume& v, const std::string& output)
{
    // (the label is what somebody wrote onto the memory: shown, but only its harmless characters)
    std::string label;
    for(char c : v.label) if(label.size() < 24 && (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == ' ' || (c & 0x80))) label += c;
    const std::string name = label.empty() ? v.device : "'" + label + "'";
    if(output.find("NotAuthorized") != std::string::npos)
        return "The USB memory " + name + " is there, but the runtime may not mount it (install tools/rpi/hml-usb.rules, see the README).";
    if(output.find("not found") != std::string::npos && output.find("udisksctl") != std::string::npos)
        return "The USB memory " + name + " is there but not mounted, and udisks2 is not installed to mount it.";
    std::string why;
    for(char c : output) if(why.size() < 160 && static_cast<unsigned char>(c) >= 0x20) why += c;
    return "The USB memory " + name + " cannot be mounted: " + why;
}

std::string transfer_mount_usb()
{
#ifdef _WIN32
    return "";
#else
    std::string problem;
    const std::vector<UsbVolume> vols = usb_volumes();
    // what was unplugged is forgotten: plugged in again it is mounted (and complained about) anew
    auto forget = [&](std::set<std::string>& set) {
        for(auto it = set.begin(); it != set.end();) {
            const bool there = std::any_of(vols.begin(), vols.end(), [&](const UsbVolume& v) { return v.device == *it; });
            it = there ? std::next(it) : set.erase(it);
        }
    };
    forget(usb_refused());
    forget(usb_ejected());
    for(const UsbVolume& v : vols) {
        if(!v.mountpoint.empty() || usb_refused().count(v.device) || usb_ejected().count(v.device)) continue;
        int rc = 0;
        const std::string out = run("udisksctl mount -b " + v.device + " --no-user-interaction", &rc);
        if(rc == 0) { HML_INFO("storage: mounted %s (%s)", v.device.c_str(), v.label.empty() ? v.fstype.c_str() : v.label.c_str()); continue; }
        usb_refused().insert(v.device);
        problem = transfer_mount_problem(v, out);
        HML_WARN("storage: %s", problem.c_str());
    }
    return problem;
#endif
}

std::string transfer_eject(const std::string& location)
{
    if(location.empty()) return "there is no location";
#ifdef _WIN32
    return "take the drive out with \"Safely Remove Hardware\" of Windows";
#else
    sync();
    for(const UsbVolume& v : usb_volumes()) {
        if(v.mountpoint != location) continue;
        int rc = 0;
        const std::string out = run("udisksctl unmount -b " + v.device + " --no-user-interaction", &rc);
        if(rc != 0) return out.substr(0, 160);
        usb_ejected().insert(v.device);
        HML_INFO("storage: unmounted %s", v.device.c_str());
        return "";
    }
    return "this location is not a removable drive (everything is written out; nothing was unmounted)";
#endif
}

std::vector<std::string> transfer_project_files(const std::string& location)
{
    std::vector<std::string> out;
    if(location.empty()) return out;
    std::error_code ec;
    const fs::path root = fs::u8path(location);
    for(const fs::path& dir : { root, root / "hml" }) {
        for(const auto& e : fs::directory_iterator(dir, ec)) {
            if(e.is_regular_file(ec) && is_project_archive(u8(e.path())) && e.path().filename().u8string().rfind(".", 0) != 0) out.push_back(u8(e.path()));
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string transfer_backup(const TransferTarget& t, const std::string& location, std::string* out, const std::atomic<bool>* stop)
{
    std::error_code ec;
    if(location.empty() || !fs::is_directory(fs::u8path(location), ec)) return "no place to write to";
    const std::string name = safe_name(t.name);
    // Written as "<name>-<time>.part" and given its name when all of it is there: a backup that was stopped on the way
    // (the runtime stopped, the USB memory was full) is not left looking like a whole one.
    const fs::path dir = fs::u8path(location) / "hml-backup" / (name + "-" + stamp());
    fs::path part = dir;
    part += ".part";
    fs::create_directories(part, ec);
    if(ec) return "cannot create " + u8(part) + ": " + ec.message();
    std::string err;
    auto give_up = [&](const std::string& why) { std::error_code rec; fs::remove_all(part, rec); return why; };
    if(!pack_project(fs::u8path(t.dir), part / (name + kProjectArchiveExt), &err)) return give_up("the project could not be written: " + err);
    if(!copy_tree(fs::u8path(t.dir) / "logs", part / "logs", stop, &err)) return give_up(err.empty() ? "stopped" : err);
    const fs::path local = fs::u8path(t.dir) / "project.local.json";
    if(fs::exists(local, ec)) fs::copy_file(local, part / "project.local.json", fs::copy_options::overwrite_existing, ec);
    fs::rename(part, dir, ec);
    if(ec) return give_up("cannot write " + u8(dir) + ": " + ec.message());
    if(out) *out = u8(dir);
    return "";
}

std::string transfer_install(const TransferTarget& t, const std::string& project_file)
{
    std::error_code ec;
    const fs::path file = fs::u8path(project_file);
    if(!fs::is_regular_file(file, ec)) return "the file is not there any more";
    const fs::path dir = fs::u8path(t.dir);
    const fs::path tmp = dir.parent_path() / (dir.filename().u8string() + ".incoming");
    std::string why = examine(t, file, tmp);
    fs::remove_all(tmp, ec);
    if(!why.empty()) return why;

    std::string err;
    const fs::path prev = previous_path(t);
    if(!t.archive.empty()) {
        // started from a project file: that file is what the next start unpacks
        const fs::path archive = fs::u8path(t.archive);
        fs::copy_file(archive, prev, fs::copy_options::overwrite_existing, ec);
        if(ec) return "the present project could not be kept: " + ec.message();
        const fs::path part = fs::u8path(t.archive + ".part");
        fs::copy_file(file, part, fs::copy_options::overwrite_existing, ec);
        if(ec) return "the file could not be copied: " + ec.message();
        fs::rename(part, archive, ec);
        if(ec) { fs::remove(part, ec); return "the project file could not be replaced"; }
        return "";
    }
    if(!pack_project(dir, prev, &err)) return "the present project could not be kept: " + err;

    // All or nothing: the new project is put together beside the present one (<dir>.incoming), with the device's own
    // files moved over (logs/, pki/, project.local.json), and the two folders swap places by renames. A power cut while
    // the files were written into the live folder left a project that did not load - and a runtime that did not start,
    // without even its system screens. Between the renames transfer_recover() finishes the swap at the next start.
    const fs::path in = dir.parent_path() / (dir.filename().u8string() + ".incoming");
    const fs::path old = dir.parent_path() / (dir.filename().u8string() + ".old");
    fs::remove_all(in, ec);
    fs::remove_all(old, ec);
    bool swapped = false;
    if(unpack_project(file, in, &err)) {
        bool moved = true;
        std::vector<std::pair<fs::path, fs::path>> back;          // (what was moved over, to move it back if it goes wrong)
        for(const auto& e : fs::directory_iterator(dir, ec)) {
            std::string name = e.path().filename().u8string();
            std::string low = name;
            for(char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if(low != "project.local.json" && low != "logs" && low != "pki") continue;
            std::error_code mec;
            fs::rename(e.path(), in / e.path().filename(), mec);
            if(mec) { moved = false; break; }                     // (Windows: an open database cannot move)
            back.emplace_back(in / e.path().filename(), e.path());
        }
        if(moved) {
            std::error_code r1, r2;
            fs::rename(dir, old, r1);
            if(!r1) fs::rename(in, dir, r2);
            if(!r1 && !r2) { swapped = true; fs::remove_all(old, ec); }
            else if(!r1) fs::rename(old, dir, r1);               // (put it back)
        }
        if(!swapped) for(const auto& [from, to] : back) { std::error_code b; fs::rename(from, to, b); }
    }
    fs::remove_all(in, ec);
    if(swapped) return "";
    // (where folders cannot be swapped: written into the live folder, as before)
    err.clear();
    if(!unpack_project(file, dir, &err)) {
        // (half written: put the old one back)
        std::string again;
        unpack_project(prev, dir, &again);
        return "the project could not be written: " + err;
    }
    return "";
}

std::string transfer_recover(const std::string& project_json)
{
    std::error_code ec;
    const fs::path dir = fs::u8path(project_json).parent_path();
    if(dir.empty()) return "";
    const fs::path in = dir.parent_path() / (dir.filename().u8string() + ".incoming");
    const fs::path old = dir.parent_path() / (dir.filename().u8string() + ".old");
    if(fs::exists(dir / "project.json", ec)) {
        // the swap was done (or never begun): what is left beside it goes
        if(fs::exists(old, ec)) fs::remove_all(old, ec);
        // A cut after the device's own files were moved into .incoming, before the swap: the live folder lacks them (users,
        // PINs, settings, the alarm history), and the next install removed .incoming with them. They go back.
        std::string back;
        if(fs::is_directory(in, ec)) {
            for(const char* name : { "project.local.json", "logs", "pki" }) {
                std::error_code mec;
                if(fs::exists(in / name, mec) && !fs::exists(dir / name, mec)) {
                    fs::rename(in / name, dir / name, mec);
                    if(!mec) back += std::string(back.empty() ? "" : ", ") + name;
                }
            }
            fs::remove_all(in, ec);
        }
        return back.empty() ? "" : "an install stopped by a power cut was undone - the device's own files are back (" + back + "): " + dir.u8string();
    }
    if(fs::exists(in / "project.json", ec) && fs::exists(old, ec)) {          // stopped between the two renames: finish it
        fs::rename(in, dir, ec);
        if(!ec) { fs::remove_all(old, ec); return "an install stopped by a power cut was finished: " + dir.u8string(); }
    }
    if(fs::exists(old / "project.json", ec)) {                                  // else: the project as it was before
        fs::rename(old, dir, ec);
        if(!ec) return "an install stopped by a power cut was undone: " + dir.u8string();
    }
    return "";
}

std::string transfer_capabilities(const TransferTarget& t, const std::string& project_file, ProjectCapabilities& out)
{
    std::error_code ec;
    const fs::path file = fs::u8path(project_file), dir = fs::u8path(t.dir);
    if(!fs::is_regular_file(file, ec)) return "the file is not there any more";
    const fs::path tmp = dir.parent_path() / (dir.filename().u8string() + ".peek");
    fs::remove_all(tmp, ec);
    std::string err;
    if(!unpack_project(file, tmp, &err)) { fs::remove_all(tmp, ec); return "not a project file: " + err; }
    const bool ok = project_capabilities_of(u8(tmp / "project.json"), out, &err);
    fs::remove_all(tmp, ec);
    return ok ? "" : err;
}

std::string transfer_previous(const TransferTarget& t)
{
    std::error_code ec;
    const fs::path prev = previous_path(t);
    return fs::is_regular_file(prev, ec) ? u8(prev) : "";
}

std::string transfer_rollback(const TransferTarget& t)
{
    std::error_code ec;
    const fs::path prev = previous_path(t);
    if(!fs::is_regular_file(prev, ec)) return "there is no previous project";
    std::string err;
    if(!t.archive.empty()) {
        const fs::path archive = fs::u8path(t.archive), swap = fs::u8path(t.archive + ".swap");
        fs::rename(archive, swap, ec);
        if(ec) return "the project file could not be replaced";
        fs::rename(prev, archive, ec);
        if(ec) { fs::rename(swap, archive, ec); return "the project file could not be replaced"; }
        fs::rename(swap, prev, ec);              // (so that the step can be undone again)
        return "";
    }
    const fs::path dir = fs::u8path(t.dir);
    const fs::path keep = dir.parent_path() / (dir.filename().u8string() + ".swap" + kProjectArchiveExt);
    if(!pack_project(dir, keep, &err)) return "the present project could not be kept: " + err;
    if(!unpack_project(prev, dir, &err)) { std::string again; unpack_project(keep, dir, &again); fs::remove(keep, ec); return "the previous project could not be written: " + err; }
    fs::rename(keep, prev, ec);
    return "";
}

} // namespace hml
