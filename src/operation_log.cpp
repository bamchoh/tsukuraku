#include "operation_log.hpp"
#include "deploy_service.hpp"
#include <algorithm>
#include <map>
#include <sstream>
#include <mutex>
#include <filesystem>
#include <fstream>
#include "lvgl.h"
#include "tag.hpp"
#include "ui.hpp"
#include "users.hpp"
#include "util.hpp"

namespace hml {
namespace {
constexpr int64_t kMergeMs = 1000;      // writes to the same tag closer than this are one operation
}

struct OperationLog::Impl {
    LogDb db{ "operation log", "operation", { { "user", "TEXT NOT NULL" }, { "screen", "TEXT NOT NULL" }, { "kind", "TEXT NOT NULL" },
                                               { "target", "TEXT NOT NULL" }, { "old_value", "TEXT" }, { "new_value", "TEXT" } } };
    Tag*        user_tag = nullptr;
    lv_timer_t* timer = nullptr;
    // a "write" waits here for a moment so that a burst on the same tag is stored as one row
    bool        has_pending = false;
    Operation   pending;
    int64_t     pending_last = 0;

    void commit()
    {
        if(!has_pending) return;
        has_pending = false;
        db.add(pending.ts_ms, { pending.user, pending.screen, pending.kind, pending.target, pending.old_value, pending.new_value });
    }
};

OperationLog::OperationLog() : impl_(std::make_unique<Impl>()) {}
OperationLog::~OperationLog() = default;

void OperationLog::clear()
{
    Impl& m = *impl_;
    m.commit();
    if(m.timer && lv_is_initialized()) lv_timer_delete(m.timer);
    m.timer = nullptr;
    m.user_tag = nullptr;
    m.db.close();
}

bool OperationLog::load(const json* section, const std::string& base_dir, bool read_only)
{
    Impl& m = *impl_;
    clear();
    LogDbConfig cfg = parse_log_config(section, base_dir, "logs/operation.db", 100000);
    // (events, not samples: written every second unless commit_s says otherwise - a kill lost 5 s of alarms and acks)
    if(!section || !section->is_object() || !jget(*section, "commit_s")) cfg.commit_s = 1;
    if(!section || !section->is_object()) return false;
    if(!m.db.open(cfg, read_only)) return false;
    if(read_only) return true;

    std::string ut = jstr(*section, "user_tag", "");
    if(!ut.empty()) {
        m.user_tag = tags().find(ut);
        if(!m.user_tag) HML_WARN("operation log: unknown user_tag '%s'", ut.c_str());
    }
    if(lv_is_initialized()) {
        m.timer = lv_timer_create([](lv_timer_t*) {
            Impl& i = *operation_log().impl_;
            if(i.has_pending && LogDb::now_ms() - i.pending_last >= kMergeMs) i.commit();
        }, 250, nullptr);
    }
    HML_INFO("operation log: recording to '%s'", cfg.path.c_str());
    return true;
}

bool OperationLog::enabled() const { return impl_->db.is_open() && !impl_->db.read_only(); }
LogDb& OperationLog::db() { return impl_->db; }

// Deploy (designers, runtimes, projects, local settings), SSH keys, remote viewing, users and PINs, refusals of the
// project: also into <the device's data folder>/security.log - a project without an "operation_log" (or one that took
// it out, which changes nothing a device asks about) left these with no trace but the console.
// (also what replaces the project from a USB memory or goes back to the one before, and a backup that holds the device's
// passwords - they were in the project's own log only)
static void security_record(const std::string& kind, const std::string& target, const std::string& old_value, const std::string& new_value)
{
    const bool user_change = kind == "user" && new_value != "login" && new_value.rfind("logout", 0) != 0 && new_value != "auto logout";
    const bool system = kind == "system" && (target == "refused from the project" || target == "install project" || target == "previous project" || target == "backup");
    if(kind != "deploy" && kind != "keys" && kind != "remote" && !user_change && !system) return;
    security_note(kind, target, old_value, new_value);
}

// ---- security.log
// The file holds 1 MB, and the 1 MB before it (security.log.1). What a project can cause as often as it likes - a script
// that asks for a refused export in a loop wrote 2 MB in seconds - must not push out what happened before:
//   - a field is cut at kNoteField bytes (the name of the refused file was as long as the script made it);
//   - the same line again within kNoteSameMs is counted, not written: the count follows when it is over ("+N the same");
//   - what a project causes (kind "project", and "refused from the project") gets kNoteProjectHour lines an hour and
//     kNoteProjectPeriod in kNotePeriodMs (30 days) - about 100 kB; what is left out is counted and said once an hour,
//     then once a day. The notes of the device itself (deploy, keys, users, remote) do not share that budget: a project
//     cannot silence them either.
//   - the budget is the device's, not one run's: it is kept next to the log (security.state) and read at the first
//     note after a start. Counted for each run, a project that made the runtime start again and again (the "restart"
//     action, a deploy, a power cycle) got its lines anew each time and pushed the history out after all.
namespace {
constexpr size_t  kNoteField = 256;
constexpr int64_t kNoteSameMs = 60 * 1000;
constexpr int64_t kHourMs = 3600 * 1000;
constexpr int     kNoteProjectHour = 10, kNoteProjectPeriod = 100;
constexpr int64_t kNotePeriodMs = 30LL * 24 * kHourMs;
constexpr size_t  kNoteSameMax = 256;       // lines remembered for "the same again"

struct NoteState {
    std::mutex mu;                          // (the deploy service writes from its own thread)
    struct Same { int64_t written = 0; int more = 0; };
    std::map<std::string, Same> same;       // the line without its time -> when it was written, how often it came again
    int64_t hour_start = 0, period_start = 0;
    int     hour_lines = 0, period_lines = 0;
    int     left_out = 0;                   // of the project: not written since the last word about it
    int64_t left_out_said = 0;
    std::string loaded_from;                // the folder whose security.state the numbers above were read from
};
NoteState& note_state() { static NoteState s; return s; }

// The budget over a restart: <the device's data folder>/security.state (a project cannot write there).
void note_budget_load(NoteState& s, const std::string& dir, int64_t now)
{
    if(s.loaded_from == dir) return;
    s.loaded_from = dir;
    s.hour_start = s.period_start = s.left_out_said = 0;
    s.hour_lines = s.period_lines = s.left_out = 0;
    std::ifstream f(std::filesystem::u8path(dir) / "security.state", std::ios::binary);
    if(!f) return;
    std::stringstream ss;
    ss << f.rdbuf();
    const json j = parse_json_bounded(ss.str(), 64 * 1024, false);
    // (damaged: nothing new is given - as if all had been used just now)
    if(!j.is_object()) { s.hour_lines = kNoteProjectHour; s.period_lines = kNoteProjectPeriod; s.hour_start = s.period_start = now; return; }
    s.hour_start = static_cast<int64_t>(jnum(j, "hour_start", 0));
    s.period_start = static_cast<int64_t>(jnum(j, "period_start", 0));
    s.left_out_said = static_cast<int64_t>(jnum(j, "left_out_said", 0));
    s.hour_lines = std::clamp(static_cast<int>(jnum(j, "hour_lines", 0)), 0, kNoteProjectHour);
    s.period_lines = std::clamp(static_cast<int>(jnum(j, "period_lines", 0)), 0, kNoteProjectPeriod);
    s.left_out = std::clamp(static_cast<int>(jnum(j, "left_out", 0)), 0, 1000000000);
}

void note_budget_save(const NoteState& s, const std::string& dir)
{
    const json j = { { "hour_start", s.hour_start }, { "hour_lines", s.hour_lines }, { "period_start", s.period_start }, { "period_lines", s.period_lines },
                     { "left_out", s.left_out }, { "left_out_said", s.left_out_said } };
    std::string err;
    write_file_atomic((std::filesystem::u8path(dir) / "security.state").u8string(), json_text(j) + "\n", &err, true);
}

std::string note_field(std::string s)
{
    for(char& c : s) if(c == '\t' || c == '\n' || c == '\r') c = ' ';
    if(s.size() <= kNoteField) return s;
    size_t cut = kNoteField;
    while(cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) cut--;     // not inside a UTF-8 character
    return s.substr(0, cut) + "...";
}

void note_write(const std::string& dir, int64_t now, const std::string& line)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    // (the folder is made by the first key or designer: a device that never had one kept no security.log at all)
    fs::create_directories(fs::u8path(dir), ec);
    const fs::path p = fs::u8path(dir) / "security.log";
    if(fs::file_size(p, ec) > 1024 * 1024 && !ec) { fs::remove(fs::u8path(dir) / "security.log.1", ec); fs::rename(p, fs::u8path(dir) / "security.log.1", ec); }
    std::ofstream f(p, std::ios::binary | std::ios::app);
    if(f) f << LogDb::format_time(now) << '\t' << line << '\n';
}

// True when a line the project caused may be written now (and counts it); false: it is counted as left out.
bool note_project_budget(NoteState& s, int64_t now)
{
    if(now - s.hour_start >= kHourMs || now < s.hour_start) { s.hour_start = now; s.hour_lines = 0; }
    if(now - s.period_start >= kNotePeriodMs) { s.period_start = now; s.period_lines = 0; }
    else if(now < s.period_start) s.period_start = now;          // (the clock was set back: the lines used stay used)
    if(s.hour_lines < kNoteProjectHour && s.period_lines < kNoteProjectPeriod) {
        s.hour_lines++;
        s.period_lines++;
        note_budget_save(s, s.loaded_from);
        return true;
    }
    s.left_out++;
    return false;
}
} // namespace

