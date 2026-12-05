# Designer test helpers (developer only)

Drive the running designer through the Chrome DevTools Protocol (needs Python 3 + aiohttp):

    set WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=--remote-debugging-port=9222
    build\bin\hml_designer.exe projects\demo\project.json
    python -I tools\designer\test\cdp.py "M.st.screens.length" "App.addWidget('button'); M.st.sel"

Each argument is a JS expression evaluated in the page (promises are awaited).
Check the page through CDP (DOM, sizes, texts), never by copying the desktop: a window that is not
in front would show the user's own windows. For pictures of HMI screens use
`hml_runtime <project> --check --render <screen>,<file.png>`; for the designer's pages, `tools/manual/shots.py`
(CDP `Page.captureScreenshot`).

## UI tests (Windows)

`ui_test.py` starts the built designer on a throw-away copy of `projects/demo` and runs
`ui_tests.js` inside its page (mouse, keyboard and button events on the real page): several
widgets selected and aligned, dragging with snapping, copy and paste across screens, the palette
drop, the problems list, the language.

```
python -I tools/designer/test/ui_test.py        # needs aiohttp and build/bin/hml_designer.exe
```

`readme_forms.js` makes a project of every JSON example of README.md (each form of each section the README documents);
`model.test.js` and one UI test load it, show it and save it, and compare the files: a Save loses nothing it read. The script gives
the page the README's text for that. While working on one test, `window.__uiOnly = /part of its name/` in the page runs only it.

Run it after changing the renderer; the files next to the exe are used, so build first (or copy
`renderer/*` to `build/bin/designer/`). The designer it starts has a settings folder and a
debugging port of its own: a designer you have open and your settings are left alone. `hml_runtime.exe` has to be
next to the designer (one test presses Run, which opens the window of the runtime for a moment).

Each test is listed with its time; the exit code is 0 when all passed, 1 when a test failed and
2 when the tests could not run to the end (no designer, the page did not come up within 120 s,
or the tests took more than 300 s - the test that was running is named). On a failure the
output of the designer and the errors on the console of the page are printed as well.

CI runs it on every pull request and push that changes more than docs: the job "Designer UI" of
`.github/workflows/ci.yml` builds the designer and the runtime on a Windows runner (WebView2 is
installed there, and the runner has a desktop session) and runs the script. A failed test fails
the job.

From an elevated console (as on the runner) WebView2 takes no browser arguments from the
environment, so the script writes the debugging port to the machine's policy key
(`HKLM\SOFTWARE\Policies\Microsoft\Edge\WebView2\AdditionalBrowserArguments`, value
`hml_designer.exe`) for the time of the run and takes it out again. A normal console needs none
of that.
