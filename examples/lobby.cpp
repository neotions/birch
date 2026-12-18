#include "birch/net_lobby.hpp"
#include "birch/net_tick_pacer.hpp"

#include <chrono>
#include <iostream>
#include <stdexcept>

namespace {
using namespace birch::net;

void check(LobbyError result) {
    if (result != LobbyError::none)
        throw std::runtime_error("Lobby error " + std::to_string(static_cast<int>(result)));
}

void run() {
    LobbyHost host;
    check(host.create({.minPlayers = 2, .capacity = 8}));
    const auto invite = host.issue_invite();
    std::cout << "Lobby created\n";

    LobbyClient alice, bob;
    HostTickPacer clock(120);
    const auto deadline = LobbyClient::Clock::now() + std::chrono::seconds(10);
    const auto advanceUntil = [&](auto done) {
        while (!done()) {
            if (LobbyClient::Clock::now() >= deadline)
                throw std::runtime_error("Timed out waiting for lobby agreement");
            clock.wait();
            check(host.pump());
            check(alice.poll());
            check(bob.poll());
        }
    };
    const auto agree = [&] {
        return alice.snapshot() == host.snapshot() && bob.snapshot() == host.snapshot();
    };

    check(alice.join(invite, "Alice"));
    advanceUntil([&] { return alice.state() == LobbyClientState::joined; });
    std::cout << "Alice joined    1/8\n";
    check(bob.join(invite, "Bob"));
    advanceUntil([&] { return agree() && host.snapshot().members.size() == 2; });
    const auto members = host.snapshot().members;
    if (members[0].id != alice.member_id() || members[0].name != "Alice" ||
        members[1].id != bob.member_id() || members[1].name != "Bob" ||
        alice.member_id() == bob.member_id())
        throw std::runtime_error("Unexpected roster");
    std::cout << "Bob joined      2/8\n";

    check(alice.set_ready(true));
    advanceUntil([&] {
        const auto &current = host.snapshot().members;
        return agree() && current.size() == 2 && current[0].ready && !current[1].ready;
    });
    std::cout << "Alice ready     1/2\n";
    check(bob.set_ready(true));
    advanceUntil([&] { return agree() && host.snapshot().can_start(); });
    std::cout << "Bob ready       2/2\n";

    const auto readyRoster = host.snapshot().members;
    check(host.start());
    advanceUntil([&] { return host.snapshot().start && agree(); });
    const auto &result = *host.snapshot().start;
    if (!result.hostTick || result.room != host.snapshot().room || result.members != readyRoster)
        throw std::runtime_error("Invalid start result");
    std::cout << "Host started the session\n"
              << "Both clients confirmed the same starting roster and tick " << result.hostTick
              << "\n";
}
} // namespace

int main() {
    try {
        run();
        std::cout << "PASS\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
