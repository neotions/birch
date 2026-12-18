#include "birch/net_lobby.hpp"
#include "net_lobby_protocol.hpp"

#include <algorithm>
#include <map>
#include <random>
#include <utility>

namespace birch::net {

bool LobbySnapshot::accepts_member() const noexcept {
    return room && (!start || joinInProgress) && members.size() < capacity;
}
LobbyError LobbySnapshot::begin(GrowthTick tick) {
    if (start)
        return LobbyError::already_started;
    if (!tick || !can_start())
        return LobbyError::not_ready;
    start = LobbyStart{room, tick, members};
    return LobbyError::none;
}

bool LobbySnapshot::can_start() const noexcept {
    return phase() == LobbyPhase::waiting && members.size() >= minPlayers &&
           std::ranges::all_of(members, [](const auto &m) { return m.connected && m.ready; });
}

#if defined(_WIN32) || defined(__linux__)
namespace {
using namespace lobby_detail;

VisitId new_room() {
    // The public room incarnation is independent of all admission secrets.
    std::random_device source;
    return {roomInstance, std::uniform_int_distribution<std::uint64_t>{1}(source)};
}
} // namespace

struct LobbyHost::Impl {
    struct Seat {
        LobbyMember member;
        std::uint64_t generation;
    };

    LobbyConfig config;
    std::string address;
    SessionScheduler scheduler;
    std::map<SessionId, Seat> seats;
    std::uint64_t nextMember{1};
    std::optional<std::uint64_t> requestedRevision;
    LobbySnapshot view;
    SessionLoopbackServer server;

    Impl(LobbyConfig settings, std::string_view bind)
        : config(settings), address(bind),
          scheduler(new_room(), {.maxSessions = config.capacity,
                                 .defaultGraceTicks = config.reconnectGraceTicks}),
          server(
              scheduler, [this](auto token, const auto &name) { return admit(token, name); },
              [this](SessionId) {
                  // The transport also builds a baseline immediately on join/resume,
                  // before processing the rest of this tick's incoming commands.
                  if (view.revision != scheduler.snapshot_revision())
                      refresh();
                  return encode(view);
              }) {
        view.room = scheduler.visit();
        view.minPlayers = config.minPlayers;
        view.capacity = config.capacity;
        view.joinInProgress=config.joinInProgress;
        view.revision = scheduler.snapshot_revision();
        scheduler.register_command<Action>(
            commandType, ProjectionAudience::public_world, decode_action,
            [this](const GameCommandContext &ctx, Action action) -> GameCommandOutcome {
                const auto it = seats.find(ctx.session);
                if (it == seats.end() || it->second.generation != ctx.controlGeneration)
                    return {CommandStatus::rejected_actor_ineligible};
                if (action == Action::leave) {
                    scheduler.detach_permanent(ctx.session);
                } else {
                    if (view.start)
                        return {CommandStatus::rejected_world_not_ready};
                    it->second.member.ready = action == Action::ready;
                }
                return {CommandStatus::committed};
            });
    }

    AdmitOutcome admit(std::uint64_t token, const std::string &name) {
        if ((view.start && !view.joinInProgress) || !valid_name(name))
            return {};
        auto outcome = scheduler.admit_guest(token, name, nextMember);
        if (outcome.grant) {
            const auto &grant = *outcome.grant;
            seats.emplace(grant.session,
                          Seat{{nextMember++, name, true, false}, grant.controlGeneration});
        }
        return outcome;
    }

    void refresh() {
        for (auto it = seats.begin(); it != seats.end();) {
            const auto id = it->first;
            const auto life = scheduler.session_lifecycle(id);
            if (!life || *life == SessionLifecycle::detached) {
                it = seats.erase(it);
                continue;
            }
            auto &seat = it->second;
            const auto generation = scheduler.session_control_generation(id).value();
            const bool connected = *life == SessionLifecycle::connected;
            // A replacement controller can resume in the very tick the old
            // socket closes. A prior generation's ready vote never transfers.
            if (seat.generation != generation || seat.member.connected != connected) {
                seat.member.connected = connected;
                seat.member.ready = false;
                seat.generation = generation;
                // A disconnect alone does not advance the scheduler revision.
                scheduler.mark_snapshot_dirty();
            }
            ++it;
        }
        if (view.revision == scheduler.snapshot_revision())
            return;
        view.revision = scheduler.snapshot_revision();
        view.members.clear();
        for (const auto &entry : seats)
            view.members.push_back(entry.second.member);
    }

    LobbyError step() {
        refresh();
        const auto requested = std::exchange(requestedRevision, std::nullopt);
        if (!requested)
            return LobbyError::none;
        if (*requested != view.revision || !view.can_start())
            return LobbyError::not_ready;
        const auto result = view.begin(scheduler.host_tick());
        if (result != LobbyError::none)
            return result;
        if (!view.joinInProgress)
            scheduler.revoke_all_invites();
        scheduler.mark_snapshot_dirty();
        view.revision = scheduler.snapshot_revision();
        return LobbyError::none;
    }
};

LobbyHost::LobbyHost() = default;
LobbyHost::~LobbyHost() = default;

LobbyError LobbyHost::create(LobbyConfig config, std::string_view address, std::uint16_t port) {
    if (impl_)
        return LobbyError::invalid_state;
    if (!valid_limits(config.minPlayers, config.capacity) || !valid_ipv4_endpoint(address) ||
        !config.inviteLifetimeTicks)
        return LobbyError::invalid_config;
    auto room = std::make_unique<Impl>(config, address);
    if (!room->server.listen(port, address))
        return LobbyError::connection;
    impl_ = std::move(room);
    return LobbyError::none;
}

LobbyInvite LobbyHost::issue_invite(std::uint32_t maxUses) {
    if (!impl_ || (impl_->view.start && !impl_->view.joinInProgress))
        return {};
    auto &room = *impl_;
    if (room.scheduler.outstanding_invites() >= kMaxLobbyInvites)
        return {};
    if (!maxUses)
        maxUses = static_cast<std::uint32_t>(room.config.capacity);
    const auto inv = room.scheduler.issue_invite(maxUses, room.config.inviteLifetimeTicks);
    return {room.address, room.server.port(), inv.token};
}

LobbyError LobbyHost::start() {
    if (!impl_)
        return LobbyError::invalid_state;
    if (impl_->view.start)
        return LobbyError::already_started;
    if (impl_->requestedRevision)
        return LobbyError::busy;
    if (!impl_->view.can_start())
        return LobbyError::not_ready;
    impl_->requestedRevision = impl_->view.revision;
    return LobbyError::none;
}

LobbyError LobbyHost::pump() {
    if (!impl_)
        return LobbyError::invalid_state;
    LobbyError result{};
    // Also send a periodic baseline so an otherwise idle client can tell a
    // quiet lobby from a stalled host.
    const bool heartbeat = impl_->scheduler.host_tick() % 120 == 0;
    impl_->server.pump_and_step([&](GrowthTick) { result = impl_->step(); }, true, heartbeat);
    return result;
}

const LobbySnapshot &LobbyHost::snapshot() const noexcept {
    static const LobbySnapshot closed;
    return impl_ ? impl_->view : closed;
}

void LobbyHost::close() noexcept {
    impl_.reset();
}
#endif

} // namespace birch::net
