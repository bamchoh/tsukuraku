#pragma once
// Where a sound goes (issue #1005, stage 3; os/sound_types.hpp: Pcm and SoundOutput; sound.hpp: the sounds):
//   os/sound_output_win.cpp    the default sound device (PlaySound); no GPIO buzzer
//   os/sound_output_linux.cpp  ALSA - libasound is loaded when the runtime runs, so that it builds and starts on
//                              systems without it; a buzzer on a GPIO line (the character device, no library)
//   os/sound_output_none.cpp   neither (macOS ...)
#include <memory>
#include <string>

namespace hml {
class SoundOutput;
}

namespace hml::os {

// The sound device (Linux: the ALSA device, "default", "hw:0" ...). nullptr: err says why.
std::unique_ptr<SoundOutput> audio_output(const std::string& device, std::string* err);
// A buzzer on line `line` of the GPIO chip `chip` ("/dev/gpiochip0"). nullptr: err says why.
std::unique_ptr<SoundOutput> gpio_output(const std::string& chip, int line, bool active_low, std::string* err);

} // namespace hml::os
