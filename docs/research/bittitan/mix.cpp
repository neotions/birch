// Offline research fixture. The event schedule is synthetic. No game state is advanced.
#include "games/bittitan/game.hpp"
#include "games/bittitan/sound.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace birch;
using namespace bittitan;

void trial(char name, bool foley, bool click) {
    const std::array actions{AudioActionAsset{SoundCue::gameAction1, "discharge.wav"}};
    const std::array variants{GameSoundAsset{1, "take1.wav"}, GameSoundAsset{2, "take2.wav"},
                              GameSoundAsset{3, "take3.wav"}};
    AudioMixer mix(".", {}, click ? "click.wav" : "confirm.wav", actions, {}, variants);
    std::ofstream out(std::string(1, name) + ".f32", std::ios::binary);
    // Freeze the two rhythms from pilot_gun at 04fd8414 for a repeatable comparison.
    constexpr int interval = 7, spacing = 4;
    int shots = 0;
    for (int t = 0; t < 210; ++t) {
        const auto tick = static_cast<std::uint64_t>(t);
        mix.publish({.session = 1, .tick = tick}, {.master = .75F, .effects = .67F, .ambience = 0});
        const auto burst = [t](int start, int period) {
            return t >= start && t < start + 6 * period && (t - start) % period == 0;
        };
        const bool fast = burst(157, spacing);
        if (t == 12 || t == 48 || burst(84, interval) || fast) {
            // Keep both isolated examples identical apart from confirmation.
            const auto id = static_cast<GameSoundId>(foley ? 1 + (shots < 2 ? 0 : shots % 3) : 0);
            if (!mix.enqueue({.session = 1,
                              .tick = tick,
                              .cue = foley ? SoundCue::none : SoundCue::gameAction1,
                              .strength = fast ? .57F : .74F,
                              .gameCue = id}))
                throw std::runtime_error("shot enqueue");
            ++shots;
            if ((shots == 2 || shots == 4 || shots == 7 || shots >= 12) &&
                !mix.enqueue(
                    {.session = 1, .tick = tick, .cue = SoundCue::hitConfirm, .strength = .75F}))
                throw std::runtime_error("hit enqueue");
        }
        std::array<float, 800 * kAudioChannels> pcm{};
        mix.render(pcm);
        out.write(reinterpret_cast<const char *>(pcm.data()), sizeof(pcm));
    }
    out.close();
    const auto d = mix.diagnostics();
    std::cout << name << " events " << d.mixedEvents << " clips " << d.clipping << " drops "
              << d.voiceDrops + d.queueDrops << " stale " << d.staleEvents << '\n';
    if (!out || shots != 14 || d.mixedEvents != 20 || d.clipping || d.voiceDrops || d.queueDrops ||
        d.staleEvents)
        throw std::runtime_error("fixture failed");
}
} // namespace

int main() {
    if (!bittitan::Sound(".", false).check())
        return 1;
    for (float distance : {10.F, 30.F}) {
        bittitan::Tracer tracer{{}, {0, 0, distance}, {}, 4, .040F};
        while (tracer.age < tracer.life && tracer.segment().second.z < distance - .001F)
            ++tracer.age;
        std::cout << "AR tracer " << distance << " m, first arrival age " << tracer.age << '\n';
    }
    bittitan::Player p{};
    p.focus.retarget(true);
    for (int tick = 1; tick <= 20; ++tick) {
        p.focus.advance(bittitan::stepSeconds);
        std::cout << "focus " << tick << " " << p.focus.phase() << '\n';
    }
    trial('A', false, false);
    trial('B', true, false);
    trial('C', true, true);
    trial('D', false, true);
}
