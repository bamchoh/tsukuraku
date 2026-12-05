// The OFF of a held button ("on_release", written under MustArrive) that the device REFUSES - a Modbus exception, an
// SLMP / FINS end code, an S7 / CIP / OPC UA status - is not given up: it stays kept, the screen keeps "Release waiting
// to be sent", it is asked again, and it arrives when the device takes it (review 5, SAF3). The rule is the shared
// driver layer's (Driver::write_done); every PLC driver's test runs this against its own fake device.
#pragma once
#include <doctest.h>
#include <functional>
#include <string>
#include <vector>
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "tag.hpp"
#include "util.hpp"

namespace hmltest {

// jog: a bool tag of the one driver of rt, connected. plc_on: the device holds the ON. refuse(true / false): the device
// refuses writes from now on / takes them again.
inline void check_refused_release_is_asked_again(Runtime& rt, hml::Tag* jog, const std::function<bool()>& plc_on, const std::function<void(bool)>& refuse)
{
    using namespace hml;
    REQUIRE(rt.drivers.all().size() == 1);
    Driver* d = rt.drivers.all()[0];
    const std::vector<std::string> waiting{ jog->name() };
    auto wait = [&](const std::function<bool()>& pred, uint32_t ms) {      // (as the main loop: the tags, then the drivers)
        const uint32_t t0 = millis();
        for(;;) {
            tags().dispatch(false);
            rt.drivers.poll(millis());
            if(pred()) return true;
            if(millis() - t0 > ms) return false;
            sleep_ms(5);
        }
    };
    REQUIRE(rt.wait_writable());
    write_notices_clear();
    jog->set_number(1, nullptr);                                 // the press
    REQUIRE(wait(plc_on, 3000));

    refuse(true);
    { MustArrive release; jog->set_number(0, nullptr); }         // the finger is lifted ("on_release"): refused
    REQUIRE(wait([&] { return d->kept_refused() == waiting; }, 3000));
    CHECK(plc_on());
    CHECK(d->kept_writes() == waiting);                          // (the badge: "Release waiting to be sent: jog (refused by the device)")
    // asked again after a second, refused again: still kept, and not told as "Not sent" - it is still wanted
    wait([] { return false; }, 1300);
    CHECK(d->kept_refused() == waiting);
    CHECK(d->kept_writes() == waiting);
    CHECK(plc_on());
    for(const WriteNotice& n : write_notices(millis(), 60000)) CHECK(n.tag != jog->name());

    refuse(false);                                               // the device takes writes again: the OFF arrives by itself
    REQUIRE(wait([&] { return !plc_on() && d->kept_writes().empty(); }, 9000));
    CHECK(d->kept_refused().empty());
    REQUIRE(wait([&] { return jog->get_number() == 0; }, 3000));
    write_notices_clear();
}

} // namespace hmltest
