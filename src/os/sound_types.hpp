#pragma once
// What a sound output plays and the output itself (sound.hpp has the rest of the sounds; os/sound_output.hpp makes the
// outputs of each system). Here so that os/ does not need the runtime's headers.
#include <cstdint>
#include <string>
#include <vector>

namespace hml {

struct Pcm {
    int rate = 22050;
    int channels = 1;
    std::vector<int16_t> samples;         // interleaved
    std::vector<int> pattern;             // a buzzer: on, off, on ... in ms
    int duration_ms() const { return rate > 0 && channels > 0 ? static_cast<int>(static_cast<int64_t>(samples.size()) / channels * 1000 / rate) : 0; }
};

// The samples as the bytes of a WAV file (sound.cpp)
std::string wav_encode(const Pcm& pcm);

// Where the sound goes. start() does not wait for the sound to end; a new start() replaces what plays.
class SoundOutput {
public:
    virtual ~SoundOutput() = default;
    virtual std::string name() const = 0;
    virtual bool start(const Pcm& pcm, std::string* err) = 0;
    virtual void stop() = 0;
};

} // namespace hml
