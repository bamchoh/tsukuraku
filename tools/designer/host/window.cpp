// HML Designer host: what is native about the window - the file dialogs (open / save), the close
// button that asks the page first, and showing the window maximized without a flash at start.
#include "host.hpp"

namespace designer_host {

// ---------------------------------------------------------------- file dialogs
// pattern: "*.json" ; returns "" when cancelled
std::string open_file_dialog(void* parent, const std::string& title, const std::string& desc, const std::string& pattern, const std::string& initial_dir)
{
#ifdef _WIN32
    wchar_t buf[4096] = {};
    std::wstring filter = widen(desc) + L'\0' + widen(pattern) + L'\0' + L"All files" + L'\0' + L"*.*" + L'\0' + L'\0';
    std::wstring wtitle = widen(title), wdir = widen(initial_dir);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = static_cast<HWND>(parent);
    ofn.lpstrFile = buf;
    ofn.nMaxFile = static_cast<DWORD>(std::size(buf));
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrTitle = wtitle.c_str();
    ofn.lpstrInitialDir = wdir.empty() ? nullptr : wdir.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if(!GetOpenFileNameW(&ofn)) return {};
    return narrow(buf);
#else
    GtkWidget* dlg = gtk_file_chooser_dialog_new(title.c_str(), GTK_WINDOW(parent), GTK_FILE_CHOOSER_ACTION_OPEN,
                                                 "_Cancel", GTK_RESPONSE_CANCEL, "_Open", GTK_RESPONSE_ACCEPT, nullptr);
    GtkFileFilter* f = gtk_file_filter_new();
    gtk_file_filter_set_name(f, desc.c_str());
    for(size_t a = 0; a <= pattern.size();) {                    // "*.hmlproj;*.json"
        size_t b = pattern.find(';', a);
        if(b == std::string::npos) b = pattern.size();
        if(b > a) gtk_file_filter_add_pattern(f, pattern.substr(a, b - a).c_str());
        a = b + 1;
    }
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), f);
    if(!initial_dir.empty()) gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), initial_dir.c_str());
    std::string out;
    if(gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char* p = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if(p) { out = p; g_free(p); }
    }
    gtk_widget_destroy(dlg);
    return out;
#endif
}

std::string save_file_dialog(void* parent, const std::string& title, const std::string& default_name, const std::string& initial_dir)
{
#ifdef _WIN32
    wchar_t buf[4096] = {};
    std::wstring wname = widen(default_name);
    wcsncpy(buf, wname.c_str(), std::size(buf) - 1);
    // one file (<name>.hmlproj), or the folder form (project.json with screens/ and assets/ next to it)
    const bool folder_form = default_name.size() > 5 && default_name.compare(default_name.size() - 5, 5, ".json") == 0;
    const bool html = default_name.size() > 5 && default_name.compare(default_name.size() - 5, 5, ".html") == 0;   // (a deploy record)
    std::wstring filter = html ? std::wstring(L"Web page (*.html)") + L'\0' + L"*.html" + L'\0' + L'\0'
                        : std::wstring(L"Tsukuraku project file (*.hmlproj)") + L'\0' + L"*.hmlproj" + L'\0' +
                          L"Project folder (project.json)" + L'\0' + L"project.json" + L'\0' + L"All files" + L'\0' + L"*.*" + L'\0' + L'\0';
    std::wstring wtitle = widen(title), wdir = widen(initial_dir);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = static_cast<HWND>(parent);
    ofn.lpstrFile = buf;
    ofn.nMaxFile = static_cast<DWORD>(std::size(buf));
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrTitle = wtitle.c_str();
    ofn.lpstrDefExt = html ? L"html" : folder_form ? L"json" : L"hmlproj";
    ofn.nFilterIndex = folder_form && !html ? 2 : 1;
    ofn.lpstrInitialDir = wdir.empty() ? nullptr : wdir.c_str();
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if(!GetSaveFileNameW(&ofn)) return {};
    return narrow(buf);
#else
    GtkWidget* dlg = gtk_file_chooser_dialog_new(title.c_str(), GTK_WINDOW(parent), GTK_FILE_CHOOSER_ACTION_SAVE,
                                                 "_Cancel", GTK_RESPONSE_CANCEL, "_Save", GTK_RESPONSE_ACCEPT, nullptr);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dlg), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dlg), default_name.c_str());
    if(!initial_dir.empty()) gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dlg), initial_dir.c_str());
    std::string out;
    if(gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char* p = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if(p) { out = p; g_free(p); }
    }
    gtk_widget_destroy(dlg);
    return out;
#endif
}

