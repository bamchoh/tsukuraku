// HML Designer host: writing files so that a stop in the middle - a crash, a kill, the power - leaves each file
// whole: either as it was or as it was meant to be, never empty or cut (review 5, FR3: write_text truncated the file
// and wrote into it; a kill at that moment left project.json or a screen empty).
//
//   write_text         one file: the text goes into a temporary file next to it, is flushed to the disk, and takes the
//                      file's place in one step (the file's permissions stay)
//   save_files         the files of one Save, as a set: all of them are written beside their files first, then a note
//                      (.hmlsave) says "everything is there", then each takes its place, then the note goes
//   finish_interrupted_save   what a designer does when it finds what a stopped Save left: with the note, the Save is
//                      completed (every new file is there); without it, the new files are dropped - the set is the old
//                      one. Never half of each.
#include "host.hpp"
#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace designer_host {

namespace {

const char* const kTempSuffix = ".hmlsave";       // "<file>.hmlsave": the new content of <file>, not yet in its place
const char* const kNote = ".hmlsave";             // in the project's folder: the files of a Save that only has to be completed

fs::path temp_of(const fs::path& p) { fs::path t = p; t += kTempSuffix; return t; }

// The whole text in a new file, on the disk (not only in the system's cache) when this returns true.
bool write_flushed(const fs::path& p, const std::string& text, const fs::path& like)
{
#ifdef _WIN32
    (void)like;
    HANDLE h = CreateFileW(p.wstring().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if(h == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    for(size_t done = 0; ok && done < text.size();) {
        DWORD n = 0;
        const DWORD want = static_cast<DWORD>(std::min<size_t>(text.size() - done, 1u << 20));
        ok = WriteFile(h, text.data() + done, want, &n, nullptr) && n > 0;
        done += n;
    }
    ok = ok && FlushFileBuffers(h);
    CloseHandle(h);
    if(!ok) DeleteFileW(p.wstring().c_str());
    return ok;
#else
    // (the permissions of the file it will replace; a new file: as the user's umask gives them)
    struct stat st{};
    const bool had = ::stat(like.c_str(), &st) == 0;
    const int fd = ::open(p.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if(fd < 0) return false;
    if(had) ::fchmod(fd, st.st_mode & 07777);
    bool ok = true;
    for(size_t done = 0; ok && done < text.size();) {
        const ssize_t n = ::write(fd, text.data() + done, text.size() - done);
        if(n <= 0) ok = false; else done += static_cast<size_t>(n);
    }
    ok = ok && ::fsync(fd) == 0;
    ::close(fd);
    if(!ok) ::unlink(p.c_str());
    return ok;
#endif
}

// `tmp` takes the place of `target` in one step. The target's permissions (its ACL on Windows) stay; a target that is
// held by another program for a moment (a virus scanner, an indexer) is tried again.
bool replace_file(const fs::path& tmp, const fs::path& target)
{
#ifdef _WIN32
    const std::wstring from = tmp.wstring(), to = target.wstring();
    for(int attempt = 0; attempt < 12; attempt++) {
        if(ReplaceFileW(to.c_str(), from.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr)) return true;
        DWORD e = GetLastError();
        if(e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) {         // no file there yet: moved into its place
            if(MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
            e = GetLastError();
        }
        if(e != ERROR_SHARING_VIOLATION && e != ERROR_LOCK_VIOLATION && e != ERROR_ACCESS_DENIED && e != ERROR_UNABLE_TO_REMOVE_REPLACED) return false;
        if(GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES && (GetFileAttributesW(to.c_str()) & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY))) return false;
        Sleep(static_cast<DWORD>(25 * (attempt + 1)));
    }
    return false;
#else
    if(::rename(tmp.c_str(), target.c_str()) != 0) return false;
    // (the new name is on the disk as well)
    const fs::path dir = target.has_parent_path() ? target.parent_path() : fs::path(".");
    const int fd = ::open(dir.c_str(), O_RDONLY);
    if(fd >= 0) { ::fsync(fd); ::close(fd); }
    return true;
#endif
}

bool ends_with(const std::string& s, const char* tail)
{
    const size_t n = std::strlen(tail);
    return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
}

// The new files a stopped Save left in a project's folder ("<file>.hmlsave"), wherever its screens are; not in logs/,
// .git/ or assets/ (the designer writes no file there this way)
std::vector<fs::path> stray_temps(const fs::path& dir)
{
    std::vector<fs::path> out;
    std::error_code ec;
    for(auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const std::string name = ustr(it->path().filename());
        if(it->is_directory(ec)) {
            if(it.depth() == 0 && (name == "logs" || name == ".git" || name == "assets")) it.disable_recursion_pending();
            continue;
        }
        if(name != kNote && ends_with(name, kTempSuffix)) out.push_back(it->path());
    }
    return out;
}

} // namespace

bool write_text(const fs::path& p, const std::string& text)
{
    std::error_code ec;
    if(p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p;
    tmp += ".tmp";
    if(!write_flushed(tmp, text, p)) return false;
    if(replace_file(tmp, p)) return true;
    fs::remove(tmp, ec);
    return false;
}

// The text as the file it replaces was written: with the mark at its start (UTF-8 BOM) when the old file has one, with
// CR LF at the ends of the lines when the old file has them (a file kept in Git with CR LF, or made by an editor on
// Windows, stayed "changed in every line" after one Save).
std::string keep_form(const std::string& old, std::string text)
{
    static const char bom[] = "\xEF\xBB\xBF";
    const bool old_bom = old.compare(0, 3, bom) == 0;
    const size_t nl = old.find('\n');
    const bool crlf = nl != std::string::npos && nl > 0 && old[nl - 1] == '\r';
    if(crlf && text.find("\r\n") == std::string::npos) {
        std::string out;
        out.reserve(text.size() + text.size() / 20);
        for(char c : text) { if(c == '\n') out += '\r'; out += c; }
        text.swap(out);
    }
    if(old_bom && text.compare(0, 3, bom) != 0) text.insert(0, bom);
    return text;
}

std::string finish_interrupted_save(const fs::path& dir, bool complete)
{
    std::error_code ec;
    const fs::path note = dir / kNote;
    bool had_note = false, done = false;
    if(fs::is_regular_file(note, ec)) {
        had_note = true;
        bool ok = false;
        const json j = json::parse(read_text(note, &ok), nullptr, false);
        if(complete && ok && j.is_object() && j.contains("files") && j["files"].is_array()) {
            bool all = true;
            for(const auto& f : j["files"]) {
                if(!f.is_string() || !hml::project_rel_path(f.get<std::string>())) continue;
                const fs::path target = dir / upath(f.get<std::string>()), tmp = temp_of(target);
                if(!fs::exists(tmp, ec)) continue;                       // (already in its place)
                if(!replace_file(tmp, target)) all = false;
            }
            if(!all) return "failed";                                    // (the note stays: tried again)
            done = true;
        }
        fs::remove(note, ec);
    }
    // what is left now belongs to a Save that had not written everything: the files are as before it
    bool dropped = false;
    for(const fs::path& t : stray_temps(dir)) { fs::remove(t, ec); dropped = true; }
    fs::remove(dir / (std::string(kNote) + ".tmp"), ec);
    return done ? "completed" : (dropped || had_note) ? "discarded" : "";
}

// (a path Windows does not take without a special form: the reason it gives is "the path was not found")
std::string too_long(const fs::path& p)
{
#ifdef _WIN32
    const size_t n = p.wstring().size();
    if(n >= MAX_PATH) return " (the path is too long: " + std::to_string(n) + " characters, Windows takes 259)";
#else
    (void)p;
#endif
    return {};
}

std::string save_files(const fs::path& dir, const std::vector<std::pair<std::string, std::string>>& files, int* written, int stop_after, bool* half)
{
    std::error_code ec;
    if(written) *written = 0;
    if(half) *half = false;
    // (a Save that was stopped before: completed or dropped first, so that its files are not mixed with this one's)
    if(fs::exists(dir / kNote, ec) && finish_interrupted_save(dir, true) == "failed") {
        if(half) *half = true;                    // (its note stays: the folder holds a Save that is not complete)
        return "cannot complete the save that was interrupted before (a file is in use?)";
    }

    struct Item { std::string rel; fs::path target, tmp; std::string text; };
    std::vector<Item> plan;
    for(const auto& [rel, text] : files) {
        Item it{ rel, dir / upath(rel), {}, {} };
        it.tmp = temp_of(it.target);
        bool had = false;
        const std::string old = read_text(it.target, &had);
        it.text = had ? keep_form(old, text) : text;
        if(had && old == it.text) continue;                               // nothing to write: the file stays untouched
        plan.push_back(std::move(it));
    }
    // project.json last: it names the screens (a reader that comes in between finds the screens it names)
    std::stable_sort(plan.begin(), plan.end(), [](const Item& a, const Item& b) { return a.rel != "project.json" && b.rel == "project.json"; });
    if(plan.empty()) return "";

    // 0. a file that cannot be replaced (read-only) is found before anything is changed
    for(const Item& it : plan) {
        const fs::file_status st = fs::status(it.target, ec);
        if(ec || !fs::exists(st)) continue;
        if(!fs::is_regular_file(st) || (st.permissions() & fs::perms::owner_write) == fs::perms::none)
            return "cannot write: " + ustr(it.target) + " (read-only; nothing was changed)";
    }
    // 1. every new content beside its file. A failure here changes nothing.
    for(size_t i = 0; i < plan.size(); i++) {
        if(plan[i].target.has_parent_path()) fs::create_directories(plan[i].target.parent_path(), ec);
        if(!write_flushed(plan[i].tmp, plan[i].text, plan[i].target)) {
            for(size_t k = 0; k < i; k++) fs::remove(plan[k].tmp, ec);
            return "cannot write: " + ustr(plan[i].target) + too_long(plan[i].tmp) + " (nothing was changed)";
        }
    }
    if(stop_after == 1) return "stopped";
    // 2. the note: from here on the Save is completed, by this run or by the next designer that opens the project
    if(plan.size() > 1) {
        json names = json::array();
        for(const Item& it : plan) names.push_back(it.rel);
        if(!write_text(dir / kNote, json{ { "files", names } }.dump(-1, ' ', false, json::error_handler_t::replace) + "\n")) {
            for(const Item& it : plan) fs::remove(it.tmp, ec);
            return "cannot write into " + ustr(dir) + " (nothing was changed)";
        }
    }
    if(stop_after == 2) return "stopped";
    // 3. each takes its place
    std::string failed;
    for(size_t i = 0; i < plan.size(); i++) {
        if(replace_file(plan[i].tmp, plan[i].target)) { if(written) ++*written; }
        else failed += ustr(plan[i].target) + " ";
        if(stop_after == 3) return "stopped";
    }
    if(!failed.empty()) {
        // (one file alone: nothing else was changed, its new content is dropped. Several: the note stays, and the
        // next Save - or opening the project - completes the set)
        if(plan.size() == 1) fs::remove(plan[0].tmp, ec);
        else if(half) *half = true;
        return "cannot write: " + failed + (plan.size() > 1 ? "(in use by another program? Save again to complete it)" : "");
    }
    if(plan.size() > 1) fs::remove(dir / kNote, ec);
    return "";
}

// Replace `archive` (a project file) by `packed`, which was written next to it: flushed first, then in one step.
bool replace_flushed(const fs::path& packed, const fs::path& archive)
{
#ifdef _WIN32
    HANDLE h = CreateFileW(packed.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if(h == INVALID_HANDLE_VALUE) return false;
    const bool ok = FlushFileBuffers(h) != 0;
    CloseHandle(h);
    if(!ok) return false;
#else
    const int fd = ::open(packed.c_str(), O_RDONLY);
    if(fd < 0) return false;
    const bool ok = ::fsync(fd) == 0;
    ::close(fd);
    if(!ok) return false;
#endif
    return replace_file(packed, archive);
}

} // namespace designer_host
