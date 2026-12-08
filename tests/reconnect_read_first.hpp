// A reconnect is a start (issue #452, rule A): after every (re)connect a driver takes writes only once it has read its
// whole map on THAT connection (Driver::link_polled); until then a write is refused ("not read yet"), the tag keeps its
// value, and the value is shown as without a connection (greyed: tag_device_offline). The rule is the shared driver
// layer's (driver.hpp); every PLC driver's test runs this against its own fake device, through a LinkProxy.
//
// The case of review 5 (re-check, P3): D100 = 5; the PLC goes away; another station sets 50; the PLC is back and its
// reads are slow; "inc" pressed right after the reconnect wrote 6 - the stale 5 plus one - over the 50, which was never
// shown.
#pragma once
#include <doctest.h>
#include <chrono>
#include <functional>
#include <string>
#include <thread>
#include "driver.hpp"
#include "link_proxy.hpp"
#include "lvgl_fixture.hpp"
#include "tag.hpp"
#include "util.hpp"
#include "write_tag.hpp"

namespace hmltest {

// cfg: the settings of the driver, its host and port the proxy's; it is started in drivers() (write_tag asks there),
// named "plc", and `t` (a number tag of its map, written) is its tag. device(): what the device holds for t now;
// set_device(v): another station writes v. before: what the device holds at the start (not 50, 51).
// window: the driver says it is connected before its first round of reading (Modbus, SLMP, FINS, S7, EtherNet/IP, the
// OPC UA client): with slow answers the moment between is seen and looked at. (false: a driver that says it only after a
// round that answered - there is no such moment; writes are still refused until the main loop has passed since the read.)
inline void check_reconnect_reads_first(Runtime& rt, LinkProxy& proxy, hml::json cfg, hml::Tag* t, const std::function<double()>& device,
                                        const std::function<void(double)>& set_device, double before, bool window, int slow_ms = 400)
{
    using namespace hml;
    cfg["name"] = "plc";
    hml::json arr = hml::json::array({ cfg });
    drivers().register_builtins();                               // (the registry write_tag and the greyed look ask)
    REQUIRE(drivers().load(&arr) == 1);
    t->set_device_driver("plc");
    Driver* d = drivers().all().at(0);
    // the driver's status_tag (a project's "PLC OK" lamp): 1 only once the map was read on the connection
    Tag* status = cfg.contains("status_tag") ? tags().find(cfg["status_tag"].get<std::string>()) : nullptr;
    REQUIRE(status != nullptr);
    auto pump_until = [&](const std::function<bool()>& pred, uint32_t ms) {          // (as the main loop)
        const auto t0 = std::chrono::steady_clock::now();
        for(;;) {
            rt.pump();
            if(pred()) return true;
            if(std::chrono::steady_clock::now() - t0 > std::chrono::milliseconds(ms)) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    };
    REQUIRE(rt.wait_writable(10000));
    REQUIRE(pump_until([&] { return t->get_number() == before; }, 5000));
    CHECK_FALSE(tag_device_offline(*t));
    REQUIRE(pump_until([&] { return status->get_number() == 1; }, 5000));

    // the device goes away; another station changes the value meanwhile
    const uint64_t e0 = d->link_epoch();
    proxy.away(true);
    REQUIRE(pump_until([&] { return d->link_state() == 0; }, 10000));
    CHECK(tag_device_offline(*t));
    CHECK_FALSE(d->link_read());
    REQUIRE(pump_until([&] { return status->get_number() == 0; }, 5000));
    set_device(50);
    proxy.slow(slow_ms);
    proxy.away(false);

    // back: the moment the connection is there - the main loop does not run meanwhile (as a busy screen)
    const auto t0 = std::chrono::steady_clock::now();
    while(!(d->link_state() == 1 && d->link_epoch() > e0)) {
        if(std::chrono::steady_clock::now() - t0 > std::chrono::seconds(20)) FAIL("the driver did not connect again");
        std::this_thread::yield();
    }
    CHECK_FALSE(d->takes_writes());                              // (it was true: the read of the first connection counted)
    if(window) {
        CHECK_FALSE(d->link_read());                             // the first round of this connection is still on its way
        rt.pump();                                               // (what the driver's thread set is seen)
        CHECK(status->get_number() == 0);                        // ... the status tag says no connection yet (it was 1 at the connect)
        CHECK_FALSE(d->link_read());
        CHECK(tag_device_offline(*t));                           // ... so the value is greyed: not shown as the device's (the OPC UA
                                                                 // client may have its subscription's first data already)
    }
    // a person presses "inc" now: refused, the tag keeps its value, nothing goes to the device
    const double shown = t->get_number();
    const WriteResult r = write_tag(*t, WriteInput::exact(Value::number(shown + 1)), { WriteFrom::Widget });
    CHECK_FALSE(r.ok());
    CHECK(r.step == WriteStep::Link);
    if(window) CHECK(r.not_read);
    CHECK(t->get_number() == shown);

    // the device read on this connection: its value is the truth, and writes go again - from it
    bool overwritten = false;
    REQUIRE(pump_until([&] { overwritten = overwritten || device() == before + 1; return d->takes_writes(); }, 20000));
    REQUIRE(pump_until([&] { return t->get_number() == 50; }, 5000));
    CHECK(d->link_read());
    CHECK_FALSE(tag_device_offline(*t));
    REQUIRE(pump_until([&] { return status->get_number() == 1; }, 5000));
    proxy.slow(0);
    CHECK(write_tag(*t, WriteInput::exact(Value::number(t->get_number() + 1)), { WriteFrom::Widget }).ok());
    REQUIRE(pump_until([&] { overwritten = overwritten || device() == before + 1; return device() == 51; }, 5000));
    CHECK_FALSE(overwritten);                                    // the stale value plus one never reached the device (5 + 1)
    CHECK(pump_until([&] { return t->get_number() == 51; }, 5000));      // (at the read after the write: #483)
    drivers().stop_all();
}

} // namespace hmltest
