#include "birch/audio.hpp"

#include <miniaudio.h>

namespace birch {
namespace {

class MiniaudioDevice final : public AudioDevice {
  public:
    explicit MiniaudioDevice(AudioMixer &mixer) {
        auto config = ma_device_config_init(ma_device_type_playback);
        config.playback.format = ma_format_f32;
        config.playback.channels = kAudioChannels;
        config.sampleRate = kAudioRate;
        config.periodSizeInFrames = 256;
        config.dataCallback = [](ma_device *device, void *out, const void *, ma_uint32 frames) {
            auto &mix = *static_cast<AudioMixer *>(device->pUserData);
            mix.render({static_cast<float *>(out), std::size_t{frames} * kAudioChannels});
        };
        config.pUserData = &mixer;
        initialized_ = ma_device_init(nullptr, &config, &device_) == MA_SUCCESS;
        if (initialized_) {
            format_ = {device_.playback.internalSampleRate, device_.playback.internalChannels,
                       device_.playback.internalPeriodSizeInFrames,
                       ma_get_format_name(device_.playback.internalFormat)};
            // An automatically selected dummy output is not live playback.
            playing_ = device_.pContext->backend != ma_backend_null &&
                       ma_device_start(&device_) == MA_SUCCESS;
        }
    }

    ~MiniaudioDevice() override {
        // Uninit stops and joins the callback before the owning app destroys the mix.
        if (initialized_)
            ma_device_uninit(&device_);
    }

    [[nodiscard]] bool active() const noexcept { return playing_; }
    const char *driver() const noexcept override { return ma_get_backend_name(device_.pContext->backend); }

    AudioDeviceFormat device_format() const noexcept override { return format_; }

  private:
    AudioDeviceFormat format_{};
    ma_device device_{};
    bool initialized_{}, playing_{};
};
} // namespace

std::unique_ptr<AudioDevice> open_audio_device(AudioMixer &mixer) {
    auto device = std::make_unique<MiniaudioDevice>(mixer);
    if (!device->active())
        return {};
    return device;
}

const char *audio_backend_name() noexcept { return "miniaudio"; }
} // namespace birch
