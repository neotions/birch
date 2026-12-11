#include "campaign_bootstrap.hpp"
#include "campaign_lobby.hpp"
#include "campaign_presentation.hpp"
#include "progression.hpp"
#include "title_menu.hpp"
#include "world.hpp"
#include "birch/path.hpp"
#include "birch/script.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace dangerous_cavern::campaign {
namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

struct StopVerificationHost {
    Lobby &lobby;
    ~StopVerificationHost() { lobby.stop_host(); }
};

void require(bool condition, std::string_view message) {
    if (!condition)
        throw std::runtime_error(std::string(message));
}

template <class Poll, class Ready>
bool wait_until(Poll poll, Ready ready, Clock::duration timeout) {
    const auto deadline = Clock::now() + timeout;
    do {
        poll();
        if (ready())
            return true;
        std::this_thread::sleep_for(12ms);
    } while (Clock::now() < deadline);
    return false;
}

void wait_lobby(Lobby &lobby, LobbyPhase ready) {
    (void)wait_until([&] { lobby.poll(); }, [&] {
        return lobby.phase() == ready || lobby.phase() == LobbyPhase::failed;
    }, 55s);
    require(lobby.phase() == ready, lobby.error().empty() ? "Timed out in the campaign lobby." : lobby.error());
}

std::optional<PlayerView> actor_view(const Client &client, std::uint64_t actor, bool ownActor) {
    const auto *shared = client.public_view();
    if (!shared)
        return {};
    const auto found = std::ranges::find_if(shared->players, [&](const PlayerView &player) {
        return ownActor ? player.actor == actor : player.actor != actor;
    });
    return found == shared->players.end() ? std::nullopt : std::optional{*found};
}

float horizontal_distance(birch::Vec3 from, birch::Vec3 to) {
    return std::hypot(from.x - to.x, from.z - to.z);
}

void verify_host(Lobby &lobby, const OwnerView &owner, std::string_view projection) {
    auto &client = lobby.client();
    const auto hostPid = lobby.host_pid();
    require(hostPid != 0 && hostPid != GetCurrentProcessId() && lobby.owns_host(),
            "Host Local did not launch a dedicated child process.");
    std::cout << "BOOTSTRAP_HOST pid=" << GetCurrentProcessId() << " dedicated=" << hostPid
              << " actor=" << owner.actor << " item=danger_sword profile=isolated " << projection << std::endl;
    std::cout << "BOOTSTRAP_INVITE " << lobby.local_invite() << std::endl;

    std::optional<PlayerView> initialPeer;
    std::optional<PlayerView> movingPeer;
    auto observed = wait_until([&] { client.poll(); }, [&] {
        const auto peer = actor_view(client, owner.actor, false);
        if (!peer || !peer->connected)
            return false;
        if (!initialPeer)
            initialPeer = peer;
        else if (horizontal_distance(initialPeer->feet, peer->feet) >= .10F)
            movingPeer = peer;
        return movingPeer.has_value();
    }, 35s);
    require(observed, "The Host Local client did not observe the independent guest moving in Birch Brook.");

    lobby.cancel();
    require(lobby.owns_host() && lobby.host_pid() == hostPid, "Leaving the client also stopped the local host.");
    std::cout << "BOOTSTRAP_HOST_LEFT peer=" << movingPeer->actor << " moved="
              << horizontal_distance(initialPeer->feet, movingPeer->feet) << " dedicated_still_running=1" << std::endl;

    // The independent test driver acknowledges that Join observed the departure
    // and resumed. The host stays live while that client still needs it.
    const auto input = GetStdHandle(STD_INPUT_HANDLE);
    bool acknowledged = false;
    (void)wait_until([&] {
        DWORD available{}, count{};
        char value{};
        if (PeekNamedPipe(input, nullptr, 0, nullptr, &available, nullptr) && available != 0 &&
            ReadFile(input, &value, 1, &count, nullptr) && count == 1)
            acknowledged = value == 'q';
    }, [&] { return acknowledged || !lobby.owns_host(); }, 25s);
    require(acknowledged && lobby.owns_host(), "The Join Invite client could not finish while the host remained live.");
}

