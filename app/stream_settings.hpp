#pragma once
#include <algorithm>
#include <array>
#include <charconv>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace birch::app {
// A preset is a copy of editable values. The scheduler never sees a quality index.
struct StreamSettings {
    int radius, retention, cells, ramMiB, gpuMiB, uploadMiB, workerCap, workers, warmup, commitUs;
    constexpr bool operator==(const StreamSettings &) const = default;
};

struct StreamPreset {
    std::string_view name, key, target;
    StreamSettings values;
};

inline constexpr std::array streamPresets{
    StreamPreset{"Basic", "basic", "Default", {4, 2, 64, 640, 0, 2, 4, 0, 4, 2000}},
    StreamPreset{"Ultra", "ultra", "16 GB", {12, 4, 256, 6144, 0, 8, 8, 0, 4, 2000}},
    StreamPreset{"Extreme", "extreme", "32 GB", {24, 4, 256, 16384, 0, 16, 12, 0, 4, 2000}},
    StreamPreset{"Psychotic", "psychotic", "64 GB", {44, 6, 256, 32768, 0, 32, 16, 0, 4, 2000}},
};

inline constexpr const StreamPreset *preset_for(StreamSettings value) {
    for (const auto &preset : streamPresets)
        if (preset.values == value) return &preset;
    return nullptr;
}

inline constexpr std::string_view stream_name(StreamSettings value) {
    if (const auto *preset = preset_for(value)) return preset->name;
    return "Custom";
}

inline constexpr StreamSettings cycle_preset(StreamSettings value, int direction) {
    const auto *p = preset_for(value);
    const auto count = static_cast<int>(streamPresets.size());
    const auto old = p ? static_cast<int>(p - streamPresets.data()) : (direction > 0 ? -1 : 0);
    return streamPresets[static_cast<std::size_t>((old + direction + count) % count)].values;
}

inline constexpr std::optional<StreamSettings> parse_terrain_quality(std::string_view name) {
    for (const auto &preset : streamPresets)
        if (preset.key == name) return preset.values;
    if (name == "standard") return streamPresets[0].values;
    if (name == "high") return StreamSettings{8, 2, 64, 1536, 0, 4, 8, 0, 8, 2000};
    return {};
}

struct StreamField {
    std::string_view flag, label;
    int StreamSettings::*member;
    int minimum, maximum, step;
    constexpr bool valid(int n) const {
        if (member == &StreamSettings::cells) return n == 64 || n == 128 || n == 256;
        if (member == &StreamSettings::gpuMiB && n == 0) return true;
        return n >= minimum && n <= maximum;
    }
    void adjust(StreamSettings &s, int delta) const {
        auto &v = s.*member;
        if (member == &StreamSettings::cells)
            v = std::clamp(delta > 0 ? v * 2 : v / 2, minimum, maximum);
        else if (member == &StreamSettings::gpuMiB && v <= minimum && delta < 0)
            v = 0;
        else
            v = std::clamp(v + delta * step, minimum, maximum);
    }
};

inline constexpr std::array streamFields{
    StreamField{"--detail-radius", "Detail radius (columns)", &StreamSettings::radius, 2, 64, 1},
    StreamField{"--retain-extra", "Extra retention (columns)", &StreamSettings::retention, 0, 8, 1},
    StreamField{"--stream-cells", "Region width (cells)", &StreamSettings::cells, 64, 256, 64},
    StreamField{"--terrain-ram-mib", "Terrain RAM (MiB)", &StreamSettings::ramMiB, 256, 49152, 256},
    StreamField{"--terrain-gpu-mib", "Terrain GPU (MiB)", &StreamSettings::gpuMiB, 512, 32768, 256},
    StreamField{"--upload-mib", "Upload per pump (MiB)", &StreamSettings::uploadMiB, 1, 64, 1},
    StreamField{"--worker-cap", "Auto worker limit", &StreamSettings::workerCap, 2, 16, 1},
    StreamField{"--stream-workers", "Fixed workers", &StreamSettings::workers, 0, 16, 1},
    StreamField{"--warmup-radius", "Spawn radius (columns)", &StreamSettings::warmup, 1, 12, 1},
    StreamField{"--commit-us", "Commit budget (us)", &StreamSettings::commitUs, 250, 8000, 250},
};

inline std::optional<int> stream_number(const StreamField &field, std::string_view text) {
    int v{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), v);
    if (error != std::errc{} || end != text.data() + text.size() || !field.valid(v)) return {};
    return v;
}

struct StreamOverrides {
    std::optional<StreamSettings> preset;
    std::array<std::optional<int>, streamFields.size()> fields{};
    bool parse(std::string_view flag, std::string_view arg) {
        if (flag == "--terrain-quality") {
            preset = parse_terrain_quality(arg);
            if (!preset) throw std::invalid_argument("Unknown terrain preset: " + std::string(arg));
            return true;
        }
        for (std::size_t i = 0; i < fields.size(); ++i) {
            if (flag != streamFields[i].flag) continue;
            fields[i] = stream_number(streamFields[i], arg);
            if (!fields[i]) throw std::invalid_argument("Invalid value for " + std::string(flag));
            return true;
        }
        return false;
    }
    void apply(StreamSettings &s) const {
        if (preset) s = *preset;
        for (std::size_t i = 0; i < fields.size(); ++i)
            if (fields[i]) s.*streamFields[i].member = *fields[i];
    }
};

inline constexpr std::string_view streamHelp =
    "[--terrain-quality basic|ultra|extreme|psychotic] [--detail-radius 2-64] [--retain-extra 0-8] "
    "[--stream-cells 64|128|256] [--terrain-ram-mib 256-49152] [--terrain-gpu-mib 0|512-32768] "
    "[--upload-mib 1-64] [--worker-cap 2-16] [--stream-workers 0-16] [--warmup-radius 1-12] "
    "[--commit-us 250-8000] ";

inline constexpr std::size_t terrain_workers(StreamSettings s, unsigned logicalCores) {
    if (s.workers) return static_cast<std::size_t>(s.workers);
    const auto usable = std::max(2U, (logicalCores ? logicalCores : 8U) / 2);
    return std::min(static_cast<unsigned>(s.workerCap), usable);
}
} // namespace birch::app
