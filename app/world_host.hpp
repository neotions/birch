#pragma once
#include "birch/camera_sequence.hpp"

#include "../games/shared/dangerous/dangerous_items.hpp"
#include "../games/shared/dangerous/dangerous_encounters.hpp"
#include "../games/birch_demo/world_catalog.hpp"
#include "../games/birch_demo/world_packs.hpp"
#include "birch/audio.hpp"
#include "birch/render.hpp"
#include "birch/ui_components.hpp"
#include "birch/world_play.hpp"
#include "birch/terrain_views.hpp"
#include "player_panels.hpp"
#include "replica_trace.hpp"
#include "preferences.hpp"
#include "world_hud.hpp"
#include "world_menu.hpp"
#include "world_session_task.hpp"
#include "world_settings.hpp"
#include "world_ui.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace birch::app {

struct WorldPaths {
    std::filesystem::path assets;
    std::filesystem::path packs;
    bool development{};
};

[[nodiscard]] WorldPaths resolve_world_paths();

struct HostOptions {
    std::optional<WorldMode> mode;
    bool replay{}, sprintReplay{}, tour{}, diagnostics{}, hazardous{}, dangerous{}, rainwatch{},
        gullrock{}, hazardBenchmark{};
    [[nodiscard]] bool weather_world() const noexcept { return rainwatch || gullrock; }
    std::optional<unsigned> weatherSecond;
    bool audioOff{}, audioMono{}, audioStats{}, hazardTextureTour{}, streamingWindow{};
    std::string_view captureMenu, capturePond, captureResident, captureLab;
    std::optional<int> renderDistance, detailRadius, streamWorkers, uploadMiB;
    std::optional<DistantLod> distantLod;
    birch_demo::RainforestDensity hazardDensity = birch_demo::RainforestDensity::dense;
    std::optional<TerrainQuality> terrainQuality;
    std::optional<std::size_t> haze;
    bool nearOnly{}, ridgeView{}, vistaOverlook{}, vistaFlightBenchmark{};
    int frames{};
    bool cleanStill{};
    std::optional<CameraPose> stillCamera;
    std::optional<float> stillFov;
    std::optional<unsigned> stillHour;
    std::filesystem::path capture, trace, profile, hitRecording, hazardRecording, dangerRecording,
        gullrockRecording;
};

using ExtraOptionParser = std::function<bool(int &index, int argc, char *argv[])>;

[[nodiscard]] HostOptions parse_host_options(int argc, char *argv[],
                                             bool validateDemoCaptureMenu = true,
                                             const ExtraOptionParser &extraOption = {});

enum class SessionResult { closed, returnToPicker, replayIncomplete, saveFailed, remoteWorldChanged };

struct TravelPose {
    Vec3 feet{};
    float yaw{}, pitch{};
};

struct TravelSession {
    std::uint32_t layer;
    std::string_view destination;
    bool travelRequested{};
    std::string_view failure;
    bool seedTestKit{};
    std::optional<std::size_t> arrivalSlot{};
    bool seedPlayKit{};
    // A cold mount keeps its ordinary spawn until the requested pose has
    // streamed and passed the same collision check as an in-world transfer.
    std::optional<TravelPose> resume{}, fallback{};
    std::function<void(TravelPose)> observe{};
    // A game may supply one-shot facing after positioning the arriving motor.
    struct Facing { float yaw, pitch; };
    std::optional<Facing> arrivalFacing{};
};

using WorldMount = birch_demo::WorldMount;

enum class ReplicaPhase { loading, active, reconnecting, worldChanged, unavailable };
enum class ReplicaAction { primary, release, secondary, interact, jump, slide, ability, selectSlot };

struct ReplicaFrame {
    ReplicaPhase phase{ReplicaPhase::loading};
    Vec3 feet{}, eye{};
    float yaw{}, pitch{};
    bool resetLook{};
    bool dead{};
    ReplicaVitals vitals;
    float experience{};
    GrowthTick tick{};
    float solarHour{12.F};
    std::optional<std::size_t> selectedSlot;
    std::optional<WorldAim> focus;
    std::optional<GrowthTick> latestHit;
    bool criticalHit{};
    std::optional<GrowthTick> latestHurt;
    GameSoundId hurtCue{};
    std::optional<SpotLight> heldSpot;
};