void security_note_at(int64_t now, const std::string& kind, const std::string& target, const std::string& old_value, const std::string& new_value)
{
    NoteState& s = note_state();
    std::lock_guard<std::mutex> lock(s.mu);
    const std::string dir = deploy_service().data_dir();
    if(dir.empty()) return;
    note_budget_load(s, dir, now);
    const bool from_project = kind == "project" || (kind == "system" && target == "refused from the project");
    const std::string line = note_field(kind) + '\t' + note_field(target) + '\t' + note_field(old_value) + '\t' + note_field(new_value)
                           + '\t' + note_field(users().enabled() ? users().name() : std::string());

    // what was counted and can be said now: lines that came again, and what of the project was left out
    for(auto it = s.same.begin(); it != s.same.end();) {
        if(now - it->second.written < kNoteSameMs && now >= it->second.written) { ++it; continue; }
        if(it->second.more > 0 && it->first != line) {
            const bool theirs = it->first.rfind("project\t", 0) == 0 || it->first.rfind("system\trefused from the project\t", 0) == 0;
            if(!theirs || note_project_budget(s, now))
                note_write(dir, now, it->first + "\t+" + std::to_string(it->second.more) + " the same since " + LogDb::format_time(it->second.written));
        }
        if(it->first == line) ++it;                              // (handled below, with its count)
        else it = s.same.erase(it);
    }
    // (once an hour while the run still has lines, then once a day: this line is not part of the budget)
    if(s.left_out > 0 && (now - s.left_out_said >= (s.period_lines < kNoteProjectPeriod ? kHourMs : 24 * kHourMs) || now < s.left_out_said)) {
        note_write(dir, now, "project\tnot noted\t\t" + std::to_string(s.left_out) + " more refusals of the project (at most " + std::to_string(kNoteProjectHour)
                                 + " an hour and " + std::to_string(kNoteProjectPeriod) + " in 30 days are noted)\t");
        s.left_out = 0;
        s.left_out_said = now;
        note_budget_save(s, dir);
    }

    auto it = s.same.find(line);
    if(it != s.same.end() && now - it->second.written < kNoteSameMs && now >= it->second.written) { it->second.more++; return; }
    if(from_project && !note_project_budget(s, now)) return;
    const int more = it != s.same.end() ? it->second.more : 0;
    note_write(dir, now, more > 0 ? line + "\t+" + std::to_string(more) + " the same since " + LogDb::format_time(it->second.written) : line);
    if(it == s.same.end() && s.same.size() >= kNoteSameMax) return;      // (too many different lines to remember: written each time)
    s.same[line] = { now, 0 };
}

