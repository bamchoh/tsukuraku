// os/disk.hpp on Windows.
#include "os/disk.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace hml::os {

bool flush_to_disk(const std::filesystem::path& what, bool folder)
{
    if(folder) return true;                      // (NTFS keeps its folders in its journal)
    HANDLE h = CreateFileW(what.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if(h == INVALID_HANDLE_VALUE) return false;
    const bool ok = FlushFileBuffers(h) != 0;
    CloseHandle(h);
    return ok;
}

bool cap_log_file(int fd, long long max_bytes)
{
    (void)fd; (void)max_bytes;
    return false;
}

void sync_all() {}

bool removable_drive_roots(std::vector<std::string>& out)
{
    const DWORD drives = GetLogicalDrives();
    for(int i = 0; i < 26; i++) {
        if(!(drives & (1u << i))) continue;
        const char root[] = { static_cast<char>('A' + i), ':', '\\', '\0' };
        if(GetDriveTypeA(root) == DRIVE_REMOVABLE) out.push_back(root);
    }
    return true;
}

const bool mounts_usb_itself = false;

} // namespace hml::os