// An optional remote authority. The window keeps its usual camera, terrain
// streaming and UI. The adapter supplies stable data until the next poll.
class StandaloneReplica {
  public:
    virtual ~StandaloneReplica() = default;
    virtual ReplicaFrame poll(WorldPlay &view) = 0;
    [[nodiscard]] virtual ReplicaTrace trace_sample() const { return {}; }
    virtual void controls(bool enabled) = 0;
    // Movement keys are already translated to their logical bindings. Keep the
    // original event time so a slow frame cannot erase a complete short tap.
    virtual void movement_edge(int, int, bool, std::chrono::steady_clock::time_point) {}
    struct Axis {
        bool positive{}, negative{};
        float stick{};
    };
    virtual void move(float yaw, float pitch, Axis forward, Axis right, float vertical, bool sprint,
                      bool primaryHeld) = 0;
    virtual void act(ReplicaAction action, float yaw, float pitch, std::size_t slot = 0) = 0;
    // Called once per frame after this frame's input has been submitted. A
    // replica that predicts its own movement returns the camera eye to present;
    // nothing keeps the polled eye.
    [[nodiscard]] virtual std::optional<Vec3> predict(WorldPlay &, double seconds) {
        (void)seconds;
        return {};
    }
    virtual void describe_slots(std::span<ui::ActionSlotView>) const = 0;
    virtual void draw_bag(DrawList &, float width, float height, std::optional<Vec3> pointer) const = 0;
    [[nodiscard]] virtual std::optional<birch_demo::DangerousHeldPose> held() const = 0;
    virtual bool on_replica_pause_key(SDL_Scancode, SDL_Keymod) { return false; }
};

// Narrow host-side phase adapter for a standalone game sharing run_world_session().
// The host owns window, timing, input dispatch, terrain streaming, fixed tick, and
// common presentation plumbing; the game adapter owns game policy and instance state.
// Lifetime contract: run_world_session() constructs the adapter before WorldPlay so
// any registered WorldPlay listeners stay valid for the full WorldPlay lifetime, and
// calls on_world_teardown() before WorldPlay is destroyed.
struct GameBag {
    std::array<std::size_t,10> order{};
    bool requestOpen{}, requestClose{};
    bool gamepadHints{};
    std::optional<std::size_t> equip;
    virtual ~GameBag()=default;
    virtual void open(bool journal)=0;
    virtual void draw(DrawList &,float,float)=0;
    virtual void hud(DrawList &,float,float)=0;
    virtual void input(const SDL_Event &,SDL_Scancode,Vec3)=0;
};

// An optional game-owned panel can capture input without pausing the simulation.
// The adapter owns it for the session. All state changes stay with the game.
struct GameModal {
    virtual ~GameModal() = default;
    // A nonempty prompt claims a local interaction without a simulation action.
    virtual std::string_view inspect(const WorldPlay &, const WorldAim &, bool /*open*/) { return {}; }
    virtual bool active() const = 0;
    virtual void dismiss() = 0;
    virtual void input(SDL_Scancode key, std::optional<Vec3> click) = 0;
    virtual void draw(DrawList &, ui::Viewport, Vec3 pointer, std::string_view padAccept,
                      std::string_view padBack) = 0;
};

struct GameControls {
    virtual ~GameControls() = default;
    virtual SDL_Scancode key(SDL_Scancode) const = 0;
    virtual SDL_Scancode translate(SDL_Scancode) const = 0;
    virtual void reset() = 0;
    virtual void open_menu() = 0;
    virtual bool menu_open() const = 0;
    virtual void menu(const SDL_Event &, std::string &, ui::Viewport,
                      std::optional<Vec3> click, bool controller) = 0;
    virtual void draw(DrawList &, ui::Viewport, bool reversedMouse) const = 0;
};
class StandaloneGameAdapter {
  public:
    virtual ~StandaloneGameAdapter() = default;
    virtual GameControls *bindings(std::string_view) {return nullptr;}
    virtual GameBag *inventory(WorldPlay &) {return nullptr;}
    virtual GameModal *modal() { return nullptr; }
    [[nodiscard]] virtual StandaloneReplica *replica() noexcept { return nullptr; }

    // Phase 0: called immediately after WorldPlay is constructed.
    virtual void on_world_created(WorldPlay &play, const PlayerContent &content,
                                  birch_demo::DangerousEncounters &encounters,
                                  std::optional<birch_demo::DangerousItems> &dangerousItems,
                                  const std::function<std::span<const HitBox>()> &itemTargets,
                                  TravelSession *travel) = 0;

