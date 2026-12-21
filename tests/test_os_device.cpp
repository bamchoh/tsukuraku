// The device parts of the OS layer (issue #1005 stage 3): os/sys.hpp, os/serial.hpp, os/smartcard.hpp, os/tls.hpp,
// os/sound_output.hpp. Only what changes nothing on the machine: no clock, no backlight, no port is opened to be used
// (listing the ports opens a built-in Linux ttyS* for a moment to read its settings, as it always did).
#include <doctest.h>
#include "os/serial.hpp"
#include "os/smartcard.hpp"
#include "os/sound_output.hpp"
#include "os/sys.hpp"
#include "os/tls.hpp"
#include "sound.hpp"

#include <mbedtls/x509_crt.h>

#include <filesystem>

using namespace hml;

TEST_CASE("os/sys: local time, the process's CPU time and memory")
{
    std::tm tm{};
    REQUIRE(os::local_time(std::time_t(86400 * 365), tm));          // 1971-01-01 00:00 UTC: 1970 or 1971 in any zone
    CHECK((tm.tm_year == 70 || tm.tm_year == 71));
    const std::time_t now = std::time(nullptr);
    REQUIRE(os::local_time(now, tm));
    CHECK(tm.tm_year >= 126);

    const std::uint64_t a = os::process_cpu_us();
    volatile double x = 0;
    for(int i = 0; i < 2000000; i++) x = x + i * 0.5;
    CHECK(os::process_cpu_us() >= a);
    CHECK(os::process_memory_mb() >= 0.0);
#if defined(_WIN32) || defined(__linux__)
    CHECK(os::process_memory_mb() > 0.0);
#endif
#ifdef _WIN32
    CHECK_FALSE(os::system_settings_settable());                   // information only on the PC
    CHECK_FALSE(os::backlight_switchable());
    CHECK_FALSE(os::set_backlight(true));
#else
    CHECK(os::system_settings_settable());
#endif
}

TEST_CASE("os/serial: the ports are well-formed, a port that is not there is not opened")
{
    for(const os::SerialPortInfo& p : os::serial_ports()) {
        CAPTURE(p.device);
        CHECK(!p.device.empty());
        if(os::serial_names_com()) CHECK(p.device.rfind("COM", 0) == 0);
        else CHECK(p.device.rfind("/dev/", 0) == 0);
    }
    os::SerialPort port;
    CHECK_FALSE(port.is_open());
    std::string err;
    const std::string name = os::serial_names_com() ? "COM250" : "/dev/ttyHML_no_such_port";
    CHECK_FALSE(port.open(name, 9600, 8, 'N', 1, name + " 9600 8N1", err));
    CHECK(err.find("cannot open " + name) == 0);
    CHECK_FALSE(port.is_open());
    uint8_t buf[4] = { 1, 2, 3, 4 };
    CHECK(port.read(buf, sizeof buf, 0, err) == -1);
    CHECK_FALSE(port.write(buf, sizeof buf, err));
    port.discard_input();                                           // (closed: nothing happens)
    port.close();
}

TEST_CASE("os/smartcard: the numbers of PC/SC")
{
    CHECK(os::pcsc::success == 0);
    CHECK(os::pcsc::e_timeout == static_cast<os::pcsc::Result>(0x8010000A));
    CHECK(os::pcsc::e_no_readers == static_cast<os::pcsc::Result>(0x8010002E));
    CHECK(os::pcsc::state_unaware == 0);
    CHECK(os::pcsc::state_changed == 0x2);
    CHECK(os::pcsc::state_present == 0x20);
}

TEST_CASE("os/tls: the CAs of the system")
{
    const std::string file = os::system_ca_file();
#ifdef _WIN32
    CHECK(file.empty());
#endif
    if(!file.empty()) CHECK(std::filesystem::exists(file));
    mbedtls_x509_crt ca;
    mbedtls_x509_crt_init(&ca);
    const int n = os::load_system_ca(&ca);
    CHECK(n >= 0);
#ifdef _WIN32
    CHECK(n > 0);                                                   // (the ROOT store is never empty)
#endif
    mbedtls_x509_crt_free(&ca);
}

TEST_CASE("os/sound: a GPIO buzzer that cannot be had says why")
{
    std::string err;
    CHECK(os::gpio_output("/dev/gpiochip_hml_none", 3, false, &err) == nullptr);
    CHECK(!err.empty());
#ifndef __linux__
    CHECK(err == "a GPIO buzzer needs Linux");
#endif
}
