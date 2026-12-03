#include "project_files.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include "project_archive.hpp"
#include "transfer.hpp"

namespace fs = std::filesystem;

namespace hml {

namespace {
bool inside(const fs::path& p, const fs::path& root)
{
    const std::string a = p.generic_u8string(), b = root.generic_u8string();
    if(b.empty() || a.size() <= b.size()) return false;
#ifdef _WIN32
    auto lower = [](std::string s) { for(char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
    if(lower(a.substr(0, b.size())) != lower(b)) return false;
#else
    if(a.compare(0, b.size(), b) != 0) return false;
#endif
    return b.back() == '/' || a[b.size()] == '/';
}
} // namespace

std::string project_csv_path(const std::string& requested, const std::string& project_dir, std::string* why)
{
    auto no = [&](const std::string& m) { if(why) *why = "\"" + requested + "\": " + m; return std::string(); };
    if(why) why->clear();
    std::string r = requested;
    while(!r.empty() && std::isspace(static_cast<unsigned char>(r.back()))) r.pop_back();
    while(!r.empty() && std::isspace(static_cast<unsigned char>(r.front()))) r.erase(0, 1);
    if(r.empty()) return "";
    std::string ext = r.size() >= 4 ? r.substr(r.size() - 4) : "";
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if(ext != ".csv") return no("only a .csv file (a project may not write or read other files)");
    std::string rel;
    if(project_rel_path(r, &rel)) return (fs::u8path(project_dir) / fs::u8path(rel)).u8string();
    std::error_code ec;
    const fs::path abs = fs::u8path(r);
    if(abs.is_absolute()) {
        const fs::path p = fs::weakly_canonical(abs, ec);
        std::error_code e1;
        const fs::path pd = fs::weakly_canonical(fs::u8path(project_dir), e1);
        if(!ec && !e1 && inside(p, pd)) return p.u8string();
        if(!ec)
            for(const std::string& loc : transfer_locations()) {
                std::error_code e2;
                const fs::path root = fs::weakly_canonical(fs::u8path(loc), e2);
                if(!e2 && inside(p, root)) return p.u8string();
            }
    }
    return no("only inside the project folder or on a USB drive");
}

} // namespace hml
