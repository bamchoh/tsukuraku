// os/sound_output.hpp on Windows: the default sound device (PlaySound).
#include "os/sound_output.hpp"

#include "os/sound_types.hpp"

#include <windows.h>
#include <mmsystem.h>

namespace hml::os {
namespace {

class WinOutput final : public SoundOutput {
public:
    ~WinOutput() override { stop(); }
    std::string name() const override { return "Windows sound"; }
    bool start(const Pcm& pcm, std::string* err) override
    {
        // (the memory is played from while it sounds: the old sound is stopped before its memory goes)
        ::PlaySoundA(nullptr, nullptr, 0);
        wav_ = wav_encode(pcm);
        if(::PlaySoundA(wav_.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT)) return true;
        if(err) *err = "Windows could not play the sound (no sound device?)";
        return false;
    }
    void stop() override { ::PlaySoundA(nullptr, nullptr, 0); }

private:
    std::string wav_;
};

} // namespace

std::unique_ptr<SoundOutput> audio_output(const std::string& device, std::string* err)
{
    (void)device;
    if(::waveOutGetNumDevs() == 0) { if(err) *err = "Windows has no sound device"; return nullptr; }
    return std::make_unique<WinOutput>();
}

std::unique_ptr<SoundOutput> gpio_output(const std::string& chip, int line, bool active_low, std::string* err)
{
    (void)chip; (void)line; (void)active_low;
    if(err) *err = "a GPIO buzzer needs Linux";
    return nullptr;
}

} // namespace hml::os
