#pragma once

#include "birch/path.hpp"
#include "birch/render.hpp"
#include "birch/ui_style.hpp"
#include <SDL3/SDL.h>

#include <array>
#include <fstream>
#include <iomanip>
#include <locale>
#include <optional>

namespace birch::app {

// Opt in per process. The preview belongs to a play session and never
// changes player preferences or automatically loads a previous experiment.
class GraphicsLab {
    struct Control {
        const char *name;
        float GraphicsProfile::*field;
        float low, high;
    };
    static constexpr std::array controls{
        Control{"Saturation", &GraphicsProfile::saturation, 0, 1.3F},
        Control{"Dark warmth", &GraphicsProfile::darkWarmth, -.4F, .4F},
        Control{"Light warmth", &GraphicsProfile::lightWarmth, -.4F, .4F},
        Control{"Lift", &GraphicsProfile::lift, -.2F, .2F},
        Control{"Sun shadows", &GraphicsProfile::shadows, 0, 1},
        Control{"Bloom", &GraphicsProfile::bloom, 0, 1},
        Control{"Soft blend", &GraphicsProfile::softBlend, 0, 1},
        Control{"Distance blur", &GraphicsProfile::distanceBlur, 0, 1},
        Control{"Ink outlines", &GraphicsProfile::outlines, 0, 1},
        Control{"Banding", &GraphicsProfile::banding, 0, 1}};
    struct Preset {
        std::string_view name;
        GraphicsProfile values;
    };
    static constexpr std::array presets{
        Preset{"Current", {}}, Preset{"Meadow", {1.18F, -.10F, .18F, .10F}},
        Preset{"Lantern", {1.08F, -.34F, .40F, .06F}}, Preset{"Steel", {.70F, -.30F, -.12F, -.08F}},
        Preset{"Experimental", {1.1F, 0, 0, 0, 1, .82F, 0, .66F, .56F, .44F}}};
    const char *game_;
    GraphicsProfile base_;
    bool enabled_{}, open_{}, compare_{};
    std::size_t row_{}, preset_{};
    std::optional<GraphicsProfile> trial_;
    GraphicsProfile previous_{};
    std::string_view notice_;

    bool transfer(bool save) {
        char *root = SDL_GetPrefPath("Birch", game_);
        if (!root)
            return false;
        const std::string path = std::string(root) + "graphics-v1.txt";
        SDL_free(root);
        if (save) {
            const auto temp = path + "." + std::to_string(SDL_GetTicksNS()) + ".tmp";
            std::ofstream file(path_from_utf8(temp), std::ios::trunc);
            if (!file)
                return false;
            file.imbue(std::locale::classic());
            file << "birch-graphics-3" << std::setprecision(9);
            const auto profile = trial_.value_or(base_);
            for (auto c : controls)
                file << ' ' << profile.*c.field;
            const auto &air = profile.air;
            file << ' ' << air.steps << ' ' << air.divisor << ' ' << air.localViews << ' '
                 << air.reach << ' ' << air.density << ' ' << air.tilePixels << ' '
                 << profile.scenePercent << ' ' << profile.sunMapOverride << '\n';
            file.close();
            if (file && SDL_RenamePath(temp.c_str(), path.c_str()))
                return true;
            SDL_RemovePath(temp.c_str());
            return false;
        }
        std::ifstream file(path_from_utf8(path));
        const auto read = parse(file);
        if (!read)
            return false;
        trial_ = read;
        return true;
    }

