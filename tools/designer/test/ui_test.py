"""UI tests of the designer (Windows): starts the built designer on a throw-away copy of
projects/demo, runs ui_tests.js inside its page over the Chrome DevTools Protocol (WebView2
remote debugging) and reports. Exit code 0 = all passed, 1 = a test failed, 2 = the tests could
not be run (no designer, the page did not come up, the time limit).

usage: python -I tools/designer/test/ui_test.py [path to hml_designer.exe]
needs: aiohttp (pip install aiohttp); the designer built (build/bin/hml_designer.exe).
The renderer files next to the exe are used: build first, or copy tools/designer/renderer/*
to build/bin/designer/.

The designer gets a settings folder of its own (APPDATA: its settings and the profile of its
browser are kept there) and a free debugging port, so a designer that is already open is neither
used nor disturbed, and the settings of this PC play no part.

WebView2 is given the port with WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS. A process that runs as an
elevated administrator (the CI runner; a console "as administrator") does not get its browser
arguments from the environment - WebView2 ignores the variable and the user's registry key there -
so for the time of the run the port is written to the machine's key
HKLM/SOFTWARE/Policies/Microsoft/Edge/WebView2/AdditionalBrowserArguments (value hml_designer.exe)
and taken out again at the end. Run by CI (the job
"Designer UI" of .github/workflows/ci.yml).
"""
import asyncio, json, os, shutil, socket, subprocess, sys, tempfile, time, urllib.request
import aiohttp

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
STARTUP_S = 120      # until the page has loaded the project (the first start of WebView2 on a fresh profile is slow)
RUN_S = 480          # all tests together (about 90 s on a developer PC; below the 10 min of the CI step, so a test that
                     # hangs is named in the log)
CI = os.environ.get("GITHUB_ACTIONS") == "true"


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def http_json(port, path):
    return json.loads(urllib.request.urlopen(f"http://127.0.0.1:{port}{path}", timeout=5).read())


