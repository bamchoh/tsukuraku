// os/serial.hpp on Linux and macOS.
#include "os/serial.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <map>

#include <fcntl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace hml::os {

std::vector<SerialPortInfo> serial_ports()
{
    std::vector<SerialPortInfo> out;
    std::error_code ec;
    // USB adapters: the name that stays the same whatever the order of plugging
    std::map<std::string, std::string> by_id;                       // /dev/ttyUSB0 -> /dev/serial/by-id/...
    for(const auto& e : fs::directory_iterator("/dev/serial/by-id", ec)) {
        fs::path real = fs::canonical(e.path(), ec);
        if(!ec) by_id[real.string()] = e.path().string();
    }
    ec.clear();
    for(const auto& e : fs::directory_iterator("/sys/class/tty", ec)) {
        const std::string name = e.path().filename().string();
        if(!fs::exists(e.path() / "device", ec)) continue;          // consoles, pseudo terminals: no hardware behind them
        std::string driver = fs::read_symlink(e.path() / "device" / "driver", ec).filename().string();
        ec.clear();
        SerialPortInfo p;
        p.device = "/dev/" + name;
        if(!fs::exists(p.device, ec)) continue;
        // Built-in ports: the 8250 driver lists ports that are not there (ttyS4 ... ttyS31).
        // Such a port can be opened but has no settings to read.
        if(name.rfind("ttyS", 0) == 0) {
            if(driver == "serial8250") continue;
            int fd = ::open(p.device.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
            if(fd >= 0) {
                termios t{};
                bool real = tcgetattr(fd, &t) == 0;
                ::close(fd);
                if(!real) continue;
            }
        }
        auto it = by_id.find(p.device);
        if(it != by_id.end()) {
            p.stable = it->second;
            // "usb-FTDI_USB_HS_SERIAL_CONVERTER_FTRTKAR0-if00-port0" -> "FTDI USB HS SERIAL CONVERTER FTRTKAR0"
            std::string d = fs::path(p.stable).filename().string();
            if(d.rfind("usb-", 0) == 0) d = d.substr(4);
            size_t cut = d.find("-if");
            if(cut != std::string::npos) d = d.substr(0, cut);
            std::replace(d.begin(), d.end(), '_', ' ');
            p.description = d;
        }
        else p.description = (driver.empty() || driver == "port") ? "built-in serial port" : driver;   // (newer kernels: always \"port\")
        out.push_back(std::move(p));
    }
    // adapters first (they are what gets plugged in for a PLC), then the built-in ports
    auto rank = [](const std::string& d) { return d.find("ttyUSB") != std::string::npos ? 0 : d.find("ttyACM") != std::string::npos ? 1 : 2; };
    std::sort(out.begin(), out.end(), [&](const SerialPortInfo& a, const SerialPortInfo& b) {
        return rank(a.device) != rank(b.device) ? rank(a.device) < rank(b.device) : a.device < b.device;
    });
    return out;
}

bool serial_names_com() { return false; }

namespace {
speed_t speed_of(int baud)
{
    switch(baud) {
        case 1200: return B1200;   case 2400: return B2400;   case 4800: return B4800;
        case 9600: return B9600;   case 19200: return B19200; case 38400: return B38400;
        case 57600: return B57600; case 115200: return B115200; case 230400: return B230400;
        default: return B0;
    }
}
} // namespace

bool SerialPort::open(const std::string& device, int baud, int data_bits, char parity, int stop_bits, const std::string& describe, std::string& error)
{
    close();
    int fd = ::open(device.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if(fd < 0) { error = "cannot open " + device + ": " + std::strerror(errno); return false; }
    termios t{};
    if(tcgetattr(fd, &t) != 0) { error = "not a serial port: " + device; ::close(fd); return false; }
    cfmakeraw(&t);
    speed_t sp = speed_of(baud);
    if(sp == B0) { error = "unsupported baud rate " + std::to_string(baud); ::close(fd); return false; }
    cfsetispeed(&t, sp);
    cfsetospeed(&t, sp);
    t.c_cflag &= ~static_cast<tcflag_t>(CSIZE | PARENB | PARODD | CSTOPB | CRTSCTS);
    t.c_cflag |= (data_bits == 7 ? CS7 : CS8) | CLOCAL | CREAD;
    if(parity != 'N') t.c_cflag |= PARENB;
    if(parity == 'O') t.c_cflag |= PARODD;
    if(stop_bits == 2) t.c_cflag |= CSTOPB;
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    if(tcsetattr(fd, TCSANOW, &t) != 0) { error = "the port does not accept " + describe; ::close(fd); return false; }
    h_ = fd;
    discard_input();
    return true;
}

void SerialPort::close() { if(h_ >= 0) { ::close(static_cast<int>(h_)); h_ = -1; } }

int SerialPort::read(std::uint8_t* buf, int max, std::uint32_t timeout_ms, std::string& error)
{
    if(h_ < 0) return -1;
    const int fd = static_cast<int>(h_);
    fd_set rd;
    FD_ZERO(&rd);
    FD_SET(fd, &rd);
    timeval tv{ static_cast<time_t>(timeout_ms / 1000), static_cast<suseconds_t>((timeout_ms % 1000) * 1000) };
    int r = select(fd + 1, &rd, nullptr, nullptr, &tv);
    if(r == 0) return 0;
    if(r < 0) { if(errno == EINTR) return 0; error = std::string("select: ") + std::strerror(errno); return -1; }
    ssize_t n = ::read(fd, buf, static_cast<size_t>(max));
    if(n < 0) { if(errno == EAGAIN || errno == EINTR) return 0; error = std::string("read: ") + std::strerror(errno); return -1; }
    if(n == 0) { error = "the port is gone (unplugged?)"; return -1; }     // readable but empty: hang-up
    return static_cast<int>(n);
}

bool SerialPort::write(const std::uint8_t* buf, int len, std::string& error)
{
    if(h_ < 0) return false;
    const int fd = static_cast<int>(h_);
    while(len > 0) {
        ssize_t n = ::write(fd, buf, static_cast<size_t>(len));
        if(n < 0) {
            if(errno == EAGAIN || errno == EINTR) { usleep(1000); continue; }
            error = std::string("write: ") + std::strerror(errno);
            return false;
        }
        buf += n; len -= static_cast<int>(n);
    }
    return true;
}

void SerialPort::discard_input() { if(h_ >= 0) tcflush(static_cast<int>(h_), TCIFLUSH); }

} // namespace hml::os
