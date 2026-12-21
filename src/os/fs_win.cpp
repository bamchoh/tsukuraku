// os/fs.hpp on Windows.
#include "os/fs.hpp"

#include <cstdlib>
#include <iterator>
#include <vector>

#include <windows.h>
#include <aclapi.h>

namespace fs = std::filesystem;

namespace hml::os {

const bool paths_ignore_case = true;

std::string home_dir()
{
    const char* home = std::getenv("USERPROFILE");
    return home && *home ? home : "";
}

fs::path user_cache_dir()
{
    std::error_code ec;
    const char* base = std::getenv("LOCALAPPDATA");
    return base && *base ? fs::u8path(base) / "hml" : fs::temp_directory_path(ec) / "hml";
}

std::string exe_dir()
{
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if(n == 0) return {};
    return fs::path(std::wstring(buf, n)).parent_path().generic_u8string();
}

// A file in a folder that everybody may read (keys/ next to the program) took that folder's rights - any user of the
// PC could read a private key and pose as this end. Only its owner (and SYSTEM) may now.
bool set_owner_only(const std::string& path)
{
    HANDLE tok = nullptr;
    if(!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    DWORD need = 0;
    GetTokenInformation(tok, TokenUser, nullptr, 0, &need);
    std::vector<unsigned char> buf(need ? need : 1);
    const bool got = GetTokenInformation(tok, TokenUser, buf.data(), need, &need) != 0;
    CloseHandle(tok);
    if(!got) return false;
    PSID me = reinterpret_cast<TOKEN_USER*>(buf.data())->User.Sid;
    SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
    PSID system = nullptr;
    if(!AllocateAndInitializeSid(&nt, 1, SECURITY_LOCAL_SYSTEM_RID, 0, 0, 0, 0, 0, 0, 0, &system)) return false;
    EXPLICIT_ACCESSW ea[2] = {};
    for(int i = 0; i < 2; i++) {
        ea[i].grfAccessPermissions = GENERIC_ALL;
        ea[i].grfAccessMode = SET_ACCESS;
        ea[i].grfInheritance = NO_INHERITANCE;
        ea[i].Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea[i].Trustee.TrusteeType = TRUSTEE_IS_USER;
        ea[i].Trustee.ptstrName = static_cast<LPWSTR>(i == 0 ? me : system);
    }
    PACL acl = nullptr;
    bool ok = SetEntriesInAclW(2, ea, nullptr, &acl) == ERROR_SUCCESS;
    if(ok) {
        std::wstring w = fs::u8path(path).wstring();
        ok = SetNamedSecurityInfoW(&w[0], SE_FILE_OBJECT, DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr, acl, nullptr) == ERROR_SUCCESS;
    }
    if(acl) LocalFree(acl);
    FreeSid(system);
    return ok;
}

void chmod_private_dir(const fs::path&) {}
void chmod_private_file(const fs::path&) {}

} // namespace hml::os