def webview2_runtime():
    """The installed WebView2 runtime (its version), or None."""
    try:
        import winreg
    except ImportError:
        return None
    guid = r"{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"
    for hive, key in ((winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients" + "\\" + guid),
                      (winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Microsoft\EdgeUpdate\Clients" + "\\" + guid),
                      (winreg.HKEY_CURRENT_USER, r"SOFTWARE\Microsoft\EdgeUpdate\Clients" + "\\" + guid)):
        try:
            with winreg.OpenKey(hive, key) as k:
                v = winreg.QueryValueEx(k, "pv")[0]
                if v and v != "0.0.0.0":
                    return v
        except OSError:
            pass
    return None


async def evaluate(port, expr, timeout, events=None, real_input=False):
    """Evaluates expr in the designer's page (a promise is awaited). Errors and warnings the page writes to its console
    meanwhile, and exceptions nobody caught, are added to events.
    real_input: the page can ask for real key presses and typing (the browser's own input, as from the keyboard - an
    event made in the page is not "trusted": it moves no focus with Tab, presses no button with Enter, types nothing).
    It calls window.__uiInput('{"n": 1, "method": "Input.dispatchKeyEvent", "params": {...}}'); the method (Input.* only)
    is sent to the browser, and window.__uiInputDone(n, ok) is called in the page when the browser has done it."""
    page = next(t for t in http_json(port, "/json") if t.get("type") == "page" and "index.html" in t.get("url", ""))
    async with aiohttp.ClientSession() as s:
        async with s.ws_connect(page["webSocketDebuggerUrl"], max_msg_size=64 * 1024 * 1024) as ws:
            if events is not None or real_input:
                await ws.send_json({"id": 1, "method": "Runtime.enable"})
            if real_input:
                await ws.send_json({"id": 3, "method": "Runtime.addBinding", "params": {"name": "__uiInput"}})
            await ws.send_json({"id": 2, "method": "Runtime.evaluate",
                                "params": {"expression": expr, "awaitPromise": True, "returnByValue": True}})
            deadline = time.monotonic() + timeout
            while True:
                left = deadline - time.monotonic()
                if left <= 0:
                    raise TimeoutError()
                try:
                    raw = await ws.receive(timeout=left)
                except asyncio.TimeoutError:
                    raise TimeoutError()
                if raw.type != aiohttp.WSMsgType.TEXT:
                    raise RuntimeError("the connection to the page was closed (did the designer stop?)")
                msg = json.loads(raw.data)
                if msg.get("id") == 2:
                    break
                if real_input and msg.get("method") == "Runtime.bindingCalled" and msg["params"].get("name") == "__uiInput":
                    ask = json.loads(msg["params"]["payload"])
                    if str(ask.get("method", "")).startswith("Input."):
                        await ws.send_json({"id": 1000 + 2 * int(ask["n"]), "method": ask["method"], "params": ask.get("params", {})})
                    continue
                if real_input and isinstance(msg.get("id"), int) and msg["id"] >= 1000 and msg["id"] % 2 == 0:      # (the browser has done it)
                    n = (msg["id"] - 1000) // 2
                    done = "window.__uiInputDone && window.__uiInputDone(%d, %s)" % (n, "false" if "error" in msg else "true")
                    await ws.send_json({"id": 1001 + 2 * n, "method": "Runtime.evaluate", "params": {"expression": done}})
                    continue
                if events is not None and msg.get("method") == "Runtime.exceptionThrown":
                    d = msg["params"]["exceptionDetails"]
                    events.append("exception: " + str(d.get("exception", {}).get("description") or d.get("text")))
                elif events is not None and msg.get("method") == "Runtime.consoleAPICalled" and msg["params"].get("type") in ("error", "warning", "assert"):
                    events.append(msg["params"]["type"] + ": " + " ".join(str(a.get("value", a.get("description", ""))) for a in msg["params"].get("args", [])))
    res = msg.get("result", {})
    if "exceptionDetails" in res:
        raise RuntimeError(res["exceptionDetails"].get("exception", {}).get("description", str(res["exceptionDetails"])))
    return res.get("result", {}).get("value")


def error(text):
    print("::error title=Designer UI tests::" + text.replace("%", "%25").replace("\n", "%0A") if CI else "ERROR: " + text)


def report(results):
    failed = 0
    for r in results:
        ms = f"{r['ms']:6d} ms  " if "ms" in r else ""
        print(("ok      " if r["ok"] else "FAILED  ") + ms + r["name"] + ("" if r["ok"] else "\n          " + r.get("msg", "")))
        if not r["ok"]:
            failed += 1
            if CI:
                error(r["name"] + "\n" + r.get("msg", ""))
    return failed


POLICY = r"SOFTWARE\Policies\Microsoft\Edge\WebView2\AdditionalBrowserArguments"


def elevated():
    try:
        import ctypes
        return bool(ctypes.windll.shell32.IsUserAnAdmin())
    except Exception:
        return False


class machine_arguments:
    """Browser arguments for the WebView2 of one program, in the machine's policy key, for the time of a "with" block:
    the only place an elevated process takes them from. What was there before is put back."""
    def __init__(self, exe_name, arguments):
        self.name, self.arguments = exe_name, arguments

    def __enter__(self):
        import winreg
        try:
            winreg.CloseKey(winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, POLICY))
            self.made = False
        except OSError:
            self.made = True
        with winreg.CreateKeyEx(winreg.HKEY_LOCAL_MACHINE, POLICY, 0, winreg.KEY_READ | winreg.KEY_WRITE) as k:
            try:
                self.before = winreg.QueryValueEx(k, self.name)
            except OSError:
                self.before = None
            winreg.SetValueEx(k, self.name, 0, winreg.REG_SZ, self.arguments)
        return self

    def __exit__(self, *exc):
        import winreg
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, POLICY, 0, winreg.KEY_READ | winreg.KEY_WRITE) as k:
            if self.before:
                winreg.SetValueEx(k, self.name, 0, self.before[1], self.before[0])
            else:
                winreg.DeleteValue(k, self.name)
            empty = winreg.QueryInfoKey(k)[:2] == (0, 0)
        if self.made and empty:
            winreg.DeleteKey(winreg.HKEY_LOCAL_MACHINE, POLICY)
        return False


def windows_of(pid):
    """The top-level windows of a process: (title, visible, (left, top, right, bottom))."""
    import ctypes
    from ctypes import wintypes
    user32, found = ctypes.windll.user32, []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(hwnd, _):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid:
            title, r = ctypes.create_unicode_buffer(200), wintypes.RECT()
            user32.GetWindowTextW(hwnd, title, 200)
            user32.GetWindowRect(hwnd, ctypes.byref(r))
            found.append((title.value, bool(user32.IsWindowVisible(hwnd)), (r.left, r.top, r.right, r.bottom)))
        return True
    user32.EnumWindows(each, 0)
    return found


