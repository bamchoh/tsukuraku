// Rule A (issue #452): the OFF of a held button ("on_release", written under HeldRelease) that the device REFUSES while
// connected - a Modbus exception, an SLMP / FINS end code, an S7 / CIP / OPC UA status - is shown at once and stays
// ("Not sent: <tag> (refused by the device)"); it is never asked again by itself, also when the device takes writes again:
// the person decides and presses again. The rule is the shared driver layer's (Driver::write_done); every PLC driver's
// test runs this against its own fake device.
#pragma once
#include <doctest.h>
#include <functional>
#include <string>
#include <vector>
#include "driver.hpp"
#include "lvgl_fixture.hpp"
#include "tag.hpp"
#include "util.hpp"
#include "write_watch.hpp"

namespace hmltest {

// jog: a bool tag of the one driver of rt, connected. plc_on: the device holds the ON. refuse(true / false): the device
// refuses writes from now on / takes them again.
inline void check_refused_release_is_shown_and_not_asked_again(Runtime& rt, hml::Tag* jog, const std::function<bool()>& plc_on, const std::function<void(bool)>& refuse)
{
    using namespace hml;
    REQUIRE(rt.drivers.all().size() == 1);
    auto wait = [&](const std::function<bool()>& pred, uint32_t ms) {      // (as the main loop)
        const uint32_t t0 = millis();
        for(;;) {
            tags().dispatch(false);
            if(pred()) return true;
            if(millis() - t0 > ms) return false;
            sleep_ms(5);
        }
    };
    auto refused_shown = [&] {
        for(const WriteNotice& n : write_notices(millis(), kWriteNoticeMs))
            if(n.tag == jog->name() && n.why == WriteProblem::Refused && n.lasting) return true;
        return false;
    };
    REQUIRE(rt.wait_writable());
    write_notices_clear();
    jog->set_number(1, nullptr);                                 // the press
    REQUIRE(wait(plc_on, 3000));

    refuse(true);
    { HeldRelease release; jog->set_number(0, nullptr); }        // the finger is lifted ("on_release"): refused
    REQUIRE(wait(refused_shown, 3000));
    CHECK(plc_on());

    refuse(false);                                               // the device takes writes again: nothing goes out by itself
    wait([] { return false; }, 2500);
    CHECK(plc_on());
    CHECK(refused_shown());

    jog->set_number(1, nullptr);                                 // the person presses again ...
    REQUIRE(wait([&] { return !refused_shown(); }, 3000));      // (taken: the sign goes)
    { HeldRelease release; jog->set_number(0, nullptr); }        // ... and lets go
    REQUIRE(wait([&] { return !plc_on(); }, 3000));
    REQUIRE(wait([&] { return jog->get_number() == 0; }, 3000));
    write_notices_clear();
}

} // namespace hmltest