    // Called before WorldPlay is destroyed so targets/references can be detached cleanly.
    virtual void on_world_teardown() noexcept {}

    [[nodiscard]] virtual std::span<const HitBox> hit_boxes(const WorldPlay &play,
                                                            const birch_demo::DangerousEncounters &encounters) = 0;
    [[nodiscard]] virtual std::string_view encounter_name(EntityHandle handle,
                                                          const birch_demo::DangerousEncounters &encounters) const = 0;
    [[nodiscard]] virtual std::optional<PointLight> encounter_light(
        const WorldPlay &play, const birch_demo::DangerousEncounters &encounters, Vec3 eye, float alpha) const = 0;

    virtual void sync_encounters(WorldPlay &play, const WorldCalendar &calendar, bool dayNight) = 0;

    // Phase 1: Input / intent
    [[nodiscard]] virtual Uint8 primary_mouse_button(const WorldSettings &settings,
                                                     const birch_demo::DangerousItems *items,
                                                     std::size_t selectedSlot) const {
        (void)settings;
        (void)items;
        (void)selectedSlot;
        return SDL_BUTTON_LEFT;
    }

    // Returns true if the adapter consumed the panel key event.
    virtual bool on_panel_key(WorldPlay &play, PlayerPanel panel, SDL_Scancode key) {
        (void)play;
        (void)panel;
        (void)key;
        return false;
    }

    // Returns true if the adapter consumed a non-primary mouse button press.
    virtual bool on_secondary_mouse_down(WorldPlay &play, const birch_demo::DangerousItems &items,
                                         std::size_t selectedSlot, Vec3 aim,
                                         std::optional<ItemUseRequest> &useHeld) {
        (void)play;
        (void)items;
        (void)selectedSlot;
        (void)aim;
        (void)useHeld;
        return false;
    }

    // Returns true if the adapter consumed a key-down while panels are closed.
    virtual bool on_gameplay_key_down(WorldPlay &play, const SDL_Event &event) {
        (void)play;
        (void)event;
        return false;
    }
    virtual bool on_gameplay_event(WorldPlay &, const SDL_Event &, float, float) { return false; }
    virtual void cancel_gameplay_input() {}
    virtual void on_world_departure(WorldPlay &) {}

    // Returns true if the adapter handled the R key (respawn or class ability).
    virtual bool on_r_key(WorldPlay &play, bool paused, bool barPointer, bool focused,
                          float &yaw, float &pitch, std::optional<AbilityRequest> &useAbility) {
        (void)play;
        (void)paused;
        (void)barPointer;
        (void)focused;
        (void)yaw;
        (void)pitch;
        (void)useAbility;
        return false;
    }

    virtual void on_first_travel_ready(WorldPlay &play, TravelSession &travel) {
        (void)play;
        (void)travel;
    }

    virtual void on_frame_before_sim(WorldPlay &play) { (void)play; }
    virtual void on_focus(Vec3, std::string_view) {}
    virtual std::optional<CameraPose> camera_pose(WorldPlay &,float) {return {};}
    virtual float walking_camera_offset(const WorldPlay &) const { return 0.F; }
    virtual void skip_camera() {}
    virtual void draw_camera_overlay(DrawList &, float, float) const {}
    virtual void stow_tool() {}
    virtual bool temporary_tool() const { return false; }
    virtual bool tool_input(WorldPlay &, Vec3, bool, bool) { return false; }
    virtual void on_interaction_input() {}

    // Phase 2: Fixed-tick simulation boundaries
    // Returns true if a dev item tick was executed (skipping the normal motor tick).
    virtual bool run_dev_item_tick(WorldPlay &play) {
        (void)play;
        return false;
    }

    virtual void on_pre_world_tick(WorldPlay &play, std::optional<ItemUseRequest> &itemRequest) {
        (void)play;
        (void)itemRequest;
    }

    virtual void on_post_world_tick(WorldPlay &play, const PlayerContent &content) {
        (void)play;
        (void)content;
    }

    virtual void on_post_tick_recover() {}

    [[nodiscard]] virtual bool step_overworld_encounters() const noexcept { return true; }

