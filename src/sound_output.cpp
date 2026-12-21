// Where a sound goes (sound.hpp): the outputs of each system are in os/sound_output_*.cpp (os/sound_output.hpp).
#include "sound.hpp"

#include "os/sound_output.hpp"

namespace hml {

std::unique_ptr<SoundOutput> make_audio_output(const std::string& device, std::string* err) { return os::audio_output(device, err); }

std::unique_ptr<SoundOutput> make_gpio_output(const std::string& chip, int line, bool active_low, std::string* err)
{
    return os::gpio_output(chip, line, active_low, err);
}

} // namespace hml