void security_note(const std::string& kind, const std::string& target, const std::string& old_value, const std::string& new_value)
{
    security_note_at(LogDb::now_ms(), kind, target, old_value, new_value);
}

void security_note_reset()
{
    NoteState& s = note_state();
    std::lock_guard<std::mutex> lock(s.mu);
    s.same.clear();
    s.hour_start = s.period_start = s.left_out_said = 0;
    s.hour_lines = s.period_lines = s.left_out = 0;
    s.loaded_from.clear();                                       // (read again from the folder of the next note)
}

void OperationLog::record(const std::string& kind, const std::string& target, const std::string& old_value, const std::string& new_value)
{
    Impl& m = *impl_;
    security_record(kind, target, old_value, new_value);
    if(!enabled()) return;
    const int64_t now = LogDb::now_ms();
    const bool write = kind == "write";
    // Merged: a burst of writes of one tag (a slider dragged, + held) - the first old value and the last new one. Only
    // rows of the same outcome: written with written, a refusal with the same refusal. A value that reached the PLC is
    // never hidden in a "(not written: ...)" row, nor a refusal in a written one (#452 reg5 P6).
    auto refusal = [](const std::string& v) { return v.rfind("(not written: ", 0) == 0; };
    const bool same_outcome = refusal(new_value) ? m.pending.new_value == new_value : !refusal(m.pending.new_value);
    if(write && m.has_pending && m.pending.kind == kind && m.pending.target == target && now - m.pending_last < kMergeMs && same_outcome) {
        m.pending.new_value = new_value;
        m.pending_last = now;
        return;
    }
    m.commit();
    Operation op;
    op.ts_ms = now;
    // with user management: who is logged in; otherwise the project's "user_tag"
    op.user = users().enabled() ? users().name() : m.user_tag ? m.user_tag->get().format() : std::string();
    op.screen = ui().current_screen().value_or("");
    op.kind = kind;
    op.target = target;
    op.old_value = old_value;
    op.new_value = new_value;
    m.pending = std::move(op);
    m.pending_last = now;
    m.has_pending = true;
    if(!write) m.commit();              // only writes are merged
}

