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
#ifdef _WIN32
WNDPROC          g_prev_proc = nullptr;
webview::webview* g_close_w = nullptr;
bool             g_close_allowed = false;
bool             g_close_waiting = false;

LRESULT CALLBACK close_guard_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if(msg == WM_CLOSE && !g_close_allowed && g_close_w) {
        g_close_waiting = true;
        SetTimer(hwnd, kCloseTimer, 1500, nullptr);
        g_close_w->eval("typeof App !== 'undefined' && App.closeRequested ? App.closeRequested() : (window.hml_quit && hml_quit())");
        return 0;
    }
    if(msg == WM_TIMER && wp == kCloseTimer) {
        KillTimer(hwnd, kCloseTimer);
        if(g_close_waiting) { g_close_allowed = true; PostMessageW(hwnd, WM_CLOSE, 0, 0); }
        return 0;
    }
    return CallWindowProcW(g_prev_proc, hwnd, msg, wp, lp);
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
    // (hidden while the place is set: set while shown, the window was drawn at its normal place for a moment first)
    ShowWindow(hwnd, SW_HIDE);
    pl.showCmd = SW_HIDE;
    SetWindowPlacement(hwnd, &pl);
    ShowWindow(hwnd, SW_SHOWMAXIMIZED);
}
#endif

void* Host::window() { auto r = w->window(); return r.ok() ? r.value() : nullptr; }

} // namespace designer_host