def no_web_view(exe):
    """Started where no WebView2 runtime is found, the designer says so in a box of Windows and ends with 1 (review 5,
    D-U9: it ended at once with 0xC0000409 and no word). The runtime is hidden from it with
    WEBVIEW2_BROWSER_EXECUTABLE_FOLDER = an empty folder; the box is read and closed here."""
    import ctypes
    from ctypes import wintypes
    name = "start-up: without a WebView2 runtime the designer says so in a box and ends with 1 (review 5 D-U9)"
    work = os.path.realpath(tempfile.mkdtemp(prefix="hml-ui-nowv-"))
    empty, appdata = os.path.join(work, "empty"), os.path.join(work, "appdata")
    os.mkdir(empty); os.mkdir(appdata)
    env = dict(os.environ, WEBVIEW2_BROWSER_EXECUTABLE_FOLDER=empty, APPDATA=appdata)
    env.pop("WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", None)
    user32 = ctypes.windll.user32
    p = subprocess.Popen([exe], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    said, t0 = None, time.monotonic()
    try:
        while said is None and p.poll() is None and time.monotonic() - t0 < 20:
            boxes = []

            @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
            def each(hwnd, _):
                owner, cls = wintypes.DWORD(), ctypes.create_unicode_buffer(64)
                user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
                user32.GetClassNameW(hwnd, cls, 64)
                if owner.value == p.pid and cls.value == "#32770":
                    boxes.append(hwnd)
                return True
            user32.EnumWindows(each, 0)
            for hwnd in boxes:
                texts = []

                @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
                def child(h, _):
                    b = ctypes.create_unicode_buffer(4000)
                    user32.GetWindowTextW(h, b, 4000)
                    texts.append(b.value)
                    return True
                user32.EnumChildWindows(hwnd, child, 0)
                said = " ".join(texts)
                user32.PostMessageW(hwnd, 0x0010, 0, 0)           # (WM_CLOSE: as pressing OK)
            time.sleep(0.2)
        if said is None and p.poll() is None:
            # the designer came up: this machine did not hide the runtime from it (an elevated process takes no
            # WebView2 settings from the environment - see the top of this file)
            return {"name": name + (" - NOT CHECKED: the runtime could not be hidden from an elevated process" if elevated() else ""), "ok": elevated(),
                    "msg": "the designer started although WEBVIEW2_BROWSER_EXECUTABLE_FOLDER names an empty folder"}
        try:
            code = p.wait(timeout=15)
        except subprocess.TimeoutExpired:
            code = None
        return {"name": name, "ok": said is not None and "WebView2" in said and code == 1,
                "msg": f"exit code {code if code is None else hex(code & 0xffffffff)}, the box: {said!r}"}
    finally:
        if p.poll() is None:
            p.kill(); p.wait()
        shutil.rmtree(work, ignore_errors=True)


def diagnostics(p, port, events, out_path):
    """What helps to find out why the tests did not run to the end."""
    print("---- the designer")
    print("elevated:", elevated())
    print("process:", "running" if p.poll() is None else f"ended with exit code {p.returncode}")
    print("WebView2 runtime installed:", webview2_runtime() or "not found in the registry")
    try:
        print("windows of the designer:", windows_of(p.pid) if p.poll() is None else "-")
    except Exception as e:
        print("windows of the designer: not read:", e)
    try:
        ps = subprocess.run(["powershell", "-NoProfile", "-Command",
                             "Get-CimInstance Win32_Process -Filter \"Name='msedgewebview2.exe'\" | ForEach-Object { '{0} (parent {1}) {2}' -f $_.ProcessId, $_.ParentProcessId, $_.CommandLine }"],
                            capture_output=True, text=True, timeout=30, stdin=subprocess.DEVNULL)
        # (the browser itself - the child of the designer - in full: its arguments say whether it was given the port)
        lines = [l if f"(parent {p.pid})" in l else l[:200] for l in ps.stdout.splitlines() if l.strip()]
        print(f"browser processes (msedgewebview2.exe; the designer is process {p.pid}):" + ("".join("\n  " + l for l in lines) if lines else " (none)"))
    except Exception as e:
        print("browser processes: not read:", e)
    try:
        print("pages of the browser:", [(t.get("type"), t.get("url")) for t in http_json(port, "/json")])
    except Exception as e:
        print(f"no answer on the debugging port {port}: {e}")
    try:
        text = open(out_path, encoding="utf-8", errors="replace").read().strip()
    except OSError:
        text = ""
    print("output of the designer:" + ("\n" + text if text else " (none)"))
    print("console of the page (errors, warnings):" + ("".join("\n  " + e for e in events) if events else " (none)"))


def main():
    sys.stdout.reconfigure(encoding="utf-8", errors="replace", line_buffering=True)
    exe = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "bin", "hml_designer.exe")
    if not os.path.exists(exe):
        error("designer not found: " + exe); return 2
    port = free_port()
    arguments = f"--remote-debugging-port={port}"
    if elevated():
        with machine_arguments(os.path.basename(exe), arguments):
            return run(exe, port, arguments)
    return run(exe, port, arguments)