void verify_join(Lobby &lobby, const OwnerView &owner, std::string_view projection) {
    auto &client = lobby.client();
    require(!lobby.owns_host() && lobby.host_pid() == 0, "Join Invite unexpectedly started another local host.");
    require(wait_until([&] { client.poll(); }, [&] {
        return actor_view(client, owner.actor, false).has_value() && actor_view(client, owner.actor, true).has_value();
    }, 12s), "Join Invite did not receive both players in Birch Brook.");
    const auto ownStart = actor_view(client, owner.actor, true)->feet;
    const auto peerId = actor_view(client, owner.actor, false)->actor;
    std::cout << "BOOTSTRAP_JOIN pid=" << GetCurrentProcessId() << " actor=" << owner.actor << " peer=" << peerId
              << " item=danger_wand profile=isolated " << projection << std::endl;

    // Follow the existing Birch Hearth exit lane using ordinary client movement.
    // Start after a clean baseline has reached the other client's host loop.
    std::this_thread::sleep_for(250ms);
    const auto exit = starter_exit_waypoints();
    const auto toward = exit[1] - ownStart;
    client.set_controls(true);
    client.set_motion({.aim = {.yaw = std::atan2(toward.x, toward.z)}, .forward = .7F});
    std::optional<PlayerView> ownMoved;
    const auto moved = wait_until([&] { client.poll(); }, [&] {
        ownMoved = actor_view(client, owner.actor, true);
        return ownMoved && horizontal_distance(ownStart, ownMoved->feet) >= .28F;
    }, 9s);
    client.set_controls(false);
    require(moved, "The Join Invite client's movement did not reach the authoritative world.");
    require(wait_until([&] { client.poll(); }, [&] {
        const auto peer = actor_view(client, owner.actor, false);
        return peer && !peer->connected;
    }, 10s), "Join Invite did not receive the Host Local client's departure.");
    const auto originalGeneration = client.control_generation();
    require(client.reconnect(), "The Join Invite client could not start resume.");
    require(wait_until([&] { client.poll(); }, [&] {
        return client.phase() == ClientPhase::playing && client.control_generation() > originalGeneration;
    }, 9s), "The Join Invite client could not resume on its original host.");
    const auto *resumed = client.owner_view();
    require(resumed && resumed->actor == owner.actor && resumed->items == owner.items &&
            resumed->experience == owner.experience, "Resume did not preserve the same guest and inventory.");
    std::cout << "BOOTSTRAP_RESUME actor=" << resumed->actor << " generation=" << client.control_generation()
              << " original_generation=" << originalGeneration << " moved=" << horizontal_distance(ownStart, ownMoved->feet)
              << " inventory_preserved=1" << std::endl;
}

} // namespace

int verify_bootstrap(int argc, char *argv[]) {
    const auto role = argc >= 3 ? std::string_view(argv[2]) : std::string_view{};
    const bool hosting = role == "host" && argc == 4;
    const bool joining = role == "join" && argc == 5;
    require(hosting || joining, "The headless bootstrap check requires its host or join test role and a test profile.");
    const auto profile = birch::path_from_utf8(argv[3]);
    require(!profile.empty() && character_profile(TitleChoice::play, profile) == profile &&
            character_profile(TitleChoice::coop, profile).empty() &&
            character_profile(TitleChoice::dungeonTest, profile).empty(), "Solo character profile isolation failed.");

    Lobby lobby;
    const StopVerificationHost stop{lobby};
    const bool began = lobby.begin(hosting ? LobbyAction::hostLocal : LobbyAction::joinInvite,
                                  joining ? std::string_view(argv[4]) : std::string_view{});
    require(began,
            lobby.error().empty() ? "Could not start the selected campaign lobby." : lobby.error());
    if (hosting)
        std::cout << "BOOTSTRAP_CHILD pid=" << lobby.host_pid() << std::endl;
    wait_lobby(lobby, LobbyPhase::chooseClass);
    const auto discipline = hosting ? Discipline::melee : Discipline::magic;
    require(lobby.choose(discipline), "Could not choose the bootstrap check class.");
    wait_lobby(lobby, LobbyPhase::playing);

    auto &client = lobby.client();
    const auto *owned = client.owner_view();
    const auto expectedItem = hosting ? "danger_sword" : "danger_wand";
    const auto startingHealth = discipline_health(birch::AttributeRange{0.F, 100.F, 100.F}, discipline).initial;
    require(owned && owned->actor != 0 && owned->health == startingHealth && owned->experience == 0 &&
            owned->items.size() == 1U && owned->items.front() == expectedItem,
            "The campaign did not initialize the expected class inventory and vitals.");
    const auto owner = *owned;
    const auto paths = birch::app::resolve_world_paths();
    auto content = birch::load_player_content(paths.assets / "engine/assets/world_items.lua");
    content.experience = experienceRange;
    const auto projection = verify_campaign_presentation(client, paths, content);
    require(projection.has_value(), "Could not apply the authoritative owner and world state to the campaign presentation.");
    if (hosting)
        verify_host(lobby, owner, *projection);
    else
        verify_join(lobby, owner, *projection);
    return 0;
}

} // namespace dangerous_cavern::campaign
