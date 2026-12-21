#include "serial_ports.hpp"
#include "util.hpp"

#include <algorithm>
#include <cctype>

namespace hml {

std::vector<SerialPortInfo> list_serial_ports() { return os::serial_ports(); }

std::string serial_name_problem(const std::string& device)
{
    std::string name = device;
    if(name.rfind("\\\\.\\", 0) == 0) name = name.substr(4);
    const bool windows_name = name.size() > 3 && iequals(name.substr(0, 3), "COM") &&
                              std::all_of(name.begin() + 3, name.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
    const bool linux_name = !device.empty() && device[0] == '/';
    std::string msg;
    if(os::serial_names_com()) {
        if(!linux_name) return {};
        msg = "'" + device + "' is a Linux port name; on Windows a port is called COM<n>.";
    }
    else {
        if(!windows_name) return {};
        msg = "'" + device + "' is a Windows port name; on this system a port is called /dev/tty<...>.";
    }
    std::string here;
    for(const SerialPortInfo& p : list_serial_ports()) here += (here.empty() ? "" : ", ") + p.device;
    msg += here.empty() ? " No serial port was found here." : " Ports here: " + here + ".";
    msg += " Set the port for this machine in its local settings (System > Driver page, or the designer's \"device on this PC\").";
    return msg;
}

} // namespace hml
