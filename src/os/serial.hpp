#pragma once
// Serial ports (issue #1005, stage 3): the ports of the machine and one opened port. os/serial_win.cpp (Windows: COM<n>,
// SetupAPI, CreateFile), os/serial_posix.cpp (Linux and macOS: /dev/tty..., /sys/class/tty, termios).
#include <cstdint>
#include <string>
#include <vector>

namespace hml::os {

struct SerialPortInfo {
    std::string device;        // what to write into "device": /dev/ttyUSB0, COM4
    std::string stable;        // Linux, USB adapters: the /dev/serial/by-id/... name ("" if none)
    std::string description;   // "FTDI USB HS SERIAL CONVERTER", "USB Serial Port (COM4)" ("" if unknown)
};

// The serial ports there are (Windows: by their number; elsewhere USB adapters first, then the built-in ports).
std::vector<SerialPortInfo> serial_ports();

// How the ports of this system are called: true COM<n> (Windows), false /dev/tty<...>.
bool serial_names_com();

// One serial port, raw: no flow control, read() returns what has come.
class SerialPort {
public:
    SerialPort() = default;
    ~SerialPort() { close(); }
    SerialPort(const SerialPort&) = delete;
    SerialPort& operator=(const SerialPort&) = delete;

    // Opens device with the settings (data_bits 7 | 8, parity 'N' | 'E' | 'O', stop_bits 1 | 2) and drops what was
    // waiting. describe: the settings in words, for the error ("/dev/ttyUSB0 9600 8N1"). False: error says why.
    bool open(const std::string& device, int baud, int data_bits, char parity, int stop_bits, const std::string& describe, std::string& error);
    void close();
    bool is_open() const { return h_ != -1; }
    // Bytes read (>= 1), 0 when nothing came within timeout_ms, -1 on an error (error says it).
    int read(std::uint8_t* buf, int max, std::uint32_t timeout_ms, std::string& error);
    bool write(const std::uint8_t* buf, int len, std::string& error);
    void discard_input();                                   // drop what is waiting

private:
    std::intptr_t h_ = -1;                                  // HANDLE (INVALID_HANDLE_VALUE is -1) / a file descriptor
};

} // namespace hml::os
