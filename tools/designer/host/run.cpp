// HML Designer host: processes. Running a program and capturing what it prints (run_capture:
// hml_runtime, ssh, scp, git ...), and hml_runtime on this PC: the one started by "Run" with its
// log, the preview of a screen, what a project can do (capabilities).
#include "host.hpp"

namespace designer_host {

// ---------------------------------------------------------------- processes

// (the command line of a program on Windows: quote_arg in util.cpp)

// Run a program, capture stdout+stderr, kill it after timeout_ms. Extra environment variables
// are set in our own environment for the duration of the call (the child inherits them).
ProcResult run_capture(const fs::path& exe, const std::vector<std::string>& args,
                       const std::vector<std::pair<std::string, std::string>>& env, const fs::path& cwd, int timeout_ms)
{
    ProcResult r;
#ifdef _WIN32
    for(const auto& kv : env) SetEnvironmentVariableW(widen(kv.first).c_str(), widen(kv.second).c_str());
    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
    HANDLE rd = nullptr, wr = nullptr;
    if(!CreatePipe(&rd, &wr, &sa, 0)) { r.error = "CreatePipe failed"; return r; }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = nullptr;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = quote_arg(ustr(exe));
    for(const auto& a : args) cmd += L" " + quote_arg(a);
    std::wstring wcwd = cwd.empty() ? L"" : cwd.wstring();
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                             wcwd.empty() ? nullptr : wcwd.c_str(), &si, &pi);
    CloseHandle(wr);
    for(const auto& kv : env) SetEnvironmentVariableW(widen(kv.first).c_str(), nullptr);
    if(!ok) { CloseHandle(rd); r.error = "cannot start " + ustr(exe) + " (error " + std::to_string(GetLastError()) + ")"; return r; }
    std::atomic<bool> done{ false };
    std::thread watchdog([&] {
        if(WaitForSingleObject(pi.hProcess, static_cast<DWORD>(timeout_ms)) == WAIT_TIMEOUT && !done) { r.timed_out = true; TerminateProcess(pi.hProcess, 9); }
    });
    char buf[4096];
    DWORD n = 0;
    while(ReadFile(rd, buf, sizeof(buf), &n, nullptr) && n > 0) r.output.append(buf, n);
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    done = true;
    watchdog.join();
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    r.code = static_cast<int>(code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
#else
    for(const auto& kv : env) setenv(kv.first.c_str(), kv.second.c_str(), 1);
    int fds[2];
    if(pipe(fds) != 0) { r.error = "pipe failed"; return r; }
    std::vector<std::string> argv_s;
    argv_s.push_back(ustr(exe));
    for(const auto& a : args) argv_s.push_back(a);
    std::vector<char*> argv;
    for(auto& s : argv_s) argv.push_back(s.data());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
    posix_spawn_file_actions_adddup2(&fa, fds[1], 2);
    posix_spawn_file_actions_addclose(&fa, fds[0]);
    if(!cwd.empty()) posix_spawn_file_actions_addchdir_np(&fa, cwd.c_str());
    pid_t pid = 0;
    int rc = posix_spawnp(&pid, argv[0], &fa, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    close(fds[1]);
    for(const auto& kv : env) unsetenv(kv.first.c_str());
    if(rc != 0) { close(fds[0]); r.error = "cannot start " + ustr(exe) + ": " + std::strerror(rc); return r; }
    std::atomic<bool> done{ false };
    std::thread watchdog([&] {
        for(int t = 0; t < timeout_ms && !done; t += 50) usleep(50000);
        if(!done) { r.timed_out = true; kill(pid, SIGKILL); }
    });
    char buf[4096];
    ssize_t n;
    while((n = read(fds[0], buf, sizeof(buf))) > 0) r.output.append(buf, static_cast<size_t>(n));
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    done = true;
    watchdog.join();
    r.code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
    return r;
}

std::shared_ptr<RunSession> start_run(const fs::path& exe, const std::vector<std::string>& args, const fs::path& cwd, std::string* err)
{
    auto run = std::make_shared<RunSession>();
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
    HANDLE rd = nullptr, wr = nullptr;
    if(!CreatePipe(&rd, &wr, &sa, 0)) { if(err) *err = "CreatePipe failed"; return nullptr; }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = nullptr;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = quote_arg(ustr(exe));
    for(const auto& a : args) cmd += L" " + quote_arg(a);
    std::wstring wcwd = cwd.wstring();
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, wcwd.empty() ? nullptr : wcwd.c_str(), &si, &pi);
    DWORD e = GetLastError();
    CloseHandle(wr);
    if(!ok) { CloseHandle(rd); if(err) *err = "cannot start " + ustr(exe) + " (error " + std::to_string(e) + ")"; return nullptr; }
    CloseHandle(pi.hThread);
    run->proc = pi.hProcess;
    run->pid = pi.dwProcessId;
    run->running = true;
    std::thread([run, rd] {
        char buf[4096];
        DWORD n = 0;
        while(ReadFile(rd, buf, sizeof(buf), &n, nullptr) && n > 0) run->append(buf, n);
        CloseHandle(rd);
        WaitForSingleObject(run->proc, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(run->proc, &code);
        std::lock_guard<std::mutex> lk(run->m);
        CloseHandle(run->proc);
        run->proc = nullptr;
        run->code = static_cast<int>(code);
        run->running = false;
    }).detach();
#else
    int fds[2];
    if(pipe(fds) != 0) { if(err) *err = "pipe failed"; return nullptr; }
    pid_t pid = fork();
    if(pid < 0) { close(fds[0]); close(fds[1]); if(err) *err = "fork failed"; return nullptr; }
    if(pid == 0) {
        setsid();
        signal(SIGPIPE, SIG_IGN);                 // the designer may be closed first: the HMI keeps running
        dup2(fds[1], 1); dup2(fds[1], 2);
        close(fds[0]); close(fds[1]);
        if(!cwd.empty()) { if(chdir(cwd.c_str()) != 0) _exit(127); }
        std::vector<std::string> argv_s;
        argv_s.push_back(ustr(exe));
        for(const auto& a : args) argv_s.push_back(a);
        std::vector<char*> argv;
        for(auto& s : argv_s) argv.push_back(s.data());
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    close(fds[1]);
    run->pid = pid;
    run->running = true;
    const int rd = fds[0];
    std::thread([run, rd] {
        char buf[4096];
        ssize_t n;
        while((n = read(rd, buf, sizeof(buf))) > 0) run->append(buf, static_cast<size_t>(n));
        close(rd);
        int status = 0;
        waitpid(run->pid, &status, 0);
        std::lock_guard<std::mutex> lk(run->m);
        run->code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        run->running = false;
    }).detach();
#endif
    return run;
}

namespace {

#ifdef _WIN32
BOOL CALLBACK close_windows_of(HWND h, LPARAM pid)
{
    DWORD p = 0;
    GetWindowThreadProcessId(h, &p);
    if(p == static_cast<DWORD>(pid)) PostMessageW(h, WM_CLOSE, 0, 0);
    return TRUE;
}
#endif

} // namespace

// Ask the runtime to quit (as closing its window does), end it if it has not after two seconds.
void stop_run(const std::shared_ptr<RunSession>& run)
{
    if(!run || !run->is_running()) return;
#ifdef _WIN32
    EnumWindows(close_windows_of, static_cast<LPARAM>(run->pid));
#else
    kill(run->pid, SIGTERM);
#endif
    for(int i = 0; i < 40 && run->is_running(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::lock_guard<std::mutex> lk(run->m);
    if(!run->running) return;
#ifdef _WIN32
    if(run->proc) TerminateProcess(run->proc, 1);
#else
    kill(run->pid, SIGKILL);
#endif
}

#ifndef _WIN32
bool launch_detached(const fs::path& exe, const std::vector<std::string>& args, const fs::path& cwd, std::string* err)
{
    pid_t pid = fork();
    if(pid < 0) { if(err) *err = "fork failed"; return false; }
    if(pid == 0) {
        setsid();
        if(!cwd.empty()) { if(chdir(cwd.c_str()) != 0) _exit(127); }
        std::vector<std::string> argv_s;
        argv_s.push_back(ustr(exe));
        for(const auto& a : args) argv_s.push_back(a);
        std::vector<char*> argv;
        for(auto& s : argv_s) argv.push_back(s.data());
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    return true;
}
#endif

json Host::launch(const std::string& project)
{
    if(runtime.empty()) return err("hml_runtime not found");
    fs::path p = upath(project);
    std::string e;
    stop_run(session);
    std::shared_ptr<RunSession> r = start_run(runtime, { ustr(p) }, p.parent_path(), &e);
    if(!r) return err(e);
    session = r;
    return json{ { "ok", true }, { "run", ++run_id } };
}
// The output of the runtime from offset `from` on, whole lines only while it runs.
json Host::run_log(size_t from)
{
    json j{ { "ok", true }, { "run", run_id }, { "running", false }, { "code", 0 }, { "text", "" }, { "next", 0 } };
    if(!session) return j;
    std::lock_guard<std::mutex> lk(session->m);
    size_t end = session->text.size();
    if(session->running) { size_t nl = session->text.rfind('\n'); end = nl == std::string::npos ? 0 : nl + 1; }
    const size_t start = from > session->base ? std::min(from - session->base, end) : 0;
    j["text"] = session->text.substr(start, end - start);
    j["next"] = session->base + end;
    j["skipped"] = from < session->base;
    j["running"] = session->running;
    j["code"] = session->code;
    return j;
}
json Host::run_stop()
{
    stop_run(session);
    return json{ { "ok", true } };
}

// runs on a worker thread; resolves the promise on the UI thread
// The picture is the runtime's own (--check --render, as the golden renders): the tags have their init values, or the
// values tried in the designer (--set); nothing connects to a device and nothing runs (it started the project for a
// second, and could not show a value tried: a tag of a PLC takes none before its driver has read it).
void Host::preview_async(const std::string& id, const std::string& project, const std::string& screen, const std::vector<std::string>& sets)
{
    fs::path rt = runtime, proj = upath(project);
    int seq = ++preview_seq;
    std::thread([this, id, rt, proj, screen, seq, sets] {
        json res;
        if(rt.empty()) res = err("hml_runtime not found");
        else {
            std::error_code ec;
            fs::path bmp = fs::temp_directory_path(ec) / ("hml_preview_" + std::to_string(seq) + ".png");
            fs::remove(bmp, ec);
            std::vector<std::string> args{ ustr(proj), "--check", "--render", screen + "," + bmp.generic_u8string() };
            for(const std::string& s : sets) { args.push_back("--set"); args.push_back(s); }
            ProcResult pr = run_capture(rt, args, { { "SDL_VIDEODRIVER", "dummy" } }, proj.parent_path(), 15000);
            bool ok = false;
            std::string data = read_text(bmp, &ok);
            fs::remove(bmp, ec);
            if(!pr.error.empty()) res = err(pr.error);
            else if(!ok || data.empty()) res = err(pr.timed_out ? "runtime did not exit (timeout)" : "no screenshot produced (exit code " + std::to_string(pr.code) + ")");
            else res = json{ { "ok", true }, { "image", "data:image/png;base64," + base64(data) } };
            res["log"] = pr.output;
        }
        std::string dump = res.dump(-1, ' ', false, json::error_handler_t::replace);   // (the log of the runtime may hold bytes that are not UTF-8)
        w->dispatch([this, id, dump] { w->resolve(id, 0, dump); });
    }).detach();
}

// The usability check (#368): the runtime builds and lays out every screen of the saved project, in every language, and
// says where it is hard to press or to read. 30 s at most (a big project takes a second or two).
json Host::usability(const std::string& project, unsigned gen)
{
    if(runtime.empty()) return err("hml_runtime not found");
    const fs::path proj = upath(project);
    ProcResult pr = run_capture(runtime, { ustr(proj), "--check", "--usability", "--json" }, {}, proj.parent_path(), 30000);
    if(gen != usability_gen.load()) return json{ { "ok", false }, { "stale", true } };
    if(!pr.error.empty()) return err(pr.error);
    json j = json::parse(pr.output, nullptr, false, true);
    if(!j.is_object()) return err("hml_runtime gave no answer (" + std::to_string(pr.code) + ")");
    if(!j.contains("usability") || !j["usability"].is_object()) return err("this hml_runtime has no usability check (it is older than the designer)");
    json out = j["usability"];
    out["ok"] = true;
    return out;
}

// What a project can do beyond drawing screens (hml_runtime --capabilities-json): asked
// before a project that came from somewhere else is run on this PC.
json Host::capabilities(const std::string& project)
{
    if(runtime.empty()) return err("hml_runtime not found");
    const fs::path proj = upath(project);
    ProcResult pr = run_capture(runtime, { ustr(proj), "--capabilities-json" }, {}, proj.parent_path(), 15000);
    if(!pr.error.empty()) return err(pr.error);
    json j = json::parse(pr.output, nullptr, false, true);
    if(pr.code != 0 || !j.is_object() || !j.contains("fingerprint")) return err("this hml_runtime cannot tell what a project can do (it is older than the designer)");
    j["ok"] = true;
    return j;
}

} // namespace designer_host
