// Standalone timing probe. See docs/CAVERN_INPUT_TIMING.md for scope and commands.
#include "birch/world_play.hpp"
#include "games/dangerous_cavern/campaign_client.hpp"
#include "games/dangerous_cavern/campaign_host.hpp"
#include "games/dangerous_cavern/launch.hpp"
#include "games/shared/identity/identity_provider.hpp"
#include <chrono>
#include <iostream>
#include <string_view>
#include <thread>

using namespace std::chrono_literals;
namespace dc = dangerous_cavern;
namespace coop = dangerous_cavern::campaign;
const std::filesystem::path packs = "build/windows-release/Release/world-packs";

int solo() {
    birch::ColumnRuntimeConfig cfg;
    cfg.column_bytes = 48U * 1024U * 1024U;
    birch::WorldPlay play{dc::load(packs / dc::packName), nullptr, cfg, {}, dc::playable_bounds()};
    const auto end = std::chrono::steady_clock::now() + 25s;
    while (!play.ready() && std::chrono::steady_clock::now() < end) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    if (!play.ready())
        return 2;
    for (int i = 0; i < 24; ++i)
        play.tick({});
    if (!play.grounded())
        return 3;
    const auto start = play.position();
    for (int tick = 1; tick <= 46; ++tick) {
        auto pos = play.position();
        auto eye = play.eye();
        play.tick({{tick <= 24 ? 1.F : 0.F, 0, 0}});
        const auto dx = play.position().x - pos.x;
        std::cout << tick << " held=" << (tick <= 24) << " x=" << play.position().x - start.x
                  << " dx=" << dx << " eye_dx=" << play.eye().x - eye.x
                  << " speed=" << dx / birch::kWorldFixedStep << " grounded=" << play.grounded()
                  << '\n';
    }
    return 0;
}

int network() {
    using Clock = coop::Client::Clock;
    coop::LocalHost host(packs, std::filesystem::current_path());
    const auto end = Clock::now() + 30s;
    while (!host.ready() && Clock::now() < end) {
        host.pump_loading();
        std::this_thread::sleep_for(1ms);
    }
    if (!host.ready() || !host.listen(0, "127.0.0.1"))
        return 4;
    coop::Client client;
    if (!client.connect(birch::identity::encode_opaque_invite(
            {"127.0.0.1", host.port(), host.issue_invite().token})))
        return 5;
    auto t = Clock::now();
    const auto pump = [&] {
        for (int i = 0; i < 48; ++i) {
            t += 8333333ns;
            client.poll(t);
            host.step();
            client.poll(t);
            std::this_thread::sleep_for(1ms);
        }
    };
    pump();
    if (client.phase() != coop::ClientPhase::lobby)
        return 6;
    if (!client.send({coop::Action::choose_discipline, {}, 2}))
        return 7;
    pump();
    if (client.phase() != coop::ClientPhase::playing)
        return 8;
    client.set_controls(true);
    (void)client.take_inputs();
    // Hold each change for two render frames. The last variant models a
    // keyboard edge timestamped 8 ms before the render poll.
    for (double phase : {0.50, 0.94})
        for (int variant : {0, 1, 2}) {
            for (int hz : {60, 120, 30}) {
                t += 10ms;
                client.poll(t);
                t += std::chrono::nanoseconds(
                    static_cast<long long>((1. + phase - client.input_phase()) * 1e9 / 120.));
                client.pump_inputs(t);
                (void)client.take_inputs();
                for (int j = 0; j < 3; ++j)
                    host.step();
                for (int i = 0; i < 8; ++i) {
                    const float forward = (i % 4 < 2) ? 1.F : 0.F;
                    const coop::Motion motion{{1.5707963F, 0.F}, forward};
                    t += std::chrono::nanoseconds(1000000000 / hz);
                    if (variant == 1)
                        client.set_motion(motion);
                    if (variant == 2) {
                        client.pump_network(t);
                        if (i % 2 == 0)
                            client.movement_edge(1, 0, forward > 0, t - 8ms);
                        client.sample_motion({motion.aim}, {.forward = forward > 0}, t);
                    } else {
                        client.poll(t);
                    }
                    const auto pre = client.take_inputs();
                    const auto frac = client.input_phase();
                    if (variant == 0)
                        client.set_motion(motion);
                    client.pump_inputs(t + 1ms);
                    const auto post = client.take_inputs();
                    std::cout << (variant == 2 ? "timestamped"
                                  : variant    ? "control"
                                               : "legacy")
                              << " phase=" << frac << " hz=" << hz << " frame=" << i
                              << " want=" << forward << " poll=";
                    for (const auto &f : pre)
                        std::cout << f.motion().forward;
                    std::cout << " after=";
                    for (const auto &f : post)
                        std::cout << f.motion().forward;
                    std::cout << '\n';
                    for (int j = 0; j < 120 / hz; ++j)
                        host.step();
                    if (client.phase() != coop::ClientPhase::playing)
                        return 9;
                }
            }
        }
    client.disconnect();
    return 0;
}
int main(int argc, char **argv) {
    if (argc == 1)
        return solo();
    if (argc == 2 && std::string_view{argv[1]} == "loopback")
        return network();
    return 1;
}
