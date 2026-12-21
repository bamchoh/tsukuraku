// os/serial.hpp on Windows.
#include "os/serial.hpp"

#include <algorithm>
#include <cstdlib>

#include <windows.h>
#include <initguid.h>
#include <devguid.h>
#include <setupapi.h>

namespace hml::os {

namespace {
std::string utf8(const wchar_t* w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if(n <= 1) return {};
    std::string s(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}
int com_number(const std::string& name) { return name.size() > 3 ? std::atoi(name.c_str() + 3) : 0; }
HANDLE handle_of(std::intptr_t h) { return reinterpret_cast<HANDLE>(h); }
} // namespace

std::vector<SerialPortInfo> serial_ports()
{
    std::vector<SerialPortInfo> out;
    HDEVINFO set = SetupDiGetClassDevsW(&GUID_DEVCLASS_PORTS, nullptr, nullptr, DIGCF_PRESENT);
    if(set == INVALID_HANDLE_VALUE) return out;
    SP_DEVINFO_DATA dev{};
    dev.cbSize = sizeof(dev);
    for(DWORD i = 0; SetupDiEnumDeviceInfo(set, i, &dev); i++) {
        HKEY key = SetupDiOpenDevRegKey(set, &dev, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
        if(key == INVALID_HANDLE_VALUE) continue;
        wchar_t port[64] = {};
        DWORD size = sizeof(port) - sizeof(wchar_t), type = 0;
        LONG rc = RegQueryValueExW(key, L"PortName", nullptr, &type, reinterpret_cast<BYTE*>(port), &size);
        RegCloseKey(key);
        if(rc != ERROR_SUCCESS || type != REG_SZ) continue;
        SerialPortInfo p;
        p.device = utf8(port);
        if(p.device.rfind("COM", 0) != 0) continue;                 // not LPT1 and the like
        wchar_t friendly[256] = {};
        if(SetupDiGetDeviceRegistryPropertyW(set, &dev, SPDRP_FRIENDLYNAME, nullptr, reinterpret_cast<BYTE*>(friendly), sizeof(friendly) - sizeof(wchar_t), nullptr))
            p.description = utf8(friendly);
        out.push_back(std::move(p));
    }
    SetupDiDestroyDeviceInfoList(set);
    std::sort(out.begin(), out.end(), [](const SerialPortInfo& a, const SerialPortInfo& b) { return com_number(a.device) < com_number(b.device); });
    return out;
}

bool serial_names_com() { return true; }

bool SerialPort::open(const std::string& device, int baud, int data_bits, char parity, int stop_bits, const std::string& describe, std::string& error)
{
    close();
    // "\\.\COM10" is needed above COM9 and works for all of them
    std::string name = device.rfind("\\\\.\\", 0) == 0 ? device : "\\\\.\\" + device;
    HANDLE h = CreateFileA(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if(h == INVALID_HANDLE_VALUE) { error = "cannot open " + device + " (error " + std::to_string(GetLastError()) + ")"; return false; }
    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    if(!GetCommState(h, &dcb)) { error = "not a serial port: " + device; CloseHandle(h); return false; }
    dcb.BaudRate = static_cast<DWORD>(baud);
    dcb.ByteSize = static_cast<BYTE>(data_bits);
    dcb.Parity = parity == 'E' ? EVENPARITY : parity == 'O' ? ODDPARITY : NOPARITY;
    dcb.fParity = parity != 'N';
    dcb.StopBits = stop_bits == 2 ? TWOSTOPBITS : ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fOutxCtsFlow = dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutX = dcb.fInX = FALSE;
    dcb.fNull = FALSE;
    dcb.fAbortOnError = FALSE;
    if(!SetCommState(h, &dcb)) { error = "the port does not accept " + describe; CloseHandle(h); return false; }
    h_ = reinterpret_cast<std::intptr_t>(h);
    discard_input();
    return true;
}

void SerialPort::close() { if(h_ != -1) { CloseHandle(handle_of(h_)); h_ = -1; } }

int SerialPort::read(std::uint8_t* buf, int max, std::uint32_t timeout_ms, std::string& error)
{
    if(h_ == -1) return -1;
    // return as soon as something is there, or after timeout_ms with nothing
    COMMTIMEOUTS to{};
    to.ReadIntervalTimeout = MAXDWORD;
    to.ReadTotalTimeoutMultiplier = timeout_ms ? MAXDWORD : 0;
    to.ReadTotalTimeoutConstant = timeout_ms;
    to.WriteTotalTimeoutConstant = 1000;
    SetCommTimeouts(handle_of(h_), &to);
    DWORD n = 0;
    if(!ReadFile(handle_of(h_), buf, static_cast<DWORD>(max), &n, nullptr)) { error = "read failed (error " + std::to_string(GetLastError()) + ")"; return -1; }
    return static_cast<int>(n);
}

bool SerialPort::write(const std::uint8_t* buf, int len, std::string& error)
{
    DWORD n = 0;
    if(h_ == -1 || !WriteFile(handle_of(h_), buf, static_cast<DWORD>(len), &n, nullptr) || n != static_cast<DWORD>(len)) {
        error = "write failed (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    return true;
}

void SerialPort::discard_input() { if(h_ != -1) PurgeComm(handle_of(h_), PURGE_RXCLEAR); }

} // namespace hml::os
