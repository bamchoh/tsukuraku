// os/sound_output.hpp on a system without a sound output the runtime knows (macOS ...).
#include "os/sound_output.hpp"

#include "os/sound_types.hpp"

namespace hml::os {

std::unique_ptr<SoundOutput> audio_output(const std::string& device, std::string* err)
{
    (void)device;
    if(err) *err = "no sound output on this system";
    return nullptr;
}

std::unique_ptr<SoundOutput> gpio_output(const std::string& chip, int line, bool active_low, std::string* err)
{
    (void)chip; (void)line; (void)active_low;
    if(err) *err = "a GPIO buzzer needs Linux";
    return nullptr;
}

} // namespace hml::os