def run(exe, port, arguments):
    work = os.path.realpath(tempfile.mkdtemp(prefix="hml-ui-test-"))    # (realpath: no 8.3 names such as RUNNER~1)
    proj = os.path.join(work, "demo")
    shutil.copytree(os.path.join(ROOT, "projects", "demo"), proj, ignore=shutil.ignore_patterns("logs", "project.local.json"))
    project = os.path.join(proj, "project.json").replace("\\", "/")
    # A settings folder of its own (the designer keeps its settings and the profile of its browser in %APPDATA%/hml_designer):
    # a browser process of its own, so the debugging port is ours even when another designer is open, and the settings
    # of this PC (language, recent projects) are neither used nor changed.
    appdata = os.path.join(work, "appdata")
    os.mkdir(appdata)
    env = dict(os.environ, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=arguments, APPDATA=appdata)
    out_path = os.path.join(work, "designer.log")
    events = []
    t0 = time.monotonic()
    with open(out_path, "wb") as out:
        p = subprocess.Popen([exe, project], env=env, stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT)
    code = 2
    try:
        deadline = time.monotonic() + STARTUP_S
        while True:                                   # until the page has loaded the project
            try:
                if asyncio.run(evaluate(port, "typeof M !== 'undefined' && !!M.st.project && !!M.st.path && !!document.getElementById('status-prob')", 10)):
                    break
            except Exception:
                pass
            if time.monotonic() > deadline or p.poll() is not None:
                error(f"the designer page did not come up within {STARTUP_S} s" if p.poll() is None else f"the designer ended at once (exit code {p.returncode})")
                diagnostics(p, port, events, out_path)
                return 2
            time.sleep(0.5)
        try:
            browser = http_json(port, "/json/version").get("Browser", "?")
        except Exception:
            browser = "?"
        print(f"designer up after {time.monotonic() - t0:.1f} s: WebView2 {browser}, debugging port {port}, "
              + asyncio.run(evaluate(port, "innerWidth + 'x' + innerHeight + ' page, ' + document.visibilityState", 10)))
        time.sleep(1)
        t1 = time.monotonic()
        try:
            # (for the test that a Save writes back every form the README documents: the README's text and
            # readme_forms.js, which makes a project of its JSON examples - the page reads no file by itself)
            readme = open(os.path.join(ROOT, "README.md"), encoding="utf-8").read()
            asyncio.run(evaluate(port, "window.__readme = " + json.dumps(readme) + ";\n" + open(os.path.join(HERE, "readme_forms.js"), encoding="utf-8").read() + "\n;true", 30))
            # (while working on one test: HML_UI_ONLY=<part of its name, a regular expression> runs only those)
            if os.environ.get("HML_UI_ONLY"):
                asyncio.run(evaluate(port, "window.__uiOnly = new RegExp(" + json.dumps(os.environ["HML_UI_ONLY"]) + "); true", 10))
            results = asyncio.run(evaluate(port, open(os.path.join(HERE, "ui_tests.js"), encoding="utf-8").read(), RUN_S, events, real_input=True))
        except Exception as e:
            # which test it was: ui_tests.js keeps what it has done so far in the page
            try:
                state = asyncio.run(evaluate(port, "JSON.stringify(window.__uiTests || null)", 10))
                state = json.loads(state) if state else None
            except Exception:
                state = None
            if state:
                report(state["results"])
            now = f" (in the test: {state['now']})" if state and state.get("now") else ""
            error((f"the UI tests did not end within {RUN_S} s" if isinstance(e, TimeoutError) else f"the UI tests stopped: {e}") + now)
            diagnostics(p, port, events, out_path)
            return 2
        # the browser shows one page, the designer's: no test (window.open, a link in a new window) got another one opened
        try:
            pages = [t.get("url", "?") for t in http_json(port, "/json") if t.get("type") == "page"]
        except Exception as e:
            pages = ["(not read: " + str(e) + ")"]
        only = len(pages) == 1 and "index.html" in pages[0]
        results.append({"name": "security: the browser shows the designer's page and no other (SEC4)", "ok": only,
                        "msg": "pages: " + ", ".join(pages)})
        if not os.environ.get("HML_UI_ONLY"):
            results.append(no_web_view(exe))
        failed = report(results)
        print(f"{len(results) - failed} passed, {failed} failed ({time.monotonic() - t1:.1f} s)")
        if not results:
            error("no test ran"); return 2
        if failed:
            diagnostics(p, port, events, out_path)
        code = 1 if failed else 0
    finally:
        p.kill(); p.wait()
        for _ in range(20):                           # (the browser processes let go of the profile a moment later)
            shutil.rmtree(work, ignore_errors=True)
            if not os.path.exists(work):
                break
            time.sleep(0.5)
    return code


if __name__ == "__main__":
    sys.exit(main())
