#pragma once
#include "arena.hpp"
#include "birch/net_loopback.hpp"
#include "birch/net_lobby.hpp"
#include "game.hpp"
#include <chrono>
#include <deque>
#include <optional>
#include <thread>

namespace bittitan {
#if defined(_WIN32) || defined(__linux__)
void check_domination(bool capacityOnly);
void check_assault_network();
void check_eden();
void check_transports();
void check_fissure();
void check_heavenfall();
void check_uplink();
void check_grunt_lift(Arena &arena);
void check_pilot_timing(Arena &arena);
void check_basin(birch::Renderer &renderer, const std::filesystem::path &out);
class BasinHost {
  public:
    // Resolve once before starting a local host so its loading view matches the draw.
    static DominationMatch::Map opening_map(bool domination,
                                            std::optional<DominationMatch::Map> requested);
    // The dedicated child has no LAN invite. Only its parent issues tickets.
    using ConnectionObserver = std::function<void(const birch::net::ConnectionObservation &,
                                                  const SquadMember *, std::uint32_t)>;
    struct AssaultRoom {};
    explicit BasinHost(AssaultRoom, ConnectionObserver observe = {});
    explicit BasinHost(HarborTime time = HarborTime::day, ConnectionObserver observe = {},
                       bool domination = false, std::optional<DominationMatch::Map> startMap = {},
                       bool featured = false);
    explicit BasinHost(std::string_view address, std::uint16_t port = 0,
                       HarborTime time = HarborTime::day, bool domination = false,
                       std::optional<DominationMatch::Map> startMap = {}, bool featured = false);
    std::optional<std::uint64_t> issue_ticket(std::uint64_t account, std::string_view name);
    [[nodiscard]] bool name_in_use(std::string_view name) const;
    auto port() const {
        return server_.port();
    }
    auto online() const {
        return sessions_.size();
    }
    auto metrics() const {
        return scheduler_.metrics();
    }
    std::string invite() const {
        return invite_;
    }
    static void check_snapshot(Arena &arena);
    static void check_turns();
    // account, round, weapon slot, event kind. Only the owner thread calls this.
    std::function<void(std::uint64_t,unsigned,int,int)> onReward;
    void pump();
    void run(std::stop_token stop);
    void suggest_objectives(PilotAdvice advice) {
        game_.suggest_objectives(advice);
    }
    const Game &world() const {
        return game_;
    }

  private:
    enum class Mode { roam, domination, assault };
    BasinHost(std::string_view address, std::uint16_t port, bool dedicated, HarborTime time,
              ConnectionObserver observe, Mode mode, DominationMatch::Map startMap = {},
              bool featured = false);
    friend void check_assault_network();
    void reset_assault_room();
    birch::net::AdmitOutcome admit(std::uint64_t token, std::string name);
    void input(birch::net::SessionId id, std::uint32_t sequence, std::span<const std::byte> bytes);
    birch::net::GameSnapshotWire snapshot(birch::net::SessionId id);
    void step_game();
    friend void check_domination(bool capacityOnly);
    friend void check_eden();
    friend void check_transports();
    friend void check_fissure();
    friend void check_heavenfall();
    friend void check_uplink();
    friend struct DominationControlsCheck;
    birch::net::LobbySnapshot lobby_{};
    std::uint64_t seat_for(std::uint64_t actor) const;
    Arena arena_{Arena::Layout::basinHost};
    std::array<std::unique_ptr<Arena>, DominationMatch::mapCount> rotationArenas_;
    Game game_{arena_};
    birch::net::SessionScheduler scheduler_;
    birch::net::SessionLoopbackServer server_;
    struct Pilot {
        std::uint64_t account{};
        std::string name;
    };
    struct Ticket {
        Pilot pilot;
        birch::GrowthTick expiry;
    };
    struct Session {
        birch::net::SessionId id;
        Pilot pilot;
        int seat{};
        std::uint64_t generation{};
        std::uint32_t receivedSequence{}, resolvedSequence{};
    };
    Session &controller(std::uint64_t actor);
    std::map<std::uint64_t, Ticket> pending_;
    std::map<std::uint64_t, Session> sessions_;
    std::string invite_;
    std::uint64_t nextActor_{1};
};

class BasinClient {
  public:
    explicit BasinClient(Arena &arena, std::string_view invite);
    Game view;
    unsigned publicBytes{}, privateBytes{}; // Last accepted snapshot, excluding transport framing.
    bool ready() const {
        return received_;
    }
    bool poll();
    void send(Input input, int deployment = -1);
    void set_arena(Arena &next);

  private:
    friend void check_domination(bool capacityOnly);
    friend void check_eden();
    friend void check_transports();
    friend void check_fissure();
    friend void check_heavenfall();
    friend void check_uplink();
    friend void BasinHost::check_snapshot(Arena &arena);
    friend void BasinHost::check_turns();
    explicit BasinClient(Arena &arena) : view(arena) {}
    birch::net::ActorInputWire prepare_input(Input input, int deployment);
    void apply(const birch::net::GameSnapshotWire &snapshot);
    birch::net::SessionLoopbackClient socket_;
    std::optional<birch::net::ControlGrant> grant_;
    birch::EntityHandle controlled_{};
    std::uint32_t sequence_{};
    std::string address_;
    std::uint16_t port_{};
    bool resuming_{};
    std::chrono::steady_clock::time_point retry_{};
    struct Look {
        std::uint32_t sequence;
        float yaw, pitch;
        bool freeLook;
        birch::EntityHandle controlled;
        void apply(Player &player) const;
    };
    std::deque<Look> pending_;
    bool received_{};
    std::chrono::steady_clock::time_point last_{std::chrono::steady_clock::now()};
};
#endif
} // namespace bittitan
