#include "sound.hpp"
#include "arena.hpp"
#include "game.hpp"
#include "olympus_weather.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <thread>

namespace bittitan {
using birch::SoundCue;
namespace {
using birch::GameSoundId;
enum Cue : GameSoundId {
    ar = 1,
    smg,
    sniper,
    lmg,
    dmr,
    rocket,
    vector,
    orion,
    sledge,
    dart,
    incoming,
    rupture,
    armor,
    stomp,
    boot,
    pulse,
    reload,
    advance,
    winch,
    scoreChime,
    ar2,
    ar3,
    smg2,
    smg3,
    lmg2,
    lmg3,
    boot2,
    boot3,
    tread,
    tread2,
    tread3,
    lurch,
    boom,
    sparrow,
    rotary,
    rotary2,
    rotary3,
    rundown,
    hammerShot,
    colossusShot,
    thunder,
    longbowShot,
    acquire,
    locked,
    tracked,
    urgent,
    optics,
    thermal,
    expire,
    spinUp,
    vector2,
    vector3,
    orion2,
    orion3,
    sledge2,
    sledge3,
    longbow2,
    longbow3,
    cab,
    cabHeavy,
    chip,
    strike,
    sniper2,
    sniper3,
    shieldBreak,
    heavyAr,
    heavyAr2,
    heavyAr3,
    discharge,
    capacitor,
    capacitor2,
    capacitor3,
    pistol,
    pistol2,
    pistol3,
    geiger,
    siren,
    emp,
    mortar,
    napalm,
    lightAr,
    lightAr2,
    lightAr3,
    ionShot,
    ionShot2,
    ionShot3,
    laserCore,
    dive,
    xm64,
    xm64Second,
    xm64Third,
    model2097,
    model2097Second,
    model2097Third,
    f303b,
    f303bSecond,
    f303bThird,
    magnum,
    magnumSecond,
    magnumThird,
    crewRecall, crewBridge, crewFreight, crewHold, crewRetreat, crewEject, crewGrapple,
    bulletinOne, bulletinTwo, bulletinThree, podRelease, podDebris
};
constexpr std::array names{
    "ar",       "smg",      "sniper",   "lmg",      "dmr",      "rocket",  "vector",  "orion",
    "sledge",   "dart",     "incoming", "rupture",  "armor",    "stomp",   "boot",    "pulse",
    "reload",   "advance",  "winch",    "score",    "ar2",      "ar3",     "smg2",    "smg3",
    "lmg2",     "lmg3",     "boot2",    "boot3",    "tread",    "tread2",  "tread3",  "lurch",
    "boom",     "sparrow",  "rattler",  "rattler2", "rattler3", "rundown", "hammer",  "colossus",
    "thunder",  "longbow",  "acquire",  "locked",   "tracked",  "urgent",  "optics",  "thermal",
    "expire",   "spinup",   "vector2",  "vector3",  "orion2",   "orion3",  "sledge2", "sledge3",
    "longbow2", "longbow3", "cab",      "cabHeavy", "chip",     "strike",  "sniper2", "sniper3",
    "shield-break", "heavy-ar", "heavy-ar2", "heavy-ar3", "discharge", "capacitor", "capacitor2",
    "capacitor3", "pistol", "pistol2", "pistol3", "geiger", "siren", "emp", "mortar", "napalm",
    "light-ar", "light-ar2", "light-ar3", "ion", "ion2", "ion3", "laser-core", "dive",
    "xm64", "xm64-2", "xm64-3", "model2097", "model2097-2", "model2097-3",
    "f303b", "f303b-2", "f303b-3", "magnum", "magnum-2", "magnum-3",
    "hf-recall", "hf-bridge", "hf-freight", "hf-hold", "hf-retreat", "hf-eject", "hf-grapple",
    "hf-news1", "hf-news2", "hf-news3", "hf-launch", "hf-debris"};
static_assert(names.size() == podDebris && names.size() <= birch::kMaxGameSoundCues);
struct Footsteps {
    std::array<Cue, 3> variants;
    float gain;

