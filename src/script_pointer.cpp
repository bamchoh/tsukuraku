#include "script_pointer.hpp"
#include "util.hpp"

namespace hml {

lv_indev_t* ScriptPointer::create(uint32_t (*now)())
{
    now_ = now ? now : &hml::millis;
    lv_indev_t* indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_user_data(indev, this);
    lv_indev_set_read_cb(indev, [](lv_indev_t* i, lv_indev_data_t* d) {
        auto* self = static_cast<ScriptPointer*>(lv_indev_get_user_data(i));
        self->read(self->now_(), d);
    });
    return indev;
}

void ScriptPointer::read(uint32_t now_tick, lv_indev_data_t* data)
{
    const uint32_t now = now_tick - start_;
    data->state = LV_INDEV_STATE_RELEASED;
    if(!active_) {
        for(Entry& e : clicks_) {
            if(!e.done && now >= e.c.at_ms) { active_ = &e; break; }
        }
        if(!active_) return;
    }
    Entry& e = *active_;
    data->point.x = e.c.x;
    data->point.y = e.c.y;
    if(e.reads >= 2 && now >= e.c.at_ms + e.c.hold_ms) {
        // released where it was pressed; this read is the release LVGL sees before the next click
        e.done = true;
        active_ = nullptr;
        return;
    }
    data->state = LV_INDEV_STATE_PRESSED;
    e.reads++;
}

} // namespace hml
