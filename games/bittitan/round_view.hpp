#pragma once
#include "game.hpp"

namespace bittitan {
// Keep keyboard shortcuts, card hit testing and portraits in the same order.
// Breakers excludes Viper because its core deploys interceptor drones.
inline constexpr std::array breakersTitans{Chassis::light, Chassis::lynx, Chassis::medium,
                                           Chassis::ion, Chassis::heavy, Chassis::ares};
inline std::span<const Chassis> titan_cards(const DominationMatch &match) {
    if (match.demolition())
        return breakersTitans;
    if (match.ground_only())
        return TitanClass::vehicles.first(TitanClass::walkers);
    return TitanClass::vehicles;
}

struct MapView {
    std::string_view name, title, image;
    HarborTime time = HarborTime::day;
};
inline constexpr std::array mapViews{
    MapView{"Downtown", "Downtown", "map-downtown.png", HarborTime::night},
    MapView{"Cinder Basin", "Cinder Basin", "map-basin.png"},
    MapView{"New Eden", "New Eden - Noctis Labyrinthus - Mars", "map-eden.png"},
    MapView{"Firing Range", "Firing Range", "map-range.png"},
    MapView{"Pilot's Gauntlet", "Pilot's Gauntlet", "map-gauntlet.png"},
    MapView{"Heavenfall", "Heavenfall - Orbital Transit", "map-heavenfall.png"},
    MapView{"Olympus", "Olympus Mons - Mars", "map-olympus.png"},
    MapView{"Fissure", "Fissure - Cordillera Darwin - Chile", "map-fissure.png"},
    // The queue uses a day view for Downtown. Loading and results
    // keep the original artwork via the first matching name.
    MapView{"Downtown", "Downtown", "map-downtown-day.png"},
    MapView{"Roam", "Roam", "map-roam.png"},
    MapView{"Uplink", "Uplink - Cordillera Azul - Peru", "map-uplink.png"},
    MapView{"Breakers", "Breakers - Salvage Dock - Mars", "map-breakers.png"}};
static_assert(mapViews.size() <= birch::Renderer::backdropSlots);

inline unsigned map_image(std::string_view name, std::optional<HarborTime> time = {}) {
    const auto view = std::ranges::find_if(mapViews, [&](const MapView &v) {
        return v.name == name && (!time || v.time == *time);
    });
    return view == mapViews.end() ? 0 : unsigned(view - mapViews.begin()) + 1;
}

struct RoundPanel {
    const DominationMatch &match;
    float scale, left, top;
    RoundPanel(const DominationMatch &m, const birch::Renderer &renderer)
        : match(m), scale(std::min(renderer.width() / 820.F, renderer.height() / 570.F)),
          left((renderer.width() - 768 * scale) * .5F),
          top((renderer.height() - 530 * scale) * .5F) {}
    bool replay() const {
        return match.results() && !match.online;
    }
    int buttons() const {
        return replay() ? 3 : 2;
    }
    bool can_switch() const {
        return match.results() && match.roster[match.local].participated;
    }
    bool switch_hit(float x, float y) const;
    int hit(float x, float y) const;
    void draw(birch::DrawList &ui, const birch::Renderer &renderer, int focus, bool roster) const;
};

inline bool in_round_panel(const Game &game) {
    return game.domination() && !game.match().opening() && !game.match().live();
}

void draw_loading_screen(birch::Renderer &renderer, std::string_view location,
                         std::string_view stage, float seconds, std::optional<float> upload = {});
bool opening_camera(const DominationMatch &match, birch::CameraView &camera);
void draw_countdown(birch::DrawList &ui, const DominationMatch &match, int width, int height);
} // namespace bittitan
