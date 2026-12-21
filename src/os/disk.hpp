#pragma once
// Disks and the volumes on them (issue #1005, stage 2): writing a file through to the disk, the upper bound of a log
// file, the removable drives. Windows: os/disk_win.cpp; Linux and macOS: os/disk_posix.cpp; what only Linux has:
// os/disk_linux.cpp (os/disk_none.cpp elsewhere).
#include <filesystem>
#include <string>
#include <vector>

namespace hml::os {

// The bytes of a file on the disk itself, not only in the cache of the OS (#725). what: a file, or (folder) the folder
// whose entry a rename changed. False when it could not be done. Windows: a folder needs nothing (NTFS keeps its folders
// in its journal); Linux: fsync; elsewhere: nothing is done (true).
bool flush_to_disk(const std::filesystem::path& what, bool folder);

// The upper bound of a log file (Linux): when the regular file fd, opened for appending, has max_bytes or more, what is
// in it is copied to the file of the same name with ".1" at its end and it is emptied. True when it was emptied. Always
// false elsewhere.
bool cap_log_file(int fd, long long max_bytes);

// Everything the OS has in its cache written to the disks (sync). Nothing on Windows.
void sync_all();

// Windows: true, with the roots of the removable drives ("E:\"). Elsewhere false: the caller asks lsblk.
bool removable_drive_roots(std::vector<std::string>& out);

// Whether the runtime mounts and unmounts USB memories itself (udisksctl); on Windows the system does it.
extern const bool mounts_usb_itself;

} // namespace hml::os