    Cue at(unsigned step) const {
        // Vary paired strides without playing the same contact twice in a row.
        constexpr std::array order{0, 1, 2, 0, 2, 1, 0, 2};
        return variants[order[step % order.size()]];
    }
};
constexpr Footsteps boots{{boot, boot2, boot3}, .17F}, treads{{tread, tread2, tread3}, .21F};
struct ShotSound {
    std::array<Cue, 3> variants;
    float gain;
};
constexpr std::array<ShotSound, pilotSlots> pilotShots{{
    {{ar, ar2, ar3}, .90F},
    {{smg, smg2, smg3}, .99F},
    {{sniper, sniper2, sniper3}, 1.03F},
    {{lmg, lmg2, lmg3}, 1.F},
    {{dmr, dmr, dmr}, 1.03F},
    {{rocket, rocket, rocket}, 1.08F},
    {{sparrow, sparrow, sparrow}, 1.06F},
    {{heavyAr, heavyAr2, heavyAr3}, .88F},
    {{discharge, discharge, discharge}, 1.F},
    {{pistol, pistol2, pistol3}, .96F},
    {{lightAr, lightAr2, lightAr3}, 1.F},
    {{rocket, rocket, rocket}, .42F},
    {{xm64, xm64Second, xm64Third}, .98F},
    {{model2097, model2097Second, model2097Third}, 1.03F},
    {{f303b, f303bSecond, f303bThird}, .86F},
    {{magnum, magnumSecond, magnumThird}, 1.03F},
}};
struct WalkerSound {
    ShotSound report;
    Cue cabin;
    float cabinGain;
};
constexpr WalkerSound walker_sound(Chassis chassis) {
    switch (chassis) {
    case Chassis::light:
        return {{{vector, vector2, vector3}, .81F}, cab, .23F};
    case Chassis::medium:
        return {{{orion, orion2, orion3}, .9F}, cab, .29F};
    case Chassis::heavy:
        return {{{sledge, sledge2, sledge3}, 1.F}, cabHeavy, .28F};
    case Chassis::ares:
        return {{{rotary, rotary2, rotary3}, .55F}, cabHeavy, .26F};
    case Chassis::lynx:
        return {{{longbowShot, longbow2, longbow3}, 1.04F}, cabHeavy, .29F};
    case Chassis::ion:
        return {{{ionShot, ionShot2, ionShot3}, .88F}, cab, .25F};
    case Chassis::viper:
        return {{{orion, orion2, orion3}, .84F}, cabHeavy, .24F};
    default:
        throw std::logic_error("Expected a walker");
    }
}
// Give the report priority over a simultaneous near-field collision.
constexpr float overlapBlast = .27F, overlapContact = .235F;
constexpr float hitGain = .53F, rotaryGain = .72F, warningGain = .68F;
constexpr SoundCue pilotHit = SoundCue::gameAction1, pilotKill = SoundCue::gameAction2;
constexpr SoundCue headshot = SoundCue::gameAction3;
constexpr float pilotHitGain = .54F;
constexpr int urgentInterval = 18;
constexpr birch::SoundLoopId turbine = 4, skid = 5, heavyEngines = 6, hornet = 7, swarm = 8;
constexpr birch::SoundLoopId distantGuns = 9, distantShells = 10;
static_assert(distantShells <= birch::kAudioLoopAssets);
constexpr std::array rotaryShots{rotary, rotary2, rotary3};
auto clips(const std::filesystem::path &assets) {
    std::array<birch::GameSoundAsset, names.size()> bank;
    for (GameSoundId id = 1; id <= bank.size(); ++id)
        bank[id - 1] = {id, assets / (std::string(names[id - 1]) + ".wav"),
                        id == incoming               ? 105.F
                        : id == thunder || id == siren || id == emp || id == mortar ||
                              id == napalm           ? 80.F
                        : id == vector || id == vector2 || id == vector3 ? 15.F
                        : id == strike || id == chip ? 140.F
                                                     : 0.F};
    return bank;
}

// Diffuse, low-passed reports with a slower reflected tail. Wrap the tails
// into the head so neither layer needs a pause at its loop boundary.
birch::AudioLoopAsset battlefield(birch::SoundLoopId id) {
    const bool shells = id == distantShells;
    birch::AudioLoopAsset track{id, 12.F, {}};
    auto &pcm = track.pcm;
    pcm.resize(birch::kAudioRate * (shells ? 1195U : 1012U) / 100U);
    unsigned seed = 8239U * id;
    const auto noise = [&] {
        seed = seed * 1664525U + 1013904223U;
        return (seed >> 8) / 8388608.F - 1.F;
    };
    const auto report = [&](float at, float gain, float decay) {
        const auto first = size_t(at * birch::kAudioRate);
        float low = 0, body = 0;
        const float filter = shells ? .027F : .145F;
        const float fall = std::exp(-1.F / (decay * birch::kAudioRate));
        for (size_t i = 0; i < size_t(7 * decay * birch::kAudioRate); ++i) {
            low += filter * (noise() - low);
            body += .006F * (low - body);
            const float attack = std::min(1.F, i / (shells ? 1050.F : 190.F));
            pcm[(first + i) % pcm.size()] += (low - body) * attack * gain;
            gain *= fall;
        }
    };
    if (shells) {
        for (float at : {.76F, 4.32F, 5.08F, 10.84F}) {
            report(at, 1.F + .35F * noise(), .39F);
            report(at + .18F, .48F, .72F);
        }
    } else {
        for (float at : {.38F, 2.08F, 2.94F, 5.71F, 8.54F, 9.82F}) {
            const int count = 4 + int(3.F * noise());
            const float interval = .096F + .027F * noise();
            for (int i = 0; i < count; ++i)
                report(at + i * interval, .48F + .17F * noise(), .043F);
            report(at + .15F, .14F, .29F);
        }
    }
    return track;
}

// Generate seamless engine and environmental loops at load. Frequencies are
// whole cycles over the six-second clip so the harmonics survive the wrap.
std::vector<birch::AudioLoopAsset> ambience() {
    constexpr int frames = birch::kAudioRate * 6;
    std::vector<birch::AudioLoopAsset> loops;
    for (birch::SoundLoopId id = 1; id <= swarm; ++id) {
        auto &track = loops.emplace_back();
        track.id = id;
        track.range = id >= heavyEngines ? 85.F : id == turbine ? 60.F : 12.F;
        track.pcm.resize(frames);
        unsigned rng = 781U * id;
        float wind = 0, rustle = 0;
        for (int i = 0; i < frames; ++i) {
            rng = rng * 1664525U + 1013904223U;
            const float sample = (rng >> 8) / 8388608.F - 1;
            wind += .019F * (sample - wind);
            rustle += .27F * (sample - rustle);
            const float t = 2 * std::numbers::pi_v<float> * i / frames;
            const float swell = .68F + .18F * std::sin(2 * t) + .13F * std::sin(5 * t);
            const float fade = std::min({1.F, i / 2400.F, (frames - i) / 2400.F});
            float pcm = wind * fade;
            if (id == 1)
                pcm += .028F * std::sin(t * 972 + 13 * std::sin(t * 4));
            if (id == 2)
                pcm =
                    (2.3F * wind + rustle * .64F + .11F * std::sin(286 * t + 7 * std::sin(t * 6))) *
                    fade;
            if (id == 3)
                pcm += .103F * std::sin(t * 360) + .027F * std::sin(t * 726);
            if (id == turbine)
                pcm += .21F * std::sin(t * 488) + .067F * std::sin(t * 2630 + 7 * std::sin(t * 5));
            if (id == skid) {
                const float grit = .68F + .18F * std::sin(228 * t) + .14F * std::sin(510 * t);
                pcm = ((rustle - wind) * .78F + wind * 1.7F) * grit * fade;
            }
            if (id == heavyEngines) {
                // Four close fundamentals beat slowly against one another.
                pcm *= 1.28F;
                for (int cycles : {245, 247, 249, 252})
                    pcm += .105F * std::sin(t * cycles) + .055F * std::sin(t * cycles * 3);
                pcm += .073F * std::sin(t * 492 + 2 * std::sin(t * 4));
            }
            if (id == hornet)
                pcm += .163F * std::sin(1428 * t + 14 * std::sin(9 * t)) +
                       .093F * std::sin(3711 * t + 27 * std::sin(11 * t));
            if (id == swarm) {
                pcm = .15F * rustle * fade;
                for (int cycles : {929, 1009, 1160, 1243}) {
                    const auto blade = cycles * t + 5 * std::sin((cycles % 31) * t);
                    pcm += .098F * std::sin(blade) + .056F * std::sin(blade * 3);
                }
            }
            track.pcm[i] = std::clamp((id == 2 ? .82F : swell) * pcm, -1.F, 1.F);
        }
    }
    loops.push_back(battlefield(distantGuns));
    loops.push_back(battlefield(distantShells));
    return loops;
}
// The client receives the local pilot separately from all other actors.
// Pair ground combatants at the same objective, including its approaches.
float objective_pressure(const DominationMatch &match, const Player &local,
                         const std::map<std::uint64_t, Player> &others,
                         const assault::MatchState *front = nullptr) {
    if (match.deathmatch)
        return 0;
    constexpr float approach = 36.F, audible = 110.F;
    float strongest = 0;
    const int first = front ? front->stage : 0;
    const int goalCount = front ? (front->paired() ? 2 : 1) : DominationMatch::flagCount;
    for (int k = first; k < first + goalCount; ++k) {
        if (front && !front->active(k))
            continue;
        const auto goal = front ? front->goal(k) : match.flag_pos(k);
        const float distance = length(local.feet - goal);
        if (distance >= audible)
            continue;
        int sides[2]{};
        const auto count = [&](int id, const Player &p) {
            if (id > 0 && !DominationMatch::parked(id) && p.armor > 0 && !p.critical &&
                !p.cloakTicks && !is_aircraft(p.chassis) &&
                lengthSquared(p.feet - goal) <= approach * approach)
                ++sides[DominationMatch::team(id)];
        };
        count(match.local, local);
        for (const auto &[id, other] : others)
            count(int(id), other);
        const float pairs = float(std::min(sides[0], sides[1]));
        // Bound the mix on crowded flags and where two listening ranges overlap.
        strongest = std::max(strongest, (1.F - distance / audible) * pairs / (pairs + 3.F));
    }
    return strongest;
}

void mix_battlefield(const DominationMatch &match, const Player &local,
                     const std::map<std::uint64_t, Player> &others, birch::SoundSnapshot &snapshot,
                     float &level, float ticks, const assault::MatchState *front = nullptr) {
    if (!match.live()) {
        level = 0;
        return;
    }
    const float target = objective_pressure(match, local, others, front);
    // A quick rise and a longer release hide brief crossings of the approach radius.
    level = std::lerp(level, target, 1.F - std::exp(-ticks / (target > level ? 36.F : 120.F)));
    for (const auto id : {distantGuns, distantShells}) {
        if (snapshot.count == snapshot.sources.size())
            break;
        const float gain = id == distantGuns ? .064F + .29F * level : .046F + .19F * level;
        snapshot.sources[snapshot.count++] = {id, snapshot.listener, SoundCue::none, gain, id};
    }
}

// One emitter per audible class. As the closest actor changes the mixer
// keeps the same loop voice, without restarting it for every Locust.
struct AirEmitter {
    Vec3 offset{};
    float distanceSquared{};

