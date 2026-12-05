// HML Designer host: small helpers without a state - strings and paths (UTF-8 <-> the OS),
// reading / writing a text file, where the program and its settings are, base64, and the check
// of what may be passed to a remote shell.
#include "host.hpp"

namespace designer_host {

// ---------------------------------------------------------------- strings / paths
#ifdef _WIN32
std::wstring widen(const std::string& s)
{
    if(s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
std::string narrow(const std::wstring& w)
{
    if(w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
#endif

fs::path upath(const std::string& utf8) { return fs::u8path(utf8); }
std::string ustr(const fs::path& p) { return p.generic_u8string(); }

std::string read_text(const fs::path& p, bool* ok)
{
    std::ifstream f(p, std::ios::binary);
    if(!f) { if(ok) *ok = false; return {}; }
    std::stringstream ss;
    ss << f.rdbuf();
    if(ok) *ok = true;
    return ss.str();
}

// A name for a file from any text (the path of a project): 16 hex digits (FNV-1a, 64 bit).
std::string key_hash(const std::string& key)
{
    uint64_t h = 1469598103934665603ull;
    for(unsigned char c : key) { h ^= c; h *= 1099511628211ull; }
    char buf[20];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(h));
    return buf;
}

// The name of a copy of unsaved work: what key_hash gives, then ".json" or ".later.json" - and nothing else (it is
// joined to the folder of the copies: no "..", no folder).
bool copy_id_ok(const std::string& id)
{
    if(id.size() < 21) return false;
    for(size_t i = 0; i < 16; i++) if(!std::strchr("0123456789abcdef", id[i]) || id[i] == '\0') return false;
    const std::string tail = id.substr(16);
    return tail == ".json" || tail == ".later.json";
}

// (write_text: save.cpp - a file is replaced in one step, never cut)

fs::path exe_dir()
{
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return fs::path(std::wstring(buf, n)).parent_path();
#else
    std::error_code ec;
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::current_path() : p.parent_path();
#endif
}

fs::path config_dir()
{
#ifdef _WIN32
    const char* base = std::getenv("APPDATA");
    fs::path p = base ? upath(base) : exe_dir();
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    const char* home = std::getenv("HOME");
    fs::path p = xdg ? fs::path(xdg) : (home ? fs::path(home) / ".config" : fs::temp_directory_path());
#endif
    p /= "hml_designer";
    std::error_code ec;
    fs::create_directories(p, ec);
    return p;
}

std::string base64(const std::string& in)
{
    static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    size_t i = 0;
    while(i + 2 < in.size()) {
        uint32_t v = (static_cast<uint8_t>(in[i]) << 16) | (static_cast<uint8_t>(in[i + 1]) << 8) | static_cast<uint8_t>(in[i + 2]);
        out += tbl[(v >> 18) & 63]; out += tbl[(v >> 12) & 63]; out += tbl[(v >> 6) & 63]; out += tbl[v & 63];
        i += 3;
    }
    if(i < in.size()) {
        uint32_t v = static_cast<uint8_t>(in[i]) << 16;
        if(i + 1 < in.size()) v |= static_cast<uint8_t>(in[i + 1]) << 8;
        out += tbl[(v >> 18) & 63]; out += tbl[(v >> 12) & 63];
        out += (i + 1 < in.size()) ? tbl[(v >> 6) & 63] : '=';
        out += '=';
    }
    return out;
}

// Only these characters are passed to the remote shell (no quoting needed, nothing to inject).
bool safe_token(const std::string& s, const char* extra)
{
    if(s.empty()) return false;
    for(unsigned char c : s) if(!(std::isalnum(c) || std::strchr(extra, c))) return false;
    return true;
}

// What a deploy over SSH runs on the target, in the runtime's folder, when a runtime was sent (as hml_runtime.new): the
// shell functions of host/runtime_swap.sh, then
//   before  - the new runtime starts on the target (else nothing is changed)
//   after   - the runtime in use stays as hml_runtime.prev and the new one is on trial (hml_runtime.trial), as a direct
//             deploy leaves them: the service of a Raspberry Pi puts the one before back after 3 starts that failed
// The deploy puts what it does with the project between the two. (One line: it is one argument of ssh.)
RuntimeSwap runtime_swap_commands()
{
    static const char* const functions =
#include "runtime_swap.inc"
        ;
    return { functions, "hml_rt_check", "hml_rt_swap" };
}

// The folder on the target a deploy goes into: a safe token (it reaches the remote shell), not an option
// ("-x"), and no ".." in it - "hml/../../etc" is another place than the one the dialog shows.
bool remote_dir_ok(const std::string& dir)
{
    if(!safe_token(dir, "._-/") || dir[0] == '-') return false;
    for(size_t a = 0; a <= dir.size();) {
        size_t b = dir.find('/', a);
        if(b == std::string::npos) b = dir.size();
        if(dir.compare(a, b - a, "..") == 0) return false;
        a = b + 1;
    }
    return true;
}

// ---------------------------------------------------------------- the files of a project
// A project from somebody else: the files it names are read when it is opened and written when it is saved, so none
// of them may lie outside its folder ("../../x.json", "C:/Users/x/startup.bat", "//server/share/x").
std::string screens_outside(const json& project)
{
    const auto it = project.find("screens");
    if(!project.is_object() || it == project.end() || !it->is_array()) return "";
    for(const auto& s : *it)
        if(s.is_string() && !hml::project_rel_path(s.get<std::string>()))
            return "the project names a screen file outside its own folder: \"" + s.get<std::string>() + "\". It was not opened (\"screens\" of project.json takes paths inside the project only)";
    return "";
}

// Nothing at all is written when one of the names would leave the project's folder.
std::string files_outside(const json& files)
{
    if(!files.is_array()) return "";
    for(const auto& f : files) {
        if(!f.is_object() || !f.contains("rel") || !f.contains("text")) continue;
        const bool strings = f["rel"].is_string() && f["text"].is_string();
        if(!strings || !hml::project_rel_path(f["rel"].get<std::string>()))
            return "not saved: \"" + (strings ? f["rel"].get<std::string>() : std::string("?")) + "\" is not a file inside the project";
    }
    return "";
}

// ---------------------------------------------------------------- the designer's identity
// Nothing is taken over from keys/ next to the program, where versions up to 0.3.1 kept the identity.
// - designer.crt / designer.key were taken over when this user had no identity yet (#423): whoever may write that
//   folder - or whoever packed the zip the designer came in - put a pair there and knew its private key; it became
//   the engineer's identity, and the planter could act as this designer towards every device that then accepted it.
//   The designer makes its own identity; the pair stays where it is, unused, and the user is told (the text returned;
//   "" when there is none, or when it is the very pair the user has - copied on purpose, or taken over earlier).
// - known_devices.json (review 4 SEC28): a device listed there got projects without the user being asked. It is
//   removed; a device listed only there is asked about again at the next deploy.
std::string keys_beside_program(const fs::path& old, const fs::path& mine)
{
    std::error_code ec;
    fs::remove(old / "known_devices.json", ec);
    if(!fs::exists(old / "designer.key", ec) && !fs::exists(old / "designer.crt", ec)) return "";
    bool theirs = false, own = false;
    const std::string k1 = read_text(old / "designer.key", &theirs), k2 = read_text(mine / "designer.key", &own);
    if(theirs && own && k1 == k2) return "";
    return "designer.crt / designer.key in " + ustr(old) + " are not used (who put them there knows that private key). This designer has its own identity in "
         + ustr(mine) + ". If they are your keys of an earlier version, close the designer and copy the two files there yourself; else delete them.";
}

// ---------------------------------------------------------------- the page's address
// file:///<path>, with what is no plain character of a path as %XX (a folder named "a#b" or "100%" is a folder).
std::string file_url(const fs::path& p)
{
    static const char* hex = "0123456789ABCDEF";
    std::string out = "file:///";
    const std::string s = ustr(p);
    for(size_t i = s.find_first_not_of('/'); i < s.size(); i++) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if(std::isalnum(c) || std::strchr("/:._-~", c)) out += static_cast<char>(c);
        else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
    }
    return out;
}

namespace {
// what two addresses of the same file have in common: no "#..." / "?...", %XX read, "/" for "\", no "file:" and
// leading slashes (file:///C:/x, file://server/share/x); on Windows in small letters (one file whatever the case)
std::string url_key(const std::string& url)
{
    std::string s = url.substr(0, url.find_first_of("#?"));
    if(s.size() < 5) return {};
    for(size_t i = 0; i < 5; i++) if(std::tolower(static_cast<unsigned char>(s[i])) != "file:"[i]) return {};
    std::string out;
    auto hexv = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    for(size_t i = 5; i < s.size(); i++) {
        char c = s[i];
        if(c == '%' && i + 2 < s.size() && hexv(s[i + 1]) >= 0 && hexv(s[i + 2]) >= 0) { c = static_cast<char>(hexv(s[i + 1]) * 16 + hexv(s[i + 2])); i += 2; }
        if(c == '\\') c = '/';
#ifdef _WIN32
        if(static_cast<unsigned char>(c) < 128) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
#endif
        out += c;
    }
    out.erase(0, out.find_first_not_of('/'));
    return out;
}
} // namespace

// Is `url` the document `page` (the designer's own index.html)? Only that document may use the bridge and stay
// in the window: any other one - another file, a web page, about:blank, data: - is not the designer.
bool same_page(const std::string& url, const std::string& page)
{
    const std::string a = url_key(url), b = url_key(page);
    return !a.empty() && a == b;
}

#ifdef _WIN32
// One argument of a command line as CommandLineToArgvW (and the C runtime) read it back: in quotes; a quote is \",
// and backslashes count only before a quote - there (and at the end, before the closing quote) each is doubled.
// ("C:\dir\" quoted without that reads as C:\dir" and swallows the arguments after it.)
std::wstring quote_arg(const std::string& a)
{
    std::wstring out = L"\"";
    size_t slashes = 0;
    for(wchar_t c : widen(a)) {
        if(c == L'\\') { slashes++; continue; }
        if(c == L'"') { out.append(slashes * 2 + 1, L'\\'); out += c; }
        else { out.append(slashes, L'\\'); out += c; }
        slashes = 0;
    }
    out.append(slashes * 2, L'\\');
    return out + L"\"";
}
#endif

std::string trimmed(std::string s)
{
    while(!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t i = 0;
    while(i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) i++;
    return s.substr(i);
}

} // namespace designer_host