    virtual void on_audio_update(const WorldPlay &play, const AudioLevels &sound, double elapsed, float /*solarHour*/) {
        (void)play;
        (void)sound;
        (void)elapsed;
    }

    // Phase 3: Render snapshot & HUD
    [[nodiscard]] virtual float update_aim_fov(const WorldPlay &play, const birch_demo::DangerousItems *items,
                                               std::size_t selectedSlot, bool playing, bool paused,
                                               bool barPointer, bool consoleOpen, PlayerPanel panel,
                                               bool relativeMouse, bool rightMouseDown,
                                               double animationSeconds, float baseFov, WalkingBob) {
        (void)play;
        (void)items;
        (void)selectedSlot;
        (void)playing;
        (void)paused;
        (void)barPointer;
        (void)consoleOpen;
        (void)panel;
        (void)relativeMouse;
        (void)rightMouseDown;
        (void)animationSeconds;
        return baseFov;
    }

    [[nodiscard]] virtual std::optional<Color> arrow_glow() const noexcept { return {}; }

    [[nodiscard]] virtual float update_sword_glow(const WorldPlay &play, double animationSeconds) {
        (void)play;
        (void)animationSeconds;
        return 0.F;
    }

    virtual void draw_offhand_held(DrawList &foreground, const WorldPlay &play,
                                   const std::optional<birch_demo::DangerousHeldPose> &dangerHeld,
                                   float width, float height, bool playing, bool barPointer,
                                   double animationSeconds) {
        (void)foreground;
        (void)play;
        (void)dangerHeld;
        (void)width;
        (void)height;
        (void)playing;
        (void)barPointer;
        (void)animationSeconds;
    }

    virtual bool draw_figure_override(DrawList &target, const WorldFigure &figure) {
        (void)target;
        (void)figure;
        return false;
    }

    virtual void draw_world_fixtures(DrawList &scene, Vec3 eye) {
        (void)scene;
        (void)eye;
    }

    [[nodiscard]] virtual std::vector<birch_demo::DangerousPart> sample_encounters(
        const WorldPlay &play, const birch_demo::DangerousEncounters &encounters, float alpha) const = 0;

    virtual void draw_encounter_fx(DrawList &behindTransparent, const WorldPlay &play, float alpha) const {
        (void)behindTransparent;
        (void)play;
        (void)alpha;
    }

    virtual bool draw_game_projectile(DrawList &, const GameProjectileView &, double) const { return false; }
    virtual void draw_post_projectiles(DrawList &scene, DrawList &behindTransparent, const WorldPlay &play,
                                       Vec3 eye, float alpha, bool playing,
                                       std::optional<PointLight> &projectileLight) {
        (void)scene;
        (void)behindTransparent;
        (void)play;
        (void)eye;
        (void)alpha;
        (void)playing;
        (void)projectileLight;
    }

    // Opaque tools write scene depth. Translucent cues blend in the second list.
    virtual std::optional<Color> draw_aim_feedback(DrawList &, DrawList &, const WorldPlay &, Vec3, Vec3,
        std::span<const HitBox>, const std::optional<birch_demo::DangerousHeldPose> &) { return {}; }

    virtual void draw_hud_pre_panels(DrawList &ui, const WorldPlay &play, float width, float height,
                                     Vec3 eye, Vec3 aim, bool playing, bool paused) {
        (void)ui;
        (void)play;
        (void)width;
        (void)height;
        (void)eye;
        (void)aim;
        (void)playing;
        (void)paused;
    }

    virtual void draw_bag_overlays(DrawList &ui, const WorldPlay &play, float width, float height) const {
        (void)ui;
        (void)play;
        (void)width;
        (void)height;
    }

    [[nodiscard]] virtual std::span<const birch::ui::TimedStatusView> enemy_statuses(
        const WorldPlay &play, EntityHandle entity, std::span<birch::ui::TimedStatusView> output) const {
        (void)play;
        (void)entity;
        (void)output;
        return {};
    }

    virtual void draw_death_overlay(DrawList &ui, const WorldPlay &play, float width, float height,
                                    bool paused) const {
        (void)ui;
        (void)play;
        (void)width;
        (void)height;
        (void)paused;
    }

