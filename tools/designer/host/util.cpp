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

bool write_text(const fs::path& p, const std::string& text)
{
    std::error_code ec;
    if(p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if(!f) return false;
    f << text;
    return f.good();
}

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

std::string trimmed(std::string s)
{
    while(!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t i = 0;
    while(i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) i++;
    return s.substr(i);
}

} // namespace designer_host
