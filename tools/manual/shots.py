"""Make the pictures of the manual again (docs/manual/images), from the programs as they are now.

    python -I tools/manual/shots.py [--only <name>] [--lang ja|en]

- Device screens: the runtime draws them itself (hml_runtime --check --render), nothing on the screen of this PC.
- Designer: the designer is started on a copy of the demo with WebView2 remote debugging, and only its own page is taken
  (CDP Page.captureScreenshot) - never the desktop, which would show other windows.
Needs: a build (build/bin/hml_runtime.exe, hml_designer.exe), Python 3 with aiohttp.
"""
import argparse, asyncio, base64, json, os, shutil, subprocess, sys, tempfile, time, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / "build" / "bin"
OUT = ROOT / "docs" / "manual" / "images"
DEMO = ROOT / "projects" / "demo"
PORT = 9223

# (file name, project, screen[, tag=value ...]) - drawn by the runtime; "{lang}" is the language
DEVICE = [
    ("device_main_{lang}.png", "demo", "main"),
    ("device_alarms_{lang}.png", "demo", "alarms", "temp=95", "level=97"),
    ("device_login_{lang}.png", "demo", "__login"),
    ("device_system_{lang}.png", "demo", "__system"),
    ("device_users_{lang}.png", "demo", "__system_users"),
    ("device_display_{lang}.png", "demo", "__system_display"),
    ("device_storage_{lang}.png", "demo", "__system_storage"),
]

# Nothing of this PC goes into a picture: its addresses are replaced by examples
EXAMPLE_VALUES = ["--set", "sys.network.summary=192.168.0.10"]
EXAMPLE_PATH = "C:/Tsukuraku/examples/demo/project.json"

# (file name, JavaScript run in the designer's page before the picture) - the page is 1600x900
DESIGNER = [
    ("designer_overview_{lang}.png", "Panels.showView('screen'); Panels.show('widgets'); App.select(null); App.zoomFit();"),
    ("designer_button_{lang}.png", "Panels.showView('screen'); Panels.show('widgets'); "
     "const find = (ws, p) => { for (let i = 0; i < (ws || []).length; i++) { if (ws[i].type === 'button') return p.concat(i); "
     "const r = find(ws[i].children, p.concat(i)); if (r) return r; } return null; }; "
     "const b = find(M.screen().children, []); if (b) App.select(b); App.zoomFit();"),
    ("designer_tags_{lang}.png", "Panels.showView('tags');"),
    ("designer_drivers_{lang}.png", "Panels.showView('drivers'); Panels.driverSel = 0; Panels.renderDrivers && Panels.renderDrivers();"),
    ("designer_project_{lang}.png", "Panels.showView('screen'); Panels.show('project');"),
    # (the text names folders of this PC: they become examples, and nothing is left selected)
    ("designer_ai_{lang}.png", "Panels.showView('screen'); App.aiDialog(); "
     "const t = document.querySelector('[data-fk=\"ai.prompt\"]'); "
     "t.value = t.value.split('{proj}').join('C:/Tsukuraku/examples/demo').split('{bin}').join('C:/Tsukuraku'); "
     "t.setSelectionRange(0, 0); t.scrollTop = 0; t.blur();"),
]


def device_shots(lang, only):
    exe = BIN / ("hml_runtime.exe" if os.name == "nt" else "hml_runtime")
    for name, project, screen, *values in DEVICE:
        f = name.format(lang=lang)
        if only and only not in f:
            continue
        out = OUT / f
        r = subprocess.run([str(exe), str(ROOT / "projects" / project / "project.json"), "--check", "--lang", lang,
                            "--render", f"{screen},{out}"] + EXAMPLE_VALUES + [a for v in values for a in ("--set", v)], capture_output=True, text=True, encoding="utf-8", errors="replace")
        print(("ok  " if out.exists() else "ERR ") + f, "" if out.exists() else r.stdout[-400:])


async def cdp(ws_url, steps):
    import aiohttp
    async with aiohttp.ClientSession() as s:
        async with s.ws_connect(ws_url, max_msg_size=64 * 1024 * 1024) as ws:
            mid = 0

            async def call(method, **params):
                nonlocal mid
                mid += 1
                await ws.send_json({"id": mid, "method": method, "params": params})
                while True:
                    msg = json.loads((await ws.receive()).data)
                    if msg.get("id") == mid:
                        return msg.get("result", {})

            await call("Emulation.setDeviceMetricsOverride", width=1600, height=900, deviceScaleFactor=1, mobile=False)
            for js, out in steps:
                if js is not None:
                    # (a block of its own: a const of one step is not there for the next)
                    r = await call("Runtime.evaluate", expression="{ " + js + " }", awaitPromise=True)
                    if "exceptionDetails" in r:
                        raise SystemExit("ERR " + str(out and out.name) + ": " + json.dumps(r["exceptionDetails"])[:600])
                    await asyncio.sleep(0.6)
                if out is not None:
                    shot = await call("Page.captureScreenshot", format="png")
                    out.write_bytes(base64.b64decode(shot["data"]))
                    print("ok  " + out.name)


def designer_shots(lang, only):
    shots = [(js, OUT / n.format(lang=lang)) for n, js in DESIGNER if not only or only in n.format(lang=lang)]
    bin_dir = BIN.as_posix()
    if not shots:
        return
    work = Path(tempfile.mkdtemp(prefix="tsukuraku_manual_"))
    proj = work / "demo"
    shutil.copytree(DEMO, proj, ignore=shutil.ignore_patterns("logs", "project.local.json"))
    env = dict(os.environ, WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=f"--remote-debugging-port={PORT}")
    p = subprocess.Popen([str(BIN / "hml_designer.exe"), str(proj / "project.json")], env=env)
    try:
        page = None
        for _ in range(60):
            time.sleep(0.5)
            try:
                targets = json.loads(urllib.request.urlopen(f"http://127.0.0.1:{PORT}/json").read())
                page = next((t for t in targets if t.get("type") == "page" and "index.html" in t.get("url", "")), None)
                if page:
                    break
            except OSError:
                pass
        if not page:
            print("ERR the designer's page did not come up")
            return
        time.sleep(2)
        steps = [(f"I18N.set('{lang}'); App.staticTexts(); App.doRefresh(); 1", None)]
        for js, out in shots:
            js = js.replace("{proj}", proj.as_posix()).replace("{bin}", bin_dir)
            # (a dialog of the shot before is closed first)
            steps.append(("document.getElementById('modal').hidden = true; " + js + " 1", None))
            # (the status bar shows where the project is - a folder of this PC: an example instead, just before the picture)
            steps.append((f"const st = document.getElementById('status-text'); "
                          f"if (st) st.textContent = st.textContent.replace(/\|.*$/, '| {EXAMPLE_PATH}'); 1", out))
        asyncio.run(cdp(page["webSocketDebuggerUrl"], steps))
    finally:
        p.kill()
        shutil.rmtree(work, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description="Make the pictures of the manual again")
    ap.add_argument("--only", help="only the pictures whose name has this in it")
    ap.add_argument("--lang", default="ja", choices=["ja", "en"])
    a = ap.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    device_shots(a.lang, a.only)
    designer_shots(a.lang, a.only)


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    main()