    void consider(Vec3 delta) {
        if (const float d = lengthSquared(delta); d < distanceSquared) {
            offset = delta;
            distanceSquared = d;
        }
    }
};

// Reserve one voice for each of the two most audible approaches. Stable
// keys keep the pan and envelope on the same drop as the listener moves.
bool mix_drops(const DominationMatch &match, birch::SoundSnapshot &snapshot) {
    std::array<birch::SoundSource, 2> nearest{};
    for (size_t id = 1; id < match.roster.size(); ++id) {
        const auto &seat = match.roster[id];
        if (!seat.drop)
            continue;
        const auto delta = seat.landing - snapshot.listener;
        const float progress = std::clamp(1.F - seat.drop / 150.F, 0.F, 1.F);
        const float level =
            (.07F + .93F * progress * progress) * std::max(0.F, 1.F - length(delta) / 145.F);
        if (level <= nearest[1].strength)
            continue;
        const auto at = snapshot.listener + delta * .055F + Vec3{0, 4.F * (1.F - progress), 0};
        nearest[1] = {256 + id, at, SoundCue::none, level, 2};
        if (nearest[1].strength > nearest[0].strength)
            std::swap(nearest[0], nearest[1]);
    }
    // Remote and local engines share slots. Allow two ambient loops,
    // two local movement loops, two drops and both battlefield layers.
    static_assert(birch::kWorldSoundSources >= 4 + 2 + 2 + 2 + 2);
    for (const auto &source : nearest)
        if (source.strength > 0)
            snapshot.sources[snapshot.count++] = source;
    return nearest.front().strength > 0;
}

void mix_air(const Game &game, birch::SoundSnapshot &snapshot) {
    const auto &p = game.player();
    AirEmitter carrier{{}, 500.F * 500.F}, jet{{}, 250.F * 250.F};
    AirEmitter interceptor{{}, 150.F * 150.F}, flock{{}, 65.F * 65.F};
    for (const auto &[_, other] : game.allies()) {
        if (other.armor > 0 && !other.cloakTicks && is_aircraft(other.chassis))
            (other.chassis == Chassis::goliath ? carrier : jet).consider(other.feet - p.feet);
    }
    for (const auto &transport : game.transports())
        if (transport.active() && !transport.stall)
            (transport.carrier ? carrier : jet).consider(transport.position - p.feet);
    for (const auto &drone : game.drones())
        if (drone.health > 0)
            (drone.locust() ? flock : interceptor).consider(drone.position - p.feet);
    if (const auto *front = game.assault_state()) {
        for (const auto &target : front->targets) {
            if (target.hp <= 0)
                continue;
            if (target.kind == assault::Kind::gunship && front->deployed(target))
                carrier.consider(target.pos - p.feet);
        }
    }
    // The stock attenuation is tuned for nearby sources. Compress distance
    // along the same bearing for larger and louder craft.
    auto spatial = [&](const AirEmitter &source, birch::SoundLoopId id, float metres, float gain) {
        if (source.distanceSquared < metres * metres)
            snapshot.sources[snapshot.count++] = {id, p.feet + source.offset * (50.F / metres),
                                                  SoundCue::none, gain, id};
    };
    if (p.chassis != Chassis::goliath || p.armor <= 0)
        spatial(carrier, heavyEngines, 500.F, 1.F);
    if (p.chassis != Chassis::aircraft && !p.jetTicks)
        spatial(jet, turbine, 250.F, .86F);
    spatial(interceptor, hornet, 150.F, .76F);
    spatial(flock, swarm, 65.F, .84F);
}
} // namespace
Sound::Sound(const std::filesystem::path &assets, bool playback)
    : playback_(playback), mixer_(assets, ambience(), assets / "confirm.wav",
             std::array{birch::AudioActionAsset{pilotHit, assets / "pilot-hit.wav"},
                        birch::AudioActionAsset{pilotKill, assets / "pilot-kill.wav"},
                        birch::AudioActionAsset{headshot, assets / "pilot-headshot.wav"}},
             {}, clips(assets)) {
    ensure_output();
}

bool Sound::ensure_output() {
    if (!playback_)
        return true;
    const auto now = std::chrono::steady_clock::now();
    if (now < nextCheck_)
        return bool(device_);
    nextCheck_ = now + std::chrono::seconds(2);
    const auto count = mixer_.diagnostics().callbacks;
    if (device_ && count != callbacks_) {
        callbacks_ = count;
        return true;
    }
    // A disconnected endpoint can stop consuming PCM without destroying
    // the device. Join its callback before reopening the current default.
    device_.reset();
    callbacks_ = mixer_.diagnostics().callbacks;
    device_ = birch::open_audio_device(mixer_);
    if (!device_)
        std::cerr << "Audio output unavailable. Retrying.\n";
    return bool(device_);
}

bool Sound::check_output() {
    if (!device_)
        return false;
    const auto format = device_->device_format();
    std::cout << "Playback " << device_->driver() << " " << format.rate << " Hz, "
              << format.channels << " channels\n";
    // Exercise the same pilot and device callback as live play. Never call
    // render from this thread while the device owns the mixer.
    Arena arena;
    Game game(arena, Chassis::pilot);
    levels.master = std::min(levels.master, .12F);
    // Simulate a lost endpoint and let the gameplay path recover it.
    device_.reset();
    nextCheck_ = {};
    const auto before = mixer_.diagnostics();
    for (int tick = 0; tick < 45; ++tick) {
        game.step({.fire = tick == 8});
        step(game);
        std::this_thread::sleep_for(std::chrono::milliseconds(17));
    }
    const auto after = mixer_.diagnostics();
    std::cout << "Audio callbacks " << after.callbacks - before.callbacks << ", mixed events "
              << after.mixedEvents - before.mixedEvents << ", dropped " << after.voiceDrops << '\n';
    return after.callbacks > before.callbacks && after.mixedEvents > before.mixedEvents;
}

void Sound::step(const Game &game, bool paused) {
    if (!ensure_output())
        return;
    // The ground simulation stays parked during the flight.
    const auto tick = static_cast<std::uint64_t>(
        game.campaign_shot() ? game.second_shift().ticks : game.tick());
    const auto &p = game.player();
    if (game.in_first_light() && game.first_light().report.on_air()) {
        const auto &report = game.first_light().report;
        // Cut the pod engine or any interrupted line at the programme boundary.
        if (paused || ((report.tick == 0 || report.finished()) && tick != previousTick_))
            ++session_;
        mixer_.publish({.session = session_, .tick = tick, .paused = paused}, levels);
        if (paused || tick == previousTick_)
            return;
        previousTick_ = tick;
        const auto broadcastCue = [&](GameSoundId id, float strength) {
            mixer_.enqueue({.session = session_, .tick = tick, .strength = strength, .gameCue = id});
        };
        if (report.tick == StationReport::opening)
            broadcastCue(bulletinOne, 1.F);
        if (report.tick == StationReport::second)
            broadcastCue(bulletinTwo, 1.F);
        if (report.tick == StationReport::confirmation)
            broadcastCue(bulletinThree, 1.F);
        if (report.tick == StationReport::replay + 31)
            broadcastCue(thunder, .22F);
        return;
    }
    birch::SoundSnapshot snapshot{.session = session_,
                                  .tick = tick,
                                  .listener = p.feet,
                                  .forward = {std::sin(p.yaw), 0, -std::cos(p.yaw)},
                                  .paused = paused};
    auto loop = [&](birch::SoundLoopId id, float strength) {
        snapshot.sources[snapshot.count++] = {id, p.feet, SoundCue::none, strength, id};
    };
    if (game.in_first_light()) {
        const auto &m = game.first_light();
        const float open = std::clamp((94 - m.reel) / 21.F, 0.F, 1.F);
        if (m.arrival < 480)
            loop(heavyEngines, .44F * (1.F - m.arrival / 480.F));
        if (m.strike < 30)
            loop(3, .31F);
        else if (m.strike > 53 && open > 0) {
            const float battle = m.aiming() ? .16F : .53F;
            loop(distantShells, open * battle);
            loop(distantGuns, open * battle * .68F);
            const float leak = std::max(0.F, 1.F - length(p.feet - Vec3{50, 5, -65}) / 33.F);
            loop(1, open * (.08F + .84F * leak));
            if (m.eject >= 0)
                loop(heavyEngines, open * .51F);
        }
    } else if (game.mission().olympus()) {
        if (game.campaign_shot() && tick < SecondShift::impact)
            loop(heavyEngines, tick < SecondShift::hit ? .7F : .28F);
        if (game.campaign_shot() && game.second_shift().jumped >= 0)
            loop(turbine, tick < SecondShift::impact ? .8F : .35F);
        const auto storm = olympus::weather(game.tick(), p.feet);
        loop(1, .31F + .56F * storm.gale);
        loop(2, .08F + .9F * storm.gale);
    } else if (game.assault_state()) {
        // Quiet wind outside. No rainfall or storm bed in the station.
        const bool indoors = (p.feet.z > 145 && p.feet.z < 310) || p.feet.z > 865;
        loop(1, indoors ? .05F : .22F);
        if (game.phase() == Phase::active) {
            mix_air(game, snapshot);
            mix_drops(game.match(), snapshot);
        }
    } else if (game.mission().breakers()) {
        mix_drops(game.match(), snapshot);
        const auto pump = length(p.feet - breakers::sites[0]);
        loop(1, .23F);
        loop(3, .14F + .37F * std::clamp(1.F - pump / 25.F, 0.F, 1.F));
    } else if (game.basin()) {
        mix_air(game, snapshot);
        // Uplink supplies its own wind and equipment levels. Publishing the
        // generic basin loops too would double those sources in the same tick.
        if (!game.mission().uplink()) {
            const auto wet = Arena::wetness(p.feet.x, p.feet.z);
            loop(1, .43F + .34F * wet);
            loop(3, .28F + .32F * wet);
        }
        if (game.mission().uplink()) {
            const int simTick =
                game.match().opening() ? -game.match().remaining : game.match().elapsed;
            const auto weather = uplink::sample_storm(simTick);
            const float muffle = uplink::sheltered(p.feet) ? .34F : 1.F;
            const float rain = weather.rain_at(p.feet);
            const float wind = std::clamp(length(weather.wind_at(p.feet)) / 19.F, 0.F, 1.F);
            const float exposed = std::clamp((p.feet.y - uplink::bridgeY) / 7.F, 0.F, 1.F);
            const auto nearby = [&](Vec3 point, float radius) {
                return std::clamp(1.F - length(p.feet - point) / radius, 0.F, 1.F);
            };
            const float water = nearby({std::copysign(12.F, p.feet.x), 6.8F, -35.F}, 18.F);
            const float relay = nearby({0.F, uplink::exchangeY, 47.F}, 16.F);
            const float core = nearby({}, 24.F);
            loop(1, (.22F + .55F * rain + .17F * exposed * wind) * muffle);
            loop(3, .14F + .44F * core + .26F * relay);
            if (rain > .04F || wind > .12F || water > .01F)
                loop(2, std::min(1.F, (.12F + .7F * rain + .34F * wind + .36F * water) * muffle));
        } else if (game.mission().fissure()) {
            const float storm = fissure::storm_intensity(game.match().elapsed);
            const float elev = std::clamp((p.feet.y - 10.F) / 210.F, .35F, 1.F);
            const float shelter = fissure::sheltered(p.feet) ? .30F : 1.F;
            const float gale = (.14F + .78F * storm * (.72F + .28F * elev)) * shelter;
            if (!mix_drops(game.match(), snapshot) && gale > .08F)
                loop(2, std::min(1.F, gale));
        } else if (!mix_drops(game.match(), snapshot) && p.feet.x > 400.F &&
                   !game.mission().roam()) {
            loop(2, .33F);
        }
    } else
        loop(3, .43F);
    const bool heavy = p.chassis == Chassis::goliath;
    if (p.chassis == Chassis::aircraft && p.armor > 0)
        loop(turbine, p.flight.grounded ? .26F : p.lurch.active ? 1.F : .91F);
    if (heavy && p.armor > 0)
        loop(heavyEngines, p.flight.grounded ? .36F : .9F);
    if (p.jetTicks && p.armor > 0)
        loop(turbine, 1.F);
    if (p.traversal.sliding && p.armor > 0) {
        const float speed = std::hypot(p.velocity.x, p.velocity.z);
        loop(skid, std::clamp(speed / 19.F, .35F, 1.F));
    }
    if (game.domination() || (game.assault_state() && game.phase() == Phase::active)) {
        if (tick < previousTick_)
            combatLevel_ = 0;
        const float ticks = tick > previousTick_ ? float(tick - previousTick_) : 0.F;
        mix_battlefield(game.match(), p, game.allies(), snapshot, combatLevel_, ticks,
                        game.assault_state());
    } else
        combatLevel_ = 0;
    auto mix = levels;
    if (p.thermalTicks || p.warning)
        mix.ambience *= .60F;
    if (p.killCamTicks && !p.wreckTicks)
        mix.effects *= .52F;
    mixer_.publish(snapshot, mix);
    if (paused || tick == previousTick_)
        return;
    const auto emit = [&](GameSoundId cue, float strength, std::optional<Vec3> source = {}) {
        mixer_.enqueue({.session = session_,
                        .tick = tick,
                        .position = source.value_or(p.feet),
                        .strength = strength,
                        .gameCue = cue});
    };
    if (game.in_first_light()) {
        const auto &m = game.first_light();
        if (tick == 80)
            emit(crewRecall, .94F);
        if (m.strike == 69)
            emit(crewBridge, .98F);
        if (m.strike >= 332 && m.freight >= 0 && (m.strike == 332 || m.freight == 1) && m.sortie < 0)
            emit(crewFreight, .94F);
        if (m.sortie == 24)
            emit(crewHold, .94F);
        if (m.retreat == 1)
            emit(crewRetreat, .97F);
        if (m.impact == 1)
            emit(crewEject, 1.F);
        if (m.eject >= 0 && m.airTicks == 1) {
            emit(crewGrapple, 1.F);
            emit(podDebris, .48F);
        }
        if (m.reel == DropPod::unlock)
            emit(podRelease, 1.F);
        if (tick < 454 && tick % 33 == 0)
            emit(cabHeavy, .17F);
        if (tick == 120 || tick == 456 || m.reel == 77)
            emit(acquire, .53F);
        if (tick == 482 || m.reel == 83)
            emit(advance, .44F);
        if (m.strike == 6)
            emit(incoming, .76F);
        if (m.strike == 30 || m.strike == 119 || m.airTicks == 1)
            emit(thunder, 1.F);
        if (m.strike == 43 || m.strike == 89 || m.strike == 132)
            emit(rupture, .81F);
        if (m.strike == 38 || m.strike == 60)
            emit(strike, .92F, StationLife::car(m.train_x(), m.strike).origin);
        if (m.strike >= 57 && m.strike < 1280 && m.strike % 246 == 57)
            emit(siren, .42F);
        if (m.sortie == 0 || m.reel == 94)
            emit(armor, .9F);
        if (m.reel == 0)
            emit(winch, .92F);
    }
    if (game.campaign_shot()) {
        if (tick == SecondShift::warp)
            emit(thunder, .81F);
        if (game.second_shift().jumped == game.second_shift().ticks)
            emit(rupture, .64F);
        if (game.sounds().incoming)
            emit(incoming, .8F);
        if (game.sounds().blast)
            emit(tick == SecondShift::impact ? thunder : rupture, 1.F);
        if (game.sounds().ability)
            emit(armor, .85F);
        previousTick_ = tick;
        return;
    }
    if (game.domination() && !game.match().live()) {
        const auto &m = game.match();
        if (m.opening() && m.remaining <= 180) {
            const unsigned beat = (m.remaining + 59) / 60;
            if (m.round != countdownRound_ || beat < countdownBeat_) {
                emit(beat == 1 ? advance : acquire, .72F);
                countdownRound_ = m.round;
                countdownBeat_ = beat;
            }
        }
        previousTick_ = tick;
        return;
    }
    std::uint64_t dives = 0;
    static_assert(Drone::matchScouts <= 64);
    for (const auto &drone : game.drones()) {
        if (!drone.diving || drone.friendly(p.actor) || drone.slot >= Drone::matchScouts)
            continue;
        const auto bit = std::uint64_t{1} << drone.slot;
        dives |= bit;
        const auto offset = drone.position - p.feet;
        // Harpoons acquire the walker's center. Allow for ear height and snapshot delay.
        const float range = drone.harpoon() ? air_rules::harpoonRange + 12.F : 185.F;
        if (!(air_.dives & bit) && lengthSquared(offset) < range * range)
            emit(dive, .86F, p.feet + offset * .19F);
    }
    air_.dives = dives;
    // A render frame can drain several network snapshots. Cross each
    // destruction cue once even if the initial snapshot was skipped.
    const auto elapsed =
        tick > previousTick_ ? std::min<std::uint64_t>(tick - previousTick_, 8) : 1;
    if (tick < previousTick_)
        titan_ = {};
    if (game.mission().uplink()) {
        // Spatialized rolling thunder 0.85 s after each forked lightning strike across the gorge.
        const int cycleTicks = int(uplink::weatherProfile.periodSeconds) * 60;
        const int matchClock = game.match().elapsed;
        const int inCycle = uplink::storm_tick(matchClock) % cycleTicks;
        for (std::size_t i = 0; i < uplink::lightningSeconds.size(); ++i) {
            const int pealTick = int(std::lround((uplink::lightningSeconds[i] + .85F) * 60.F));
            const int since = (inCycle - pealTick + cycleTicks) % cycleTicks;
            if (since >= 0 && static_cast<unsigned>(since) < elapsed) {
                const float gain = uplink::sheltered(p.feet) ? .68F : .96F;
                emit(thunder, gain, p.feet + (uplink::lightningSites[i] - p.feet) * .12F);
            }
        }
    }
    // Listen to the nearest event of each class. Several simultaneous strikes
    // cannot consume the entire one-shot pool or drown out the closest warning.
    AirEmitter alarm{{}, 190.F * 190.F}, blast{{}, 1300.F * 1300.F}, pulseWave{{}, 500.F * 500.F};
    AirEmitter whistle{{}, 125.F * 125.F}, fire{{}, 100.F * 100.F}, shells{{}, 160.F * 160.F};
    float exposure = 0.F;
    for (const auto &field : game.effects()) {
        const int age = game.tick() - field.start;
        const auto crossed = [&](int since) {
            return since >= 0 && static_cast<unsigned>(since) < elapsed;
        };
        const Vec3 delta = field.point - p.feet;
        if (age < 0)
            continue;
        if (field.kind == FieldKind::fallout) {
            if (age < 480) {
                if (crossed(age % 60))
                    alarm.consider(delta);
            } else {
                if (crossed(age - 480))
                    blast.consider(delta);
                const float vertical = std::max(0.F, std::abs(delta.y) - 12.F);
                const float range = std::hypot(delta.x, delta.z);
                const float pressure = std::clamp((75.F - range) / 60.F, 0.F, 1.F);
                exposure = std::max(exposure, pressure * std::max(0.F, 1.F - vertical / 18.F));
            }
        } else if (field.kind == FieldKind::barrage) {
            if (age < 180 && crossed(age % 60))
                alarm.consider(delta);
            if (age >= 153 && age < 2853 && crossed((age - 153) % 30))
                whistle.consider(field_impact(field, (age - 153) / 30) - p.feet);
            if (age >= 180 && age < 2880 && crossed((age - 180) % 30))
                shells.consider(field_impact(field, (age - 180) / 30) - p.feet);
        } else if (field.kind == FieldKind::emp && crossed(age))
            pulseWave.consider(delta);
        else if (field.kind == FieldKind::napalm && crossed(age % 60))
            fire.consider(delta);
    }
    const auto spatialCue = [&](const AirEmitter &source, Cue cue, float range, float strength) {
        if (source.distanceSquared < range * range)
            emit(cue, strength, p.feet + source.offset * (50.F / range));
    };
    for (const auto &c : game.convoys()) {
        const auto &m = c.mule;
        if (m.phase == Transport::unloading && !m.stall && unsigned(m.age) < elapsed)
            emit(winch, .6F, m.position);
        for (const auto &unit : c.units) {
            if (unit.hull <= 0 || lengthSquared(unit.feet - p.feet) > 150.F * 150.F)
                continue;
            if (unsigned(180 - unit.reload) < elapsed)
                emit(hammerShot, .85F, p.feet + (unit.feet - p.feet) * .33F);
            if (unsigned(135 - unit.reload) < elapsed)
                emit(reload, .5F, unit.feet);
        }
    }
    spatialCue(alarm, siren, 190.F, .85F);
    spatialCue(blast, thunder, 1300.F, 1.05F);
    spatialCue(pulseWave, emp, 500.F, .88F);
    spatialCue(whistle, mortar, 125.F, .63F);
    spatialCue(shells, thunder, 160.F, .57F);
    spatialCue(fire, napalm, 100.F, .61F);
    if (exposure > 0.F && tick >= titan_.nextClick) {
        emit(geiger, .22F + exposure * .59F);
        const auto jitter = float((tick * 2654435761U >> 22) & 1023U) / 1024.F;
        const float interval = std::lerp(31.F, 4.F, std::sqrt(exposure)) * (.58F + jitter);
        titan_.nextClick = tick + static_cast<unsigned>(interval);
    }
    const bool shielding = p.conversionTicks || p.barrierTicks || p.shieldTicks || p.ion.vortex;
    if (p.cloakTicks && !titan_.cloak)
        emit(optics, .54F);
    if (p.scanTicks && !titan_.scan)
        emit(thermal, .61F);
    if (shielding && !titan_.shield)
        emit(pulse, .71F);
    if ((p.coreTicks && !titan_.overdrive) || (p.escalated && !titan_.escalation))
        emit(spinUp, .75F);
    if (p.chassis == Chassis::viper && p.coreTicks && !titan_.overdrive)
        emit(sparrow, .85F);
    titan_.cloak = p.cloakTicks > 0;
    titan_.scan = p.scanTicks > 0;
    titan_.shield = shielding;
    titan_.overdrive = p.coreTicks > 0;
    titan_.escalation = p.escalated;
    if (p.critical && tick / 24 != previousTick_ / 24)
        emit(urgent, warningGain);
    if (game.team_match()) {
        const auto &seat = game.match().roster[game.match().local];
        if (seat.board && unsigned(seat.board - 1) < elapsed)
            emit(winch, .8F);
    }
    auto impactSound = [&](const Player &actor) {
        if (actor.crunch && unsigned(12 - actor.crunch) < elapsed) {
            emit(chip, .92F, actor.feet);
            emit(tread3, .78F, actor.feet);
        }
        if (actor.meleePose && unsigned(22 - actor.meleePose) < elapsed)
            emit(actor.chassis == Chassis::pilot ? boot3 : strike, .65F, actor.feet);
    };
    impactSound(p);
    for (const auto &[id, other] : game.allies())
        impactSound(other);
    const bool jet = p.chassis == Chassis::aircraft;
    const auto duration = jet ? Lurch::boomTicks : Lurch::dashTicks;
    if (p.lurch.active && static_cast<unsigned>(duration - p.lurch.active) < elapsed)
        emit(jet ? boom : lurch, jet ? .89F : .73F);
    if (p.flareTicks && static_cast<unsigned>(Player::flareDuration - p.flareTicks) < elapsed)
        emit(pulse, .76F);
    if (game.sounds().footfall) {
        const auto &steps = p.chassis == Chassis::pilot ? boots : treads;
        // A walker can plant a foot just to turn in place.
        const float pace =
            std::min(1.F, std::hypot(p.velocity.x, p.velocity.z) / frame(p.chassis).speed);
        emit(steps.at(footstepIndex_++), steps.gain * std::lerp(.55F, 1.F, pace));
    }
    if (p.hook.latchTick > 0 && tick - p.hook.latchTick < elapsed)
        emit(winch, .76F);
    if (p.chassis == Chassis::ion && p.armor > 0 && p.ion_core_active()) {
        if (p.coreTicks > IonKit::coreDuration) {
            constexpr std::array ramps{capacitor, capacitor2, capacitor3};
            const int age = IonKit::coreTotal - p.coreTicks;
            if (static_cast<unsigned>(age % 6) < elapsed) {
                const int stage = std::clamp(age * 3 / IonKit::coreWindup, 0, 2);
                emit(ramps[stage], .42F + .22F * age / IonKit::coreWindup);
            }
        } else if (static_cast<unsigned>((IonKit::coreDuration - p.coreTicks) % 8) < elapsed) {
            emit(laserCore, .78F);
        }
    }
    if (p.chassis == Chassis::pilot && p.armor > 0) {
        if (p.beamCharge) {
            // Overlapping 132 ms sweeps keep the wind-up responsive to release.
            // Catch the latest sweep when the network batches several ticks.
            constexpr std::array ramps{capacitor, capacitor2, capacitor3};
            const int age = p.beamCharge - 1;
            if (static_cast<unsigned>(age % 6) < elapsed) {
                const int stage = age * 3 / chargeTicks;
                emit(ramps[stage], .31F + .19F * age / chargeTicks);
            }
        }
        if (p.traversal.sliding && !sliding_)
            emit(tread2, .26F);
        if (p.jetTicks && !jetting_)
            emit(lurch, .30F);
    }
    sliding_ = p.traversal.sliding;
    jetting_ = p.jetTicks != 0;
    const auto award = p.awards.front();
    if (p.chassis != Chassis::pilot && award.points && tick - award.tick < elapsed)
        emit(scoreChime, award.points == 1 ? .48F : .79F);
    if (p.armor <= 0 || tick < previousTick_)
        air_ = {};
    else {
        // Keep warning cadence on the server clock, including after a batch
        // of snapshots. Never replay every missed beep on the same frame.
        if (p.warning && (air_.warning != p.warning || tick >= air_.nextWarning)) {
            emit(p.warning == 2 ? urgent : tracked, warningGain);
            air_.nextWarning = tick + (p.warning == 2 ? urgentInterval : 39);
        }
        air_.warning = p.warning;
        const bool critical = is_aircraft(p.chassis) && p.hull_fraction() <= .25F;
        if ((p.collisionWarning && !air_.collision) || (critical && !air_.critical))
            emit(urgent, warningGain);
        air_.collision = p.collisionWarning;
        air_.critical = critical;
        const int stage = p.lockTicks >= Player::lockTime      ? 3
                          : p.lockTicks > Player::lockTime / 2 ? 2
                          : p.lockTicks > 0                    ? 1
                                                               : 0;
        if (stage > air_.acquisition)
            emit(stage == 3 ? locked : acquire, stage == 3 ? .64F : .43F);
        air_.acquisition = stage;
        if (p.spin && !air_.spinning)
            emit(spinUp, .51F);
        if (heavy) {
            if (p.nightVision != air_.nightVision)
                emit(optics, .41F);
            if (p.thermalTicks && !air_.thermalTicks)
                emit(thermal, .61F);
            if (p.thermalTicks <= 45 && air_.thermalTicks > 45)
                emit(expire, .56F);
            // A network frame can skip the one-tick primary flag. The cycle
            // edge still identifies the shot, even after switching guns.
            if (p.colossusCooldown > air_.colossusCooldown &&
                p.colossusCooldown > Player::colossusCycle - 8)
                emit(colossusShot, 1.12F);
            if (air_.colossusCooldown && !p.colossusCooldown)
                emit(reload, .52F);
            if (air_.lastRotary && tick >= air_.lastRotary + 8) {
                emit(rundown, .57F);
                air_.lastRotary = 0;
            }
        } else
            air_.lastRotary = 0;
        air_.spinning = p.spin > 0;
        air_.nightVision = p.nightVision;
        air_.thermalTicks = p.thermalTicks;
        air_.colossusCooldown = p.colossusCooldown;
    }
    previousTick_ = tick;
    for (const auto &death : game.deaths()) {
        const float gain = std::clamp(1.F - length(death.feet - p.feet) / 135.F, 0.F, 1.F);
        if (gain <= 0)
            continue;
        if (death.age < elapsed)
            emit(death.explosion ? rupture : armor, gain);
        if (!death.explosion)
            for (auto at : {18U, 31U, 42U, 48U})
                if (death.age >= at && death.age - at < elapsed)
                    emit(at == 31 ? stomp : armor, gain * (at == 31 ? .8F : .43F));
    }
    if (game.match().demolition()) {
        const auto &m = game.match();
        const auto &round = m.bombs;
        if (round.intermission) {
            if (static_cast<unsigned>(breakers::intermissionTicks - round.intermission) < elapsed)
                emit(round.roundWinner == DominationMatch::team(m.local) ? scoreChime : incoming,
                     .74F);
        } else {
            for (int i = 0; i < int(breakers::sites.size()); ++i) {
                const auto &s = round.sites[i];
                if (!round.active(i) || s.destroyed)
                    continue;
                if (s.user == m.local && s.hold) {
                    const int holdTicks = s.fuse ? breakers::defuseTicks : breakers::plantTicks;
                    const auto stroke = [holdTicks](int ticks) {
                        return int(breakers::key_strokes(ticks, holdTicks) + .36F);
                    };
                    if (stroke(s.hold) > stroke(s.hold - int(elapsed)))
                        emit(optics, .28F);
                }
                if (!s.fuse)
                    continue;
                const int since = breakers::fuseTicks - s.fuse;
                const int period = breakers::beep_interval(s.fuse);
                if (static_cast<unsigned>(since) < elapsed)
                    emit(siren, .47F);
                if (static_cast<unsigned>(since % period) < elapsed)
                    emit(acquire, s.fuse <= 120 ? .84F : .59F, breakers::sites[i]);
            }
        }
    }
    if (game.firing_range()) {
        const auto &b = game.bomb_drill();
        // Cross each beat once even when a render frame spans several fixed ticks.
        if (b.hold && int(b.strokes(b.hold) + .36F) >
                          int(b.strokes(b.hold - int(elapsed)) + .36F))
            emit(optics, .28F);
        if (b.fuse && static_cast<unsigned>((b.fuseTicks - b.fuse) % b.interval()) < elapsed)
            emit(acquire, b.fuse <= 120 ? .74F : .51F, b.site + Vec3{0, 1, 0});
        if (b.defused && static_cast<unsigned>(b.resetTicks - b.cooldown) < elapsed)
            emit(scoreChime, .65F);
    }
    const auto &events = game.sounds();
    const bool pilot = p.chassis == Chassis::pilot;
    const int age = p.walker_shot_age();
    const bool pilotShot =
        pilot && p.muzzleFlash && p.armor > 0 &&
        static_cast<unsigned>(pilot_gun(p.selected).cooldown_after(p.ammo) - p.cooldown[0]) < elapsed;
    const bool primary =
        events.primary || pilotShot || (age >= 0 && static_cast<unsigned>(age) < elapsed);
    // Bound overlapping mechanical tails even under rapid fire or large Orion
    // bonuses. Confirmations still follow individual simulation results.
    const bool minigun = p.chassis == Chassis::ares;
    const bool rapid = minigun || p.coreTicks || (p.escalated && p.primary_cycle() < 6);
    const bool detail = !rapid || tick >= titan_.nextDetail;
    if (primary && rapid && detail)
        titan_.nextDetail = tick + 6;
    if (primary) {
        if (pilot) {
            const auto &shot = pilotShots[p.selected];
            emit(shot.variants[shotIndex_++ % shot.variants.size()], shot.gain);
        } else if (heavy) {
            if (p.selected == 0) {
                emit(rotaryShots[shotIndex_++ % rotaryShots.size()], rotaryGain);
                air_.lastRotary = tick;
            } else if (p.selected == 1)
                emit(hammerShot, .97F);
        } else if (jet)
            emit(dart, .79F);
        else if ((!p.escalated && !minigun) || tick >= titan_.nextReport) {
            const auto gun = walker_sound(p.chassis);
            const auto &takes = gun.report.variants;
            const Cue report = takes[shotIndex_++ % takes.size()];
            if (p.chassis == Chassis::light || p.chassis == Chassis::viper) {
                const Vec3 side{snapshot.forward.z, 0, -snapshot.forward.x};
                const auto port = p.feet + snapshot.forward * .72F +
                                  side * (p.leftBarrel ? -.23F : .23F);
                emit(report, p.chassis == Chassis::light && p.coreTicks ? .50F : gun.report.gain, port);
            } else {
                emit(report, rapid && !minigun ? .71F : gun.report.gain);
                if (minigun)
                    titan_.nextReport = tick + (p.infinite_belt() ? 2 : 4);
                else if (p.escalated)
                    titan_.nextReport = tick + 4;
            }
            if (p.firstPerson && detail)
                emit(gun.cabin, gun.cabinGain);
        }
    }
    if (events.ability && p.flareTicks != Player::flareDuration) {
        const auto &weapons = frame(p.chassis).weapons;
        if (p.chassis == Chassis::ion && p.cooldown[1] &&
            p.cooldown[1] == weapons[1].cooldownTicks)
            emit(discharge, .92F);
        else if (p.cooldown[1] && p.cooldown[1] == weapons[1].cooldownTicks && !heavy) {
            if (weapons[1].id == WeaponId::shotgun) {
                emit(hammerShot, .95F);
                emit(thunder, .68F);
            } else
                emit(p.chassis == Chassis::lynx ? sparrow : rocket, .81F);
        }
        else if (p.chassis == Chassis::medium && p.cooldown[3] == weapons[3].cooldownTicks)
            emit(discharge, .82F);
        else if (!shielding && !p.cloakTicks && !p.scanTicks && !p.coreTicks)
            emit(pulse, .63F);
    }
    // Mix at most one fresh contact per step, even in a crowded Harbor.
    // Nearby contacts carry position. Hit confirmation remains owner-only.
    const Burst *contact = nullptr;
    float best = 0;
    for (const auto &b : game.bursts()) {
        if (b.contact == Contact::standard || b.contact == Contact::jamHit ||
            static_cast<unsigned>(b.duration - b.life) >= elapsed)
            continue;
        const float distance = length(b.position - p.feet);
        if (b.contact == Contact::empPulse || b.contact == Contact::jamWave) {
            if (distance < 140.F)
                emit(emp, .88F, b.position);
            continue;
        }
        if (distance < 140.F && b.radius / (8.F + distance) > best) {
            best = b.radius / (8.F + distance);
            contact = &b;
        }
    }
    if (contact && detail) {
        const bool metal =
            contact->contact == Contact::sparks || contact->contact == Contact::spall ||
            contact->contact == Contact::flakBurst;
        emit(metal ? strike : chip,
             std::min(primary ? overlapContact : .46F, .13F + .11F * contact->radius),
             contact->position);
    }
    // Host bursts outlive an individual frame. Use the large impact to
    // carry a low-frequency report farther than the normal local blast.
    bool heavyImpact = false;
    for (const auto &b : game.bursts()) {
        if ((b.radius == 14.F || b.radius == assault::gunshipBlastRadius ||
             b.radius == assault::Tank::blastRadius) &&
            static_cast<unsigned>(b.duration - b.life) < elapsed &&
            lengthSquared(b.position - p.feet) < 500.F * 500.F) {
            emit(thunder, 1.F, p.feet + (b.position - p.feet) * .10F);
            heavyImpact = true;
            break;
        }
    }
    if (events.blast && !heavyImpact)
        emit(rupture, primary && p.chassis == Chassis::heavy ? overlapBlast : .73F);
    if (events.hurt)
        emit(armor, is_aircraft(p.chassis) ? .94F : .63F);
    if (events.shieldBreak)
        emit(shieldBreak, .85F);
    if (events.incoming)
        emit(incoming, .73F, events.hostilePort);
    // The published count selects the fresh prefix of the newest-first owner
    // history. Queue in contact order and retain each authoritative tick.
    for (unsigned hit = events.hit; hit > 0; --hit) {
        const auto at = p.hits.ticks[hit - 1];
        const auto cue = p.hits.kinds[hit - 1] == HitKind::headshot ? headshot
                         : !pilot ? SoundCue::hitConfirm
                         : p.scored_hit(at) ? pilotKill : pilotHit;
        mixer_.enqueue({.session = session_, .tick = static_cast<std::uint64_t>(at),
                        .cue = cue, .strength = pilot ? pilotHitGain : hitGain});
    }
    if (events.reload)
        emit(reload, .65F);
    if (events.advance)
        emit(advance, .55F);
}

bool Sound::check() {
    mixer_.publish({.session = session_}, {});
    std::array<float, 2048> pcm{};
    constexpr std::array confirmations{pilotKill, pilotHit, headshot, SoundCue::hitConfirm};
    for (size_t i = 0; i < confirmations.size() + names.size(); ++i) {
        const auto before = mixer_.diagnostics().mixedEvents;
        const auto cue = i < confirmations.size() ? confirmations[i] : SoundCue::none;
        const auto id = i < confirmations.size() ? 0 : i + 1 - confirmations.size();
        if (!mixer_.enqueue({.session = session_, .cue = cue,
                             .gameCue = static_cast<GameSoundId>(id)}))
            return false;
        mixer_.render(pcm);
        if (mixer_.diagnostics().mixedEvents != before + 1 ||
            std::ranges::none_of(pcm, [](float sample) { return std::abs(sample) > .001F; }))
            return false;
        for (int block = 0; block < 52; ++block)
            mixer_.render(pcm);
    }
    // Check the contact on its own at normal game levels. Ringing or a long
    // tail is particularly conspicuous when the next sprint step arrives.
    for (const auto &steps : {boots, treads}) {
        mixer_.publish({.session = ++session_}, levels);
        for (int i = 0; i < 8; ++i)
            mixer_.render(pcm);
        for (unsigned i = 0; i < 3; ++i) {
            mixer_.enqueue({.session = session_, .strength = steps.gain, .gameCue = steps.at(i)});
            float peak = 0, energy = 0, tail = 0;
            for (int block = 0; block < 12; ++block) {
                mixer_.render(pcm);
                for (float sample : pcm) {
                    peak = std::max(peak, std::abs(sample));
                    energy += sample * sample;
                    if (block >= 4)
                        tail += sample * sample;
                }
            }
            if (peak < .01F || peak > .055F || tail > .04F * energy)
                return false;
        }
    }
    std::cout << "PASS quiet pilot and Titan footsteps, three short variants each\n";
    // Stress the overlapping tails at full effects and master volume. Use each
    // slot's real cadence and include a simultaneous confirmation on every shot.
    std::array<float, birch::kAudioRate * birch::kAudioChannels / 60> tickPcm{};
    float peak = 0;
    for (int slot = 0; slot < pilotSlots; ++slot) {
        const auto &gun = pilot_gun(slot);
        const auto &shot = pilotShots[slot];
        mixer_.publish({.session = ++session_}, {.master = 1, .effects = 1});
        for (int t = 0; t < 20; ++t)
            mixer_.render(tickPcm);
        for (int i = 0; i < gun.magazine; ++i) {
            mixer_.enqueue({.session = session_,
                            .strength = shot.gain,
                            .gameCue = shot.variants[i % shot.variants.size()]});
            mixer_.enqueue({.session = session_, .cue = confirmations[i % 3],
                            .strength = pilotHitGain});
            const int cadence = std::max(gun.cooldown_after(gun.magazine - i - 1),
                                         gun.semiAuto && gun.burst == 1 ? 5 : 1);
            for (int t = 0; t < cadence; ++t) {
                mixer_.render(tickPcm);
                for (float sample : tickPcm)
                    peak = std::max(peak, std::abs(sample));
            }
        }
        const auto current = mixer_.diagnostics();
        if (current.clipping || current.voiceDrops || current.queueDrops) {
            std::cerr << gun.shot.name << " peak " << peak << " clips " << current.clipping
                      << " voice drops " << current.voiceDrops << " queue drops "
                      << current.queueDrops << "\n";
            return false;
        }
    }
    const auto stats = mixer_.diagnostics();
    if (peak < .7F)
        return false;
    std::cout << "PASS full-volume pilot magazines with hit confirmations, peak " << peak << "\n";
    for (Chassis chassis :
         {Chassis::light, Chassis::medium, Chassis::heavy, Chassis::lynx, Chassis::ion, Chassis::viper}) {
        const auto gun = walker_sound(chassis);
        const auto &spec = frame(chassis);
        mixer_.publish({.session = ++session_}, {.master = 1, .effects = 1});
        for (int t = 0; t < 20; ++t)
            mixer_.render(tickPcm);
        float maximum = 0;
        for (int i = 0; i < spec.magazine; ++i) {
            const auto &takes = gun.report.variants;
            mixer_.enqueue({.session = session_,
                            .strength = gun.report.gain,
                            .gameCue = takes[static_cast<unsigned>(i) % takes.size()]});
            mixer_.enqueue({.session = session_, .strength = gun.cabinGain, .gameCue = gun.cabin});
            mixer_.enqueue({.session = session_, .cue = SoundCue::hitConfirm, .strength = hitGain});
            if (chassis == Chassis::heavy)
                mixer_.enqueue({.session = session_, .strength = overlapBlast, .gameCue = rupture});
            else
                mixer_.enqueue(
                    {.session = session_, .strength = overlapContact, .gameCue = strike});
            for (int t = 0; t < spec.weapons[0].cooldownTicks; ++t) {
                mixer_.render(tickPcm);
                for (float sample : tickPcm)
                    maximum = std::max(maximum, std::abs(sample));
            }
        }
        const auto result = mixer_.diagnostics();
        if (result.clipping || result.voiceDrops || result.queueDrops || maximum < .5F) {
            std::cerr << spec.name << " peak " << maximum << " clips " << result.clipping
                      << " voice drops " << result.voiceDrops << " queue drops " << result.queueDrops << "\n";
            return false;
        }
        std::cout << "PASS " << spec.name << " cockpit magazine with simultaneous contacts, peak "
                  << maximum << "\n";
    }
    // Exercise the densest overlap separately from the pilot rack. Even with
    // an incoming warning, a continuous burst must leave room for hit cues.
    birch::SoundSnapshot flight{.session = ++session_};
    flight.sources[flight.count++] = {heavyEngines, {}, SoundCue::none, .9F, heavyEngines};
    mixer_.publish(flight, {.master = 1, .effects = 1, .ambience = .6F});
    const auto cadence = frame(Chassis::goliath).weapons[0].cooldownTicks;
    if (cadence <= 0)
        return false;
    for (int t = 0; t < 120; ++t) {
        if (t % urgentInterval == 0)
            mixer_.enqueue({.session = session_, .strength = warningGain, .gameCue = urgent});
        if (t % cadence == 0) {
            mixer_.enqueue({.session = session_,
                            .strength = rotaryGain,
                            .gameCue = rotaryShots[(t / cadence) % rotaryShots.size()]});
            mixer_.enqueue({.session = session_, .cue = SoundCue::hitConfirm, .strength = hitGain});
        }
        mixer_.render(tickPcm);
    }
    const auto airStats = mixer_.diagnostics();
    if (airStats.clipping || airStats.voiceDrops || airStats.queueDrops ||
        airStats.mixedEvents <= stats.mixedEvents)
        return false;
    std::cout << "PASS Goliath rotor, incoming warning and hit mix\n";
    {
        DominationMatch match{};
        match.local = 1;
        Player local{};
        local.chassis = Chassis::pilot;
        local.armor = 100;
        local.feet = match.flag_pos(2);
        std::map<std::uint64_t, Player> others;
        float level = 0;
        birch::SoundSnapshot scene{.session = ++session_};
        const auto update = [&](float ticks) {
            scene.count = 0;
            scene.listener = local.feet;
            mix_battlefield(match, local, others, scene, level, ticks);
        };
        update(60);
        if (scene.count)
            return false;
        match.stage = DominationMatch::Stage::live;
        const auto pressure = [&] { return objective_pressure(match, local, others); };
        others[2] = local;
        others[2].feet = match.flag_pos(0);
        if (pressure() != 0)
            return false;
        others[2] = local;
        const float duel = pressure();
        // The two lift landings are 160 m apart vertically. Securing one
        // must silence its fighting layer without silencing the other.
        assault::MatchState front{};
        front.stage = 2;
        front.line = front.approaches[front.stage];
        const auto liftPressure = [&] { return objective_pressure(match, local, others, &front); };
        others[2].feet = local.feet = front.goal(2);
        if (liftPressure() != duel)
            return false;
        front.progress[2] = 1.F;
        if (liftPressure() != 0)
            return false;
        others[2].feet = local.feet = front.goal(3);
        if (liftPressure() != duel)
            return false;
        others[2].feet = local.feet = match.flag_pos(2);
        others[3] = others[5] = others[7] = local;
        others[4] = others[6] = others[8] = others[34] = local;
        others[4].armor = 0;
        others[6].cloakTicks = 60;
        others[8].chassis = Chassis::aircraft;
        if (duel <= 0 || pressure() != duel)
            return false;
        update(36);
        if (scene.count != 2 || level <= 0 || level >= duel)
            return false;
        others[4] = others[6] = others[8] = local;
        const float crowd = pressure();
        if (crowd <= duel || crowd >= 1)
            return false;
        local.feet.x += 65.F;
        if (pressure() <= 0 || pressure() >= crowd)
            return false;
        local.feet = match.flag_pos(2);
        // Measure both complete loops at stock levels, clear of previous one-shots.
        mixer_.publish(scene, levels);
        for (int t = 0; t < 60; ++t)
            mixer_.render(tickPcm);
        const auto measure = [&] {
            update(1200);
            mixer_.publish(scene, levels);
            double energy = 0;
            float maximum = 0;
            for (int t = 0; t < 12 * 60; ++t) {
                mixer_.render(tickPcm);
                for (float sample : tickPcm) {
                    energy += sample * sample;
                    maximum = std::max(maximum, std::abs(sample));
                }
            }
            return std::pair{std::sqrt(energy / (12 * 60 * tickPcm.size())), maximum};
        };
        const auto [busy, loudest] = measure();
        match.deathmatch = true;
        update(60);
        if (level <= 0 || level >= crowd || pressure() != 0)
            return false;
        const auto [quiet, basePeak] = measure();
        match.stage = DominationMatch::Stage::results;
        update(1);
        if (scene.count || level != 0 || quiet <= .0001 || busy < 2 * quiet || loudest > .03F ||
            basePeak >= loudest)
            return false;
        std::cout << "PASS battlefield ambience, base RMS " << quiet << ", 4v4 RMS " << busy
                  << ", peak " << loudest << "\n";
    }
    {
        DominationMatch drops{};
        auto &first = drops.roster[1];
        first.landing = {-10.F, 0, 0};
        auto &second = drops.roster[2];
        second.landing = {10.F, 0, 0};
        birch::SoundSnapshot approach{.session = ++session_, .forward = {0, 0, -1}};
        mixer_.publish(approach, levels);
        for (int t = 0; t < 30; ++t)
            mixer_.render(tickPcm);
        float previous = 0;
        double early = 0, late = 0, opposite = 0;
        for (int t = 0; t < 150; ++t) {
            first.drop = 150 - t;
            approach.count = 0;
            approach.tick = t;
            if (!mix_drops(drops, approach) || approach.count != 1 ||
                approach.sources[0].strength <= previous)
                return false;
            previous = approach.sources[0].strength;
            mixer_.publish(approach, levels);
            mixer_.render(tickPcm);
            for (size_t i = 0; i < tickPcm.size(); i += 2) {
                if (t < 30)
                    early += tickPcm[i + 1] * tickPcm[i + 1];
                if (t >= 120) {
                    late += tickPcm[i + 1] * tickPcm[i + 1];
                    opposite += tickPcm[i] * tickPcm[i];
                }
            }
        }
        if (late < early * 16 || late < opposite * 4 || late < .001)
            return false;
        second.drop = 75;
        approach.count = 0;
        if (!mix_drops(drops, approach) || approach.count != 2 ||
            approach.sources[0].key == approach.sources[1].key ||
            approach.sources[0].position.x * approach.sources[1].position.x >= 0)
            return false;
        first.drop = 0;
        approach.count = 0;
        if (!mix_drops(drops, approach) || approach.count != 1 ||
            approach.sources[0].position.x <= 0)
            return false;
        second.drop = 0;
        approach.count = 0;
        if (mix_drops(drops, approach) || approach.count)
            return false;
        std::cout
            << "PASS stereo drop approach over 150 ticks, overlapping drops and cancellation\n";
    }
    for (birch::SoundLoopId id = 1; id <= distantShells; ++id) {
        birch::SoundSnapshot snapshot{.session = ++session_};
        snapshot.sources[0] = {id, {}, SoundCue::none, 1.F, id};
        snapshot.count = 1;
        mixer_.publish(snapshot, {});
        // Clear the previous voice, then include the quiet gaps between bursts.
        for (int block = 0; block < 12; ++block)
            mixer_.render(pcm);
        bool audible = false;
        for (int block = 0; block < (id >= distantGuns ? 240 : 1) && !audible; ++block) {
            mixer_.render(pcm);
            audible =
                std::ranges::any_of(pcm, [](float sample) { return std::abs(sample) > .001F; });
        }
        if (!audible)
            return false;
    }
    std::cout << "PASS " << names.size() + confirmations.size() << " one-shots and "
              << int(distantShells) << " loops mixed offline\n";
    return mixer_.diagnostics().clipping == 0;
}
} // namespace bittitan
