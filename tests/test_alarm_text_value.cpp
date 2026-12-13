// An alarm's "value" / "suppress_value" written as a text for a bool tag: "true" / "on" are 1, "false" / "off" 0 (#720).
// The designer's value field writes what is typed as a text; atof made "true" 0 and the alarm was turned round.
#include <doctest.h>
#include "alarm.hpp"
#include "lvgl_fixture.hpp"
#include "temp_dir.hpp"

using namespace hml;
using hmltest::Runtime;

TEST_SUITE("safety") {

TEST_CASE("alarm: \"value\": \"true\" on a bool tag is raised when the tag is true, not when it is false (#720)")
{
    Runtime rt;
    hmltest::TempDir tmp("hml_alarm_text_value");
    struct Clear { ~Clear() { alarms().clear(); } } clear;
    Tag* run = rt.tag("run", TagType::Bool, 0);
    Tag* temp = rt.tag("temp", TagType::Float, 90);
    Tag* hold = rt.tag("hold", TagType::Bool, 0);
    const json cfg = json::parse(R"({ "items": [
        { "name": "on", "tag": "run", "condition": "eq", "value": "true" },
        { "name": "off", "tag": "run", "condition": "eq", "value": "OFF" },
        { "name": "hot", "tag": "temp", "condition": "gt", "value": 80, "suppress_tag": "hold", "suppress_condition": "eq", "suppress_value": "on" } ] })");
    REQUIRE(alarms().load(&cfg, tmp.path().generic_string(), false, nullptr) == 3);
    rt.advance(2000);                                         // (past the wait for the first value of a tag of the HMI)
    CHECK_FALSE(alarms().active("on"));                       // run is false: was raised ("true" was 0)
    CHECK(alarms().active("off"));
    CHECK(alarms().active("hot"));                            // hold is false: not suppressed
    run->set(Value::number(1, TagType::Bool), nullptr);
    hold->set(Value::number(1, TagType::Bool), nullptr);
    rt.advance(100);
    CHECK(alarms().active("on"));                             // was missed
    CHECK_FALSE(alarms().active("off"));
    CHECK_FALSE(alarms().active("hot"));                      // suppressed while hold is on
    (void)temp;
}

} // TEST_SUITE