    virtual void draw_ability_badge(DrawList &ui, const birch::ui::Viewport &viewport,
                                    const birch::ui::ActionBar &actionBar, float actionBarBottom,
                                    const WorldPlay &play, bool diagnostics, bool barPointer,
                                    const std::optional<Vec3> &pointer) const {
        (void)ui;
        (void)viewport;
        (void)actionBar;
        (void)actionBarBottom;
        (void)play;
        (void)diagnostics;
        (void)barPointer;
        (void)pointer;
    }

    virtual void populate_player_vitals(std::array<birch::ui::TimedStatusView, 3> &activeStatuses,
                                        std::optional<ResourceMeter> &resourceMeter) const {
        (void)activeStatuses;
        (void)resourceMeter;
    }

    virtual void draw_held_item_panel(DrawList &ui, const WorldPlay &play,
                                      const birch_demo::DangerousItems *items,
                                      std::size_t selectedSlot, float width, float height,
                                      std::optional<float> minimapBottom, Vec3, Vec3,
                                      std::span<const HitBox>, bool, bool) {
        (void)ui;
        (void)play;
        (void)items;
        (void)selectedSlot;
        (void)width;
        (void)height;
        (void)minimapBottom;
    }

    [[nodiscard]] virtual bool show_clouds() const noexcept { return true; }

    // Optional preview capture completion check (e.g. damage-feedback preview).
    [[nodiscard]] virtual bool should_stop_for_capture(const WorldPlay &play) {
        (void)play;
        return false;
    }

    virtual void validate_capture_on_exit() const {}
};

struct StandaloneSession {
    struct Shot {
        Vec3 feet;
        float yaw, pitch;
        std::optional<unsigned> solarHour;
        GrowthTick minimumTicks{}; // Let the requested simulation state develop after streaming.
        std::optional<GrowthTick> interactAt{};
        std::span<const Vec3> walk{};
        bool holdPrimary{}; // Keep a scripted press held during a capture.
        GrowthTick weatherOffset{}; // Stage the sky without advancing gameplay.
    };
    std::string_view title, version;
    birch_demo::DangerousItems::Placements starterItems;
    float spawnYaw, spawnPitch;
    std::function<std::optional<LightingVolume>(Vec3, std::optional<PointLight>)> lighting;
    std::optional<Shot> shot;
    std::function<AtmosphereLighting(float)> atmosphere;
    std::function<void(WorldPlay &, birch_demo::DangerousEncounters &, const WorldCalendar &, bool)> encounters;
    std::function<birch::ui::ExperienceBarView(float)> experience;
    std::function<void(WorldPlay &, const birch_demo::DangerousEncounters &,
                       const EntityHitConfirmed &, GameplayRules::Commands &)> combatExperience;
    std::function<bool(float)> saveExperience{};
    std::optional<SlideConfig> groundSlide{};
    std::function<std::unique_ptr<StandaloneGameAdapter>()> createAdapter{};
    // Optional map product. The immutable source must outlive all session map reads.
    std::function<std::pair<TerrainViews, std::uint64_t>(Vec3)> navigation{};
    std::optional<std::size_t> prefetchReserveBytes{};
    std::function<void(Renderer &,std::string_view,std::string_view)> loading{};
    bool previewSequence{}; // Allow the game camera in a frame-limited sequence capture.
    bool vitalsAboveActionBar{};
    bool roundedBars{};
    GraphicsProfile gameGraphics{};
    std::optional<GraphicsProfile> zoneGraphics{};
    DistantLod distantLod{DistantLod::fine};
    std::span<const DistantStructure> distantStructures{};
    float minimapSpanScale{1.F}; // Multiplier on visible terrain width, independent of HUD size.
    std::function<void(DrawList &, const WorldPlay &, const WeatherSample &, Vec3, Vec3, std::vector<DrawVertex> &, float)> drawWeather{};
    std::function<void(SoundSnapshot &, const WeatherSample &, const ColumnRuntime &)> weatherAudio{};
};

void print_audio_stats(const AudioMixer &mix);

[[nodiscard]] WorldSessionTask<SessionResult> run_world_session(
    const HostOptions &options, Renderer &renderer,
    const std::filesystem::path &shaders, const std::filesystem::path &assets,
    WorldMode mode, PreferencesStore &preferences, WorldGamepad &gamepad,
    const PlayerContent &content, AudioMixer *audio, std::uint64_t session,
    WorldMount mount, bool hazardous, bool dangerous,
    const StandaloneSession *standalone = nullptr, TravelSession *travel = nullptr);

} // namespace birch::app