std::vector<Operation> OperationLog::query(int limit, bool newest_first)
{
    impl_->commit();
    std::vector<Operation> out;
    for(const LogRow& r : impl_->db.query("", {}, limit, newest_first)) {
        out.push_back({ r[1].i, r[2].s, r[3].s, r[4].s, r[5].s, r[6].str(), r[7].str() });
    }
    return out;
}

LogExport OperationLog::export_job(std::string path)
{
    impl_->commit();                    // (a write that still waits to be merged with the next one)
    if(path.empty() && impl_->db.is_open()) path = impl_->db.export_path("operation-log");
    return impl_->db.export_job(path, { "time", "user", "screen", "kind", "target", "old_value", "new_value", "utc_offset" }, [](const LogRow& r, std::vector<std::string>& cells) {
        if(r.size() < 8) return;        // id, ts, user, screen, kind, target, old, new
        cells = { LogDb::format_time(r[1].i), r[2].s, r[3].s, r[4].s, r[5].s, r[6].str(), r[7].str(), LogDb::utc_offset(r[1].i) };
    });
}

int64_t OperationLog::export_csv(std::string path)
{
    if(!impl_->db.is_open()) { HML_ERROR("operation log: export failed: the operation log is not enabled"); return -1; }
    std::string why;
    const int64_t n = export_job(std::move(path))(nullptr, &why);
    if(n < 0) HML_ERROR("operation log: export failed: %s", why.c_str());
    return n;
}

OperationLog& operation_log()
{
    static OperationLog instance;
    return instance;
}

} // namespace hml