  public:
    explicit GraphicsLab(const char *game, GraphicsProfile defaults = {},
                         std::optional<GraphicsProfile> zone = {}, bool available = false)
        : game_(game), enabled_(available) {
        if (is_valid_graphics_profile(defaults))
            base_ = defaults;
        if (zone && is_valid_graphics_profile(*zone))
            base_ = *zone;
        if (const char *flag = SDL_getenv("BIRCH_GRAPHICS_LAB")) {
            enabled_ = available || std::string_view{flag} == "1";
            for (std::size_t i = 0; i < presets.size(); ++i)
                if (presets[i].name == flag) {
                    enabled_ = open_ = true;
                    trial_ = presets[i].values;
                    preset_ = i;
                }
        }
    }
    static std::optional<GraphicsProfile> parse(std::istream &file) {
        file.imbue(std::locale::classic());
        std::string version;
        GraphicsProfile profile;
        if (!(file >> std::setw(32) >> version) ||
            (version != "birch-graphics-1" && version != "birch-graphics-2" && version != "birch-graphics-3"))
            return {};
        for (auto c : controls)
            if (!(file >> profile.*c.field))
                return {};
        auto &air = profile.air;
        if (version != "birch-graphics-1" &&
            !(file >> air.steps >> air.divisor >> air.localViews >> air.reach >> air.density))
            return {};
        if (version == "birch-graphics-3" &&
            !(file >> air.tilePixels >> profile.scenePercent >> profile.sunMapOverride))
            return {};
        file >> std::ws;
        if (!file.eof() || !is_valid_graphics_profile(profile))
            return {};
        return profile;
    }
    bool visible() const {
        return open_;
    }
    bool overrides_profile() const {
        return compare_ || trial_.has_value();
    }
    GraphicsProfile resolve() const {
        return compare_ ? GraphicsProfile{} : trial_.value_or(base_);
    }
    bool event(const SDL_Event &e) {
        if (!enabled_)
            return false;
        if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
            compare_ = false;
        if (e.type != SDL_EVENT_KEY_DOWN && e.type != SDL_EVENT_KEY_UP)
            return false;
        const auto key = e.key.scancode;
        const bool down = e.type == SDL_EVENT_KEY_DOWN;
        if (key == SDL_SCANCODE_F12) {
            if (down && !e.key.repeat) {
                open_ = !open_;
                compare_ = false;
            }
            return true;
        }
        if (!open_)
            return false;
        if (key == SDL_SCANCODE_BACKSLASH) {
            compare_ = down;
            return true;
        }
        if (!down)
            return false;
        const auto &c = controls[row_];
        auto profile = trial_.value_or(base_);
        float &v = profile.*c.field;
        switch (key) {
        case SDL_SCANCODE_UP:
            row_ = (row_ + controls.size() - 1) % controls.size();
            return true;
        case SDL_SCANCODE_DOWN:
            row_ = (row_ + 1) % controls.size();
            return true;
        case SDL_SCANCODE_RIGHT:
        case SDL_SCANCODE_LEFT: {
            const float delta = (e.key.mod & SDL_KMOD_SHIFT) ? .1F : .01F;
            v = std::clamp(v + (key == SDL_SCANCODE_LEFT ? -delta : delta), c.low, c.high);
            break;
        }
        case SDL_SCANCODE_RETURN:
            if (e.key.repeat)
                return true;
            if (v != GraphicsProfile{}.*c.field) {
                previous_.*c.field = v;
                v = GraphicsProfile{}.*c.field;
            } else {
                v = previous_.*c.field;
                if (v == GraphicsProfile{}.*c.field)
                    v = c.high;
            }
            break;
        case SDL_SCANCODE_PAGEUP:
        case SDL_SCANCODE_PAGEDOWN:
            preset_ =
                (preset_ + (key == SDL_SCANCODE_PAGEUP ? presets.size() - 1 : 1)) % presets.size();
            profile = presets[preset_].values;
            break;
        case SDL_SCANCODE_V:
            if (e.key.repeat)
                return true;
            profile.air = profile.air.steps ? Volumetrics{} : Volumetrics{16, 2, 7, 32.F, .015F};
            if (profile.air.steps && profile.shadows == 0.F)
                profile.shadows = .75F;
            break;
        case SDL_SCANCODE_HOME:
            trial_.reset();
            previous_ = {};
            preset_ = 0;
            notice_ = "Session defaults";
            return true;
        case SDL_SCANCODE_F9:
        case SDL_SCANCODE_F10:
            if (!e.key.repeat) {
                const bool save = key == SDL_SCANCODE_F9;
                notice_ = transfer(save) ? (save ? "Saved locally" : "Loaded")
                                         : (save ? "Save failed" : "Missing or invalid profile");
            }
            return true;
        default:
            return false;
        }
        trial_ = profile;
        notice_ = {};
        return true;
    }
    void draw(DrawList &list, float width, float height, float fps, const GraphicsStatus &status,
              double gpuMs = 0) const {
        if (!open_)
            return;
        const float s = std::min({1.45F, width / 430, height / 466});
        const float x = width - 410 * s;
        const Color ink{.93F, .96F, 1, 1}, dim{.69F, .74F, .79F, 1}, accent{.49F, .90F, .75F, 1};
        ui::hud_rounded_fill(list, x, 10 * s, 400 * s, 444 * s, 9 * s, {.038F, .05F, .062F, .96F});
        const auto old = list.text_style;
        list.text_style = DrawList::TextStyle::modern;
        const auto label = [&](float u, float v, const std::string &text, float size, Color color) {
            list.text(x + u * s, v * s, text, size * s, color);
        };
        const auto requested = trial_.value_or(base_);
        const auto name = std::ranges::find(presets, requested, &Preset::values);
        label(15, 24, "Graphics lab", 2.1F, ink);
        label(214, 26,
              compare_                ? "Comparing Current"
              : name == presets.end() ? "Custom"
                                      : std::string(name->name),
              1.6F, accent);
        const auto tenths = std::lround(gpuMs * 10);
        const auto gpu =
            gpuMs > 0 ? std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " ms"
                      : "N/A";
        label(15, 53,
              std::to_string(static_cast<int>(fps + .5F)) + " FPS   GPU " + gpu + "   V  Air " +
                  std::to_string(status.active.air.steps),
              1.35F, dim);
        label(15, 73, "PgUp / PgDn   Preset", 1.36F, dim);
        label(259, 73, "Set       Active", 1.36F, dim);
        for (std::size_t i = 0; i < controls.size(); ++i) {
            const auto &c = controls[i];
            const float v = requested.*c.field, y = 99 + 25 * static_cast<float>(i);
            const bool available = i == 4 ? status.shadowsSupported
                                   : i == 7 || i == 8
                                       ? status.depthSupported && status.filtersSupported
                                   : i == 5 || i == 6 ? status.filtersSupported
                                                      : status.surfaceSupported;
            if (i == row_)
                list.rect(x + 7 * s, (y - 5) * s, 386 * s, 23 * s, {.16F, .24F, .24F, 1});
            label(15, y, c.name, 1.46F, i == row_ ? accent : ink);
            list.rect(x + 148 * s, (y + 4) * s, 94 * s, 4 * s, {.25F, .28F, .30F, 1});
            list.rect(x + 148 * s, (y + 4) * s, 94 * s * (v - c.low) / (c.high - c.low), 4 * s,
                      available ? accent : dim);
            const auto percent = [](float f) { return std::to_string(std::lround(f * 100)) + "%"; };
            label(259, y, percent(v), 1.42F, ink);
            label(331, y, available ? percent(status.active.*c.field) : "N/A", 1.42F,
                  available ? accent : dim);
        }
        label(15, 353, "Arrows   Adjust      Enter   Toggle", 1.42F, ink);
        label(15, 375, "Hold \\   Current      Home   Reset", 1.42F, ink);
        label(15, 397, "F9   Save     F10   Load     F12   Hide", 1.42F, ink);
        const auto hint = status.failure.empty() ? notice_ : status.failure;
        label(15, 424,
              hint.empty()
                  ? std::to_string(status.cachedTextureBytes / 1048576) + " MiB effects    " +
                        std::to_string(status.filterPasses) + " filter passes"
                  : std::string(hint.substr(0, 44)),
              1.32F, dim);
        list.text_style = old;
    }
};
} // namespace birch::app