// ---------------------------------------------------------------- the close button
// The window's close button asks the page first (App.closeRequested: "not saved - save, discard, cancel?"); the page
// answers hml_quit to close. hml_closeAck says the page is alive: without it within a moment (a page that is broken or
// still loading) the window closes as before, so that nothing can keep it open.
// A page that does not answer within a moment may be broken - or only busy (a big project being drawn): the window
// was closed then without the question, with changes that were not saved (review 5, D15). So the person is asked
// here, by the host, whether to close; "No" waits for the page, which then asks its own question.
#ifdef _WIN32
WNDPROC          g_prev_proc = nullptr;
webview::webview* g_close_w = nullptr;
bool             g_close_allowed = false;
bool             g_close_waiting = false;
bool             g_close_japanese = false;
namespace { bool g_close_asking = false; }

LRESULT CALLBACK close_guard_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if(msg == WM_CLOSE && g_close_asking) return 0;             // (the question below is open: it decides)
    if(msg == WM_CLOSE && !g_close_allowed && g_close_w) {
        if(g_close_waiting) return 0;                           // (asked already)
        g_close_waiting = true;
        SetTimer(hwnd, kCloseTimer, 1500, nullptr);
        g_close_w->eval("typeof App !== 'undefined' && App.closeRequested ? App.closeRequested() : (window.hml_quit && hml_quit())");
        return 0;
    }
    if(msg == WM_TIMER && wp == kCloseTimer) {
        KillTimer(hwnd, kCloseTimer);
        if(g_close_waiting && !g_close_asking) {
            g_close_asking = true;
            const wchar_t* text = g_close_japanese
                ? L"デザイナーが応答しません（処理中か、画面が壊れています）。\n\n"
                  L"このまま閉じますか？ 保存していない変更は、控えがあれば次に開いたときに戻せます。\n\n"
                  L"「いいえ」を選ぶと、応答を待ちます。"
                : L"The designer does not answer (it is busy, or its page is broken).\n\n"
                  L"Close it all the same? Changes that are not saved can be restored at the next start if a copy of them was kept.\n\n"
                  L"\"No\" waits for it to answer.";
            const int a = MessageBoxW(hwnd, text, L"Tsukuraku Designer", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2);
            g_close_asking = false;
            // (the page may have answered meanwhile: with its own question - then nothing is closed here - or with "close")
            if(a == IDYES || g_close_allowed) { g_close_allowed = true; PostMessageW(hwnd, WM_CLOSE, 0, 0); }
            else g_close_waiting = false;                       // (waiting: the close button asks again)
        }
        return 0;
    }
    return CallWindowProcW(g_prev_proc, hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------- the web view that cannot be made
namespace {
UINT_PTR g_watchdog = 0;
bool     g_watchdog_japanese = false;

void CALLBACK watchdog_proc(HWND, UINT, UINT_PTR id, DWORD)
{
    KillTimer(nullptr, id);
    g_watchdog = 0;
    const wchar_t* text = g_watchdog_japanese
        ? L"Tsukuraku デザイナーのウィンドウが 30 秒たっても表示できません（Microsoft Edge WebView2 ランタイムが応答しません）。\n\n"
          L"別のデザイナー（古いバージョン、または WebView2 の更新前から開いているもの）が動いていると起こります。"
          L"デザイナーをすべて閉じ（タスク マネージャーで hml_designer.exe を終了）、もう一度起動してください。直らなければ PC を再起動してください。\n\n"
          L"もう少し待ちますか？（「いいえ」で終了します）"
        : L"The window of Tsukuraku Designer has not come up for 30 seconds: the Microsoft Edge WebView2 Runtime does not answer.\n\n"
          L"This happens while another designer is running that was started in another way (an older version, or one opened before WebView2 was updated). "
          L"Close every designer (Task Manager: end hml_designer.exe) and start it again; if that does not help, restart the PC.\n\n"
          L"Wait longer? (\"No\" ends the designer.)";
    if(MessageBoxW(nullptr, text, L"Tsukuraku Designer", MB_ICONWARNING | MB_YESNO | MB_SETFOREGROUND) == IDYES) { start_watchdog(g_watchdog_japanese); return; }
    std::fprintf(stderr, "hml_designer: the web view (WebView2) did not start\n");
    ExitProcess(1);
}
} // namespace

// (a timer of the thread: the web view library runs the message loop while it waits for the web view)
void start_watchdog(bool japanese)
{
    stop_watchdog();
    g_watchdog_japanese = japanese;
    g_watchdog = SetTimer(nullptr, 0, 30000, &watchdog_proc);
}
void stop_watchdog()
{
    if(g_watchdog) KillTimer(nullptr, g_watchdog);
    g_watchdog = 0;
}

// The webview library makes its window at the default size and shows it at once; it was then resized and maximized,
// and a small window was seen for half a second at every start. The window is made off the screen instead (a CBT hook
// while the library makes it), and put on the screen maximized when it is ready.
LRESULT CALLBACK offscreen_window(int code, WPARAM wp, LPARAM lp)
{
    if(code == HCBT_CREATEWND) {
        auto* cw = reinterpret_cast<CBT_CREATEWNDW*>(lp);
        wchar_t cls[32] = {};
        GetClassNameW(reinterpret_cast<HWND>(wp), cls, 32);
        if(cw && cw->lpcs && !cw->lpcs->hwndParent && std::wcscmp(cls, L"webview") == 0) { cw->lpcs->x = -32000; cw->lpcs->y = -32000; }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

// Maximized on the screen, with the size it gets back when it is restored in the middle of the work area.
void show_maximized(HWND hwnd)
{
    RECT r{}, wa{};
    GetWindowRect(hwnd, &r);
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    const int w = r.right - r.left, h = r.bottom - r.top;
    const int aw = wa.right - wa.left, ah = wa.bottom - wa.top;
    WINDOWPLACEMENT pl{};
    pl.length = sizeof(pl);
    GetWindowPlacement(hwnd, &pl);
    const int x = std::max(0, (aw - w) / 2), y = std::max(0, (ah - h) / 2);   // (workspace coordinates)
    pl.rcNormalPosition = RECT{ x, y, x + std::min(w, aw), y + std::min(h, ah) };
    // Straight to maximized, without hiding it first (#701): hidden, the window gave its place in front to the window
    // behind it (Explorer, when the designer was started from there), and Windows does not let a program take that
    // place back later - the designer came up behind Explorer. (It is still off the screen here: nothing is drawn at
    // its normal place on the way.)
    pl.showCmd = SW_SHOWMAXIMIZED;
    SetWindowPlacement(hwnd, &pl);
    // In front: the start takes a few seconds (WebView2), and the right to come to the front that a program started
    // from Explorer has may be gone by then. Joined to the input of the window in front for a moment, it may take
    // that place (the usual way; only now, at the start, never later).
    const HWND fg = GetForegroundWindow();
    const DWORD me = GetCurrentThreadId(), them = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    const bool joined = fg && fg != hwnd && them && them != me && AttachThreadInput(me, them, TRUE);
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    if(joined) AttachThreadInput(me, them, FALSE);
}
#endif

bool ui_japanese(const json& settings)
{
    if(settings.is_object() && settings.contains("lang") && settings["lang"].is_string()) return settings["lang"].get<std::string>() == "ja";
#ifdef _WIN32
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_JAPANESE;
#else
    const char* l = std::getenv("LC_ALL");
    if(!l || !*l) l = std::getenv("LC_MESSAGES");
    if(!l || !*l) l = std::getenv("LANG");
    return l && std::strncmp(l, "ja", 2) == 0;
#endif
}

int no_web_view(bool japanese, const std::string& reason)
{
    std::fprintf(stderr, "hml_designer: the web view that shows the window cannot be made (%s)\n", reason.c_str());
#ifdef _WIN32
    const std::wstring text = japanese
        ? std::wstring(L"Tsukuraku デザイナーを起動できません。ウィンドウを表示する Microsoft Edge WebView2 ランタイムが見つからないか、起動できませんでした。\n\n"
                       L"Microsoft のサイトから「WebView2 ランタイム（エバーグリーン）」をインストールして、もう一度起動してください:\n"
                       L"https://developer.microsoft.com/microsoft-edge/webview2/\n\n"
                       L"（Windows 11 には最初から入っています。入っているのに起動できないときは、デザイナーをすべて閉じてから起動し直すか、PC を再起動してください。）\n\n"
                       L"理由: ") + widen(reason)
        : std::wstring(L"Tsukuraku Designer cannot start: the Microsoft Edge WebView2 Runtime, which shows its window, was not found or could not be started.\n\n"
                       L"Install the \"WebView2 Runtime\" (Evergreen) from Microsoft and start the designer again:\n"
                       L"https://developer.microsoft.com/microsoft-edge/webview2/\n\n"
                       L"(Windows 11 has it. If it is installed and this still happens, close every designer and start it again, or restart the PC.)\n\n"
                       L"Reason: ") + widen(reason);
    MessageBoxW(nullptr, text.c_str(), L"Tsukuraku Designer", MB_ICONERROR | MB_SETFOREGROUND);
#else
    (void)japanese;
#endif
    return 1;
}

void* Host::window() { auto r = w->window(); return r.ok() ? r.value() : nullptr; }

// ---------------------------------------------------------------- the window shows the designer's page only
// The page may call the host (window.hml_*: files, processes, deploys), and the web view gives those functions to
// every document it shows. So the window is kept on the designer's own page (review 4, SEC4):
//   - a navigation of the window to any other document is cancelled - a link, location.href, a file dropped where
//     the page takes no drops, a page that was made to redirect;
//   - frames show nothing from outside (the page has none), and no window is opened (window.open, target=_blank);
//   - and should another document be shown all the same, the host does nothing for it (Host::page_is_ours, asked
//     by every bound function in bindings.cpp).
// The page does its part as well (index.html: a Content-Security-Policy; app.js: drops outside the canvas do nothing).
#ifdef _WIN32
namespace {

// a COM event handler around a function (WebView2 calls Invoke on the UI thread)
template <typename I, typename Args>
struct EventHandler final : I {
    std::function<void(Args*)> fn;
    std::atomic<ULONG> refs{ 1 };
    explicit EventHandler(std::function<void(Args*)> f) : fn(std::move(f)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override
    {
        if(!out) return E_POINTER;
        if(IsEqualIID(riid, __uuidof(IUnknown)) || IsEqualIID(riid, __uuidof(I))) { *out = static_cast<I*>(this); AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { const ULONG n = --refs; if(n == 0) delete this; return n; }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2*, Args* args) override { if(args) fn(args); return S_OK; }
};

ICoreWebView2* core_of(webview::webview& w)
{
    auto c = w.browser_controller();
    if(!c.ok() || !c.value()) return nullptr;
    ICoreWebView2* core = nullptr;
    static_cast<ICoreWebView2Controller*>(c.value())->get_CoreWebView2(&core);
    return core;                                                 // (the caller releases it)
}

std::string taken(LPWSTR s) { std::string out = s ? narrow(s) : std::string(); if(s) CoTaskMemFree(s); return out; }

} // namespace

void lock_page(webview::webview& w, const std::string& page)
{
    ICoreWebView2* core = core_of(w);
    if(!core) return;                                            // (no web view: nothing is shown at all)
    EventRegistrationToken token{};
    auto* nav = new EventHandler<ICoreWebView2NavigationStartingEventHandler, ICoreWebView2NavigationStartingEventArgs>(
        [page](ICoreWebView2NavigationStartingEventArgs* a) {
            LPWSTR uri = nullptr;
            a->get_Uri(&uri);
            if(!same_page(taken(uri), page)) a->put_Cancel(TRUE);
        });
    core->add_NavigationStarting(nav, &token);
    nav->Release();
    auto* frame = new EventHandler<ICoreWebView2NavigationStartingEventHandler, ICoreWebView2NavigationStartingEventArgs>(
        [](ICoreWebView2NavigationStartingEventArgs* a) {
            LPWSTR uri = nullptr;
            a->get_Uri(&uri);
            if(taken(uri) != "about:blank") a->put_Cancel(TRUE);
        });
    core->add_FrameNavigationStarting(frame, &token);
    frame->Release();
    auto* popup = new EventHandler<ICoreWebView2NewWindowRequestedEventHandler, ICoreWebView2NewWindowRequestedEventArgs>(
        [](ICoreWebView2NewWindowRequestedEventArgs* a) { a->put_Handled(TRUE); });      // (handled, and no window given: none opens)
    core->add_NewWindowRequested(popup, &token);
    popup->Release();
    core->Release();
}

// the address of the document the window shows now ("" when it cannot be told)
std::string current_page(webview::webview& w)
{
    ICoreWebView2* core = core_of(w);
    if(!core) return {};
    LPWSTR uri = nullptr;
    core->get_Source(&uri);
    core->Release();
    return taken(uri);
}
#else
namespace {

std::string g_page;

gboolean decide_policy(WebKitWebView*, WebKitPolicyDecision* decision, WebKitPolicyDecisionType type, gpointer)
{
    if(type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) { webkit_policy_decision_ignore(decision); return TRUE; }
    if(type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) return FALSE;
    WebKitNavigationAction* action = webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(decision));
    WebKitURIRequest* request = action ? webkit_navigation_action_get_request(action) : nullptr;
    const char* uri = request ? webkit_uri_request_get_uri(request) : nullptr;
    // (the window and the frames alike: the page has no frame that shows another document)
    if(uri && (same_page(uri, g_page) || std::strcmp(uri, "about:blank") == 0)) return FALSE;
    webkit_policy_decision_ignore(decision);
    return TRUE;
}

WebKitWebView* view_of(webview::webview& w)
{
    auto c = w.browser_controller();
    return c.ok() && c.value() ? WEBKIT_WEB_VIEW(c.value()) : nullptr;
}

} // namespace

void lock_page(webview::webview& w, const std::string& page)
{
    g_page = page;
    if(WebKitWebView* v = view_of(w)) g_signal_connect(v, "decide-policy", G_CALLBACK(decide_policy), nullptr);
}

std::string current_page(webview::webview& w)
{
    WebKitWebView* v = view_of(w);
    const char* uri = v ? webkit_web_view_get_uri(v) : nullptr;
    return uri ? uri : "";
}
#endif

bool Host::page_is_ours() { return w && same_page(current_page(*w), page); }

} // namespace designer_host
