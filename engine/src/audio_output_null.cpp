#include "birch/audio.hpp"

namespace birch {
std::unique_ptr<AudioDevice> open_audio_device(AudioMixer &) { return {}; }
const char *audio_backend_name() noexcept { return "disabled"; }
}
