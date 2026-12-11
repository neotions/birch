#pragma once

#include "dungeon_world.hpp"
#include "../shared/dangerous/dangerous_encounters.hpp"

#include "birch/net_loopback.hpp"
#include "birch/net_session.hpp"
#include "birch/world_play.hpp"
#include "dungeon_rewards.hpp"
#include "../shared/identity/identity_provider.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace dangerous_cavern {

enum class CoopZone : std::uint8_t {
    birch_brook = 1,
    wrens_shelf = 2,
};

enum class CoopWeaponKind : std::uint8_t {
    cleaver = 1,    // Authoritative host-resolved melee swing (35.0 dmg)
    ember_wand = 2, // Authoritative host-resolved ember bolt (40.0 dmg)
    longbow = 3,    // Authoritative host-resolved arrow (25.0 dmg)
};

enum class CoopCommand : std::uint16_t {
    attack_guardian = 101,
    open_chest = 102,
    claim_chest_bonus = 103,
    opt_in_travel = 104,
};

// Client sends ONLY an attack intent (weapon choice), NEVER a damage number!
struct AttackIntentPayload {
    CoopWeaponKind weapon{CoopWeaponKind::cleaver};
    float yaw{}, pitch{};
};

struct ChestPayload {
    std::uint8_t room{};
};

struct TravelPayload {
    CoopZone destination{CoopZone::birch_brook};
};

// Supersedable per-actor movement & look intent sent on kMsgActorInput.
struct CavernMoveInputPayload {
    float forward{};
    float right{};
    float yaw{};
    float pitch{};
    bool menuOpen{};
    bool jumpHeld{};
};

namespace coop_wire {

inline void put_u16(std::vector<std::byte> &out, std::uint16_t v) {
    out.push_back(static_cast<std::byte>(v & 0xFFU));
    out.push_back(static_cast<std::byte>((v >> 8) & 0xFFU));
}
inline void put_u32(std::vector<std::byte> &out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::byte>((v >> (i * 8)) & 0xFFU));
}
inline void put_u64(std::vector<std::byte> &out, std::uint64_t v) {
    for (int i = 0; i < 8; ++i)
        out.push_back(static_cast<std::byte>((v >> (i * 8)) & 0xFFU));
}
inline void put_f32(std::vector<std::byte> &out, float v) { put_u32(out, std::bit_cast<std::uint32_t>(v)); }
inline void put_str(std::vector<std::byte> &out, std::string_view s) {
    const auto len = static_cast<std::uint16_t>(std::min<std::size_t>(s.size(), 32U));
    put_u16(out, len);
    for (std::size_t i = 0; i < len; ++i)
        out.push_back(static_cast<std::byte>(static_cast<unsigned char>(s[i])));
}
inline std::optional<std::uint16_t> get_u16(std::span<const std::byte> b, std::size_t &off) noexcept {
    if (off + 2 > b.size()) return std::nullopt;
    const auto v = static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(b[off]) |
                                              (std::to_integer<std::uint8_t>(b[off + 1]) << 8));
    off += 2;
    return v;
}
inline std::optional<std::uint32_t> get_u32(std::span<const std::byte> b, std::size_t &off) noexcept {
    if (off + 4 > b.size()) return std::nullopt;
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i)
        v |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(b[off + i])) << (i * 8);
    off += 4;
    return v;
}
inline std::optional<std::uint64_t> get_u64(std::span<const std::byte> b, std::size_t &off) noexcept {
    if (off + 8 > b.size()) return std::nullopt;
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i)
        v |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(b[off + i])) << (i * 8);
    off += 8;
    return v;
}
inline std::optional<float> get_f32(std::span<const std::byte> b, std::size_t &off) noexcept {
    const auto bits = get_u32(b, off);
    if (!bits) return std::nullopt;
    const float v = std::bit_cast<float>(*bits);
    return std::isfinite(v) ? std::optional{v} : std::nullopt;
}
inline std::optional<std::string> get_str(std::span<const std::byte> b, std::size_t &off) {
    const auto len = get_u16(b, off);
    if (!len || *len > 32U || off + *len > b.size()) return std::nullopt;
    std::string out(*len, '\0');
    for (std::size_t i = 0; i < *len; ++i)
        out[i] = static_cast<char>(std::to_integer<unsigned char>(b[off + i]));
    off += *len;
    return out;
}

} // namespace coop_wire

[[nodiscard]] inline std::vector<std::byte> encode_attack_intent(CoopWeaponKind w, float yaw, float pitch) {
    std::vector<std::byte> out{static_cast<std::byte>(w)};
    coop_wire::put_f32(out, yaw);
    coop_wire::put_f32(out, pitch);
    return out;
}
[[nodiscard]] inline std::optional<AttackIntentPayload> decode_attack_intent(std::span<const std::byte> bytes) {
    if (bytes.size() != 9) return std::nullopt;
    const auto raw = std::to_integer<std::uint8_t>(bytes[0]);
    std::size_t off = 1;
    const auto yaw = coop_wire::get_f32(bytes, off), pitch = coop_wire::get_f32(bytes, off);
    if (raw < 1 || raw > 3 || !yaw || !pitch || std::abs(*pitch) > 1.57F) return std::nullopt;
    return AttackIntentPayload{static_cast<CoopWeaponKind>(raw), *yaw, *pitch};
}

[[nodiscard]] inline std::vector<std::byte> encode_chest_payload(std::uint8_t room) {
    return {static_cast<std::byte>(room)};
}
[[nodiscard]] inline std::optional<ChestPayload> decode_chest_payload(std::span<const std::byte> bytes) {
    if (bytes.size() != 1) return std::nullopt;
    return ChestPayload{std::to_integer<std::uint8_t>(bytes[0])};
}

[[nodiscard]] inline std::vector<std::byte> encode_travel_payload(CoopZone dest) {
    return {static_cast<std::byte>(static_cast<std::uint8_t>(dest))};
}
[[nodiscard]] inline std::optional<TravelPayload> decode_travel_payload(std::span<const std::byte> bytes) {
    if (bytes.size() != 1) return std::nullopt;
    const auto raw = std::to_integer<std::uint8_t>(bytes[0]);
    if (raw != static_cast<std::uint8_t>(CoopZone::birch_brook) &&
        raw != static_cast<std::uint8_t>(CoopZone::wrens_shelf))
        return std::nullopt;
    return TravelPayload{static_cast<CoopZone>(raw)};
}

[[nodiscard]] inline std::vector<std::byte> encode_cavern_move_input(const CavernMoveInputPayload &m) {
    std::vector<std::byte> out;
    out.reserve(17);
    coop_wire::put_f32(out, std::clamp(m.forward, -1.F, 1.F));
    coop_wire::put_f32(out, std::clamp(m.right, -1.F, 1.F));
    coop_wire::put_f32(out, m.yaw);
    coop_wire::put_f32(out, std::clamp(m.pitch, -1.4F, 1.4F));
    out.push_back(static_cast<std::byte>((m.menuOpen ? 1U : 0U) | (m.jumpHeld ? 2U : 0U)));
    return out;
}

[[nodiscard]] inline std::optional<CavernMoveInputPayload> decode_cavern_move_input(std::span<const std::byte> b) {
    if (b.size() != 17) return std::nullopt;
    std::size_t off = 0;
    const auto fwd = coop_wire::get_f32(b, off);
    const auto rgt = coop_wire::get_f32(b, off);
    const auto yaw = coop_wire::get_f32(b, off);
    const auto pit = coop_wire::get_f32(b, off);
    const auto flags = std::to_integer<unsigned>(b[16]);
    if (!fwd || !rgt || !yaw || !pit || flags > 3U) return std::nullopt;
    return CavernMoveInputPayload{std::clamp(*fwd, -1.F, 1.F), std::clamp(*rgt, -1.F, 1.F), *yaw,
                                  std::clamp(*pit, -1.4F, 1.4F), (flags & 1U) != 0, (flags & 2U) != 0};
}

// Public actor pose replicated to all peers in the active zone (ZERO private bag/XP).
struct CavernPublicActor {
    std::uint64_t actorId{};
    std::string displayName{};
    birch::Vec3 position{};
    float yaw{};
    float pitch{};
    bool alive{true};
    bool menuOpen{false};
};

// Instance-public state (ZERO private bag/XP fields).
struct CavernPublicProjection {
    std::uint64_t snapshotRevision{};
    birch::net::VisitId visit{};
    CoopZone zone{CoopZone::birch_brook};
    birch::Vec3 zoneOrigin{};
    birch::Vec3 guardianPos{};
    float guardianHp{};
    float guardianMaxHp{60.F};
    bool guardianAlive{};
    birch::Vec3 chestPos{};
    bool roomClear{};
    bool chestOpened{};
    bool chestClaimed{};
    std::uint32_t partyKeys{};
    std::vector<CavernPublicActor> actors{};
};

// Strictly owner-only private state.
struct CavernPrivateProjection {
    std::uint64_t actorId{};
    float hp{};
    float maxHp{100.F};
    float xp{};
    std::uint32_t bagCapacity{};
    std::uint32_t bagCount{};
    std::uint32_t lastAckedInputSeq{};
};

[[nodiscard]] inline std::vector<std::byte> encode_cavern_public(const CavernPublicProjection &pub) {
    std::vector<std::byte> out;
    out.reserve(80 + pub.actors.size() * 48);
    out.push_back(static_cast<std::byte>(static_cast<std::uint8_t>(pub.zone)));
    coop_wire::put_f32(out, pub.zoneOrigin.x);
    coop_wire::put_f32(out, pub.zoneOrigin.y);
    coop_wire::put_f32(out, pub.zoneOrigin.z);
    coop_wire::put_f32(out, pub.guardianPos.x);
    coop_wire::put_f32(out, pub.guardianPos.y);
    coop_wire::put_f32(out, pub.guardianPos.z);
    coop_wire::put_f32(out, pub.guardianHp);
    coop_wire::put_f32(out, pub.guardianMaxHp);
    out.push_back(static_cast<std::byte>(pub.guardianAlive ? 1U : 0U));
    coop_wire::put_f32(out, pub.chestPos.x);
    coop_wire::put_f32(out, pub.chestPos.y);
    coop_wire::put_f32(out, pub.chestPos.z);
    out.push_back(static_cast<std::byte>(pub.roomClear ? 1U : 0U));
    out.push_back(static_cast<std::byte>(pub.chestOpened ? 1U : 0U));
    out.push_back(static_cast<std::byte>(pub.chestClaimed ? 1U : 0U));
    coop_wire::put_u32(out, pub.partyKeys);
    const auto actorCount = static_cast<std::uint16_t>(std::min<std::size_t>(pub.actors.size(), 16U));
    coop_wire::put_u16(out, actorCount);
    for (std::size_t i = 0; i < actorCount; ++i) {
        const auto &a = pub.actors[i];
        coop_wire::put_u64(out, a.actorId);
        coop_wire::put_str(out, a.displayName);
        coop_wire::put_f32(out, a.position.x);
        coop_wire::put_f32(out, a.position.y);
        coop_wire::put_f32(out, a.position.z);
        coop_wire::put_f32(out, a.yaw);
        coop_wire::put_f32(out, a.pitch);
        out.push_back(static_cast<std::byte>(a.alive ? 1U : 0U));
        out.push_back(static_cast<std::byte>(a.menuOpen ? 1U : 0U));
    }
    return out;
}

[[nodiscard]] inline std::optional<CavernPublicProjection> decode_cavern_public(std::span<const std::byte> b) {
    if (b.size() < 55) return std::nullopt;
    std::size_t off = 0;
    CavernPublicProjection out;
    out.zone = static_cast<CoopZone>(std::to_integer<std::uint8_t>(b[off++]));
    const auto ox = coop_wire::get_f32(b, off);
    const auto oy = coop_wire::get_f32(b, off);
    const auto oz = coop_wire::get_f32(b, off);
    const auto gx = coop_wire::get_f32(b, off);
    const auto gy = coop_wire::get_f32(b, off);
    const auto gz = coop_wire::get_f32(b, off);
    const auto ghp = coop_wire::get_f32(b, off);
    const auto gmax = coop_wire::get_f32(b, off);
    if (!ox || !oy || !oz || !gx || !gy || !gz || !ghp || !gmax || off >= b.size()) return std::nullopt;
    out.zoneOrigin = {*ox, *oy, *oz};
    out.guardianPos = {*gx, *gy, *gz};
    out.guardianHp = *ghp;
    out.guardianMaxHp = *gmax;
    out.guardianAlive = std::to_integer<std::uint8_t>(b[off++]) != 0;
    const auto cx = coop_wire::get_f32(b, off);
    const auto cy = coop_wire::get_f32(b, off);
    const auto cz = coop_wire::get_f32(b, off);
    if (!cx || !cy || !cz || off + 3 > b.size()) return std::nullopt;
    out.chestPos = {*cx, *cy, *cz};
    out.roomClear = std::to_integer<std::uint8_t>(b[off++]) != 0;
    out.chestOpened = std::to_integer<std::uint8_t>(b[off++]) != 0;
    out.chestClaimed = std::to_integer<std::uint8_t>(b[off++]) != 0;
    const auto keys = coop_wire::get_u32(b, off);
    const auto count = coop_wire::get_u16(b, off);
    if (!keys || !count || *count > 16U) return std::nullopt;
    out.partyKeys = *keys;
    out.actors.reserve(*count);
    for (std::uint16_t i = 0; i < *count; ++i) {
        const auto aid = coop_wire::get_u64(b, off);
        const auto name = coop_wire::get_str(b, off);
        const auto px = coop_wire::get_f32(b, off);
        const auto py = coop_wire::get_f32(b, off);
        const auto pz = coop_wire::get_f32(b, off);
        const auto yaw = coop_wire::get_f32(b, off);
        const auto pit = coop_wire::get_f32(b, off);
        if (!aid || !name || !px || !py || !pz || !yaw || !pit || off + 2 > b.size()) return std::nullopt;
        const bool alive = std::to_integer<std::uint8_t>(b[off++]) != 0;
        const bool menuOpen = std::to_integer<std::uint8_t>(b[off++]) != 0;
        out.actors.push_back({*aid, *name, {*px, *py, *pz}, *yaw, *pit, alive, menuOpen});
    }
    return off == b.size() ? std::optional{std::move(out)} : std::nullopt;
}

[[nodiscard]] inline std::vector<std::byte> encode_cavern_private(const CavernPrivateProjection &priv) {
    std::vector<std::byte> out;
    out.reserve(32);
    coop_wire::put_u64(out, priv.actorId);
    coop_wire::put_f32(out, priv.hp);
    coop_wire::put_f32(out, priv.maxHp);
    coop_wire::put_f32(out, priv.xp);
    coop_wire::put_u32(out, priv.bagCapacity);
    coop_wire::put_u32(out, priv.bagCount);
    coop_wire::put_u32(out, priv.lastAckedInputSeq);
    return out;
}

[[nodiscard]] inline std::optional<CavernPrivateProjection> decode_cavern_private(std::span<const std::byte> b) {
    if (b.size() != 32) return std::nullopt;
    std::size_t off = 0;
    const auto aid = coop_wire::get_u64(b, off);
    const auto hp = coop_wire::get_f32(b, off);
    const auto maxHp = coop_wire::get_f32(b, off);
    const auto xp = coop_wire::get_f32(b, off);
    const auto cap = coop_wire::get_u32(b, off);
    const auto cnt = coop_wire::get_u32(b, off);
    const auto seq = coop_wire::get_u32(b, off);
    if (!aid || !hp || !maxHp || !xp || !cap || !cnt || !seq || off != b.size()) return std::nullopt;
    return CavernPrivateProjection{*aid, *hp, *maxHp, *xp, *cap, *cnt, *seq};
}

// Authoritative Dangerous Cavern 0.2.0 co-op session backed by REAL birch::WorldPlay
// instances (Birch Brook & Wren's Shelf), authoritative actor movement, REAL
// WorldPlay::apply_entity_hit + on_hit_confirmed overkill-clamped XP, and REAL DungeonRewards.
class CavernCoopSession {
  public:
    using PartySpawns = std::array<birch::Vec3, 2>;
    static constexpr auto guardianFeet = dungeon::at(54,91,101);
    static constexpr auto chestFeet = dungeon::rooms.front().chest;
    static constexpr birch::GrowthTick kInputTimeoutTicks = 60; // 0.5s at 120 Hz -> neutralize held input.

    CavernCoopSession(birch::WorldPlay &birchBrookWorld, birch::WorldPlay *wrensShelfWorld,
                      std::uint64_t rewardSeed, float guardianMaxHp = 60.F,
                      birch::net::SchedulerConfig cfg = {}, std::optional<PartySpawns> brookSpawns = {})
        : scheduler_(birch::net::VisitId{static_cast<std::uint64_t>(CoopZone::birch_brook), 1}, cfg),
          birchBrook_(birchBrookWorld),
          wrensShelf_(wrensShelfWorld),
          rewards_(rewardSeed),
          guardianMaxHp_(guardianMaxHp), brookSpawns_(brookSpawns) {
        if (wrensShelf_)
            attach_wrens_shelf(*wrensShelf_);
        register_rules();
    }

    void bind_wrens_shelf(birch::WorldPlay *world) {
        wrensShelf_ = world;
        if (wrensShelf_)
            attach_wrens_shelf(*wrensShelf_);
    }

    [[nodiscard]] birch::net::SessionScheduler &scheduler() noexcept { return scheduler_; }
    [[nodiscard]] CoopZone zone() const noexcept { return zone_; }

    [[nodiscard]] birch::net::GuestInvite issue_party_invite(std::uint32_t maxUses = 2,
                                                             birch::GrowthTick ttl = 7200) {
        return scheduler_.issue_invite(maxUses, ttl);
    }

    [[nodiscard]] birch::net::AdmitOutcome join_party(std::uint64_t inviteToken, const std::string &displayName,
                                                      std::size_t bagCapacity = 4) {
        const std::uint64_t actorId = nextActorId_++;
        const auto adm = scheduler_.admit_guest(inviteToken, displayName, actorId);
        if (adm.status == birch::net::AdmitStatus::admitted && adm.grant) {
            ActorState st;
            st.actorId = actorId;
            st.session = adm.grant->session;
            st.displayName = displayName;
            st.bagCapacity = bagCapacity;
            const float xOff = (actorId == 1) ? -2.2F : 2.2F;
            st.brookPos = brookSpawns_ ? (*brookSpawns_)[(actorId - 1U) % 2U]
                                       : birchBrook_.position() + birch::Vec3{xOff, 0.F, 1.5F};
            st.wrensPos = shelf_spawn(actorId);
            const auto facing = brookSpawns_ ? (*brookSpawns_)[actorId % 2U] - st.brookPos
                                              : birch::Vec3{-xOff, 0.F, 0.F};
            const auto aim = zone_ == CoopZone::birch_brook ? facing : guardianFeet - st.wrensPos;
            st.yaw = std::atan2(aim.x, -aim.z);
            st.lastInputTick = scheduler_.simulation_tick();
            if (birchBrook_.ready())
                st.brookHandle = birchBrook_.spawn_mortal_entity(st.brookPos, {0.F, 100.F, 100.F});
            if (wrensShelf_ && wrensShelf_->ready()) {
                st.wrensHandle = wrensShelf_->spawn_mortal_entity(st.wrensPos, {0.F, 100.F, 100.F});
                if (st.wrensHandle)
                    wrensHandleToActor_[*st.wrensHandle] = actorId;
            }
            actors_.emplace(actorId, std::move(st));
        }
        return adm;
    }

    // Apply coalesced supersedable movement/look input for a server-bound session.
    void apply_actor_input(birch::net::SessionId session, std::uint32_t sequence,
                           std::span<const std::byte> payload) {
        const auto aid = scheduler_.session_actor(session);
        if (!aid) return;
        const auto it = actors_.find(*aid);
        if (it == actors_.end()) return;
        const auto parsed = decode_cavern_move_input(payload);
        if (!parsed) return;
        auto &a = it->second;
        a.lastAckedInputSeq = sequence;
        a.lastInputTick = scheduler_.simulation_tick();
        a.menuOpen = parsed->menuOpen;
        a.yaw = parsed->yaw;
        a.pitch = parsed->pitch;
        a.jumpPressed |= parsed->jumpHeld && !a.jumpHeld;
        a.jumpHeld = parsed->jumpHeld;
        // Neutralize movement immediately when menu is open or actor is dead.
        if (a.menuOpen || a.hp <= 0.F) {
            a.inputForward = 0.F;
            a.inputRight = 0.F;
        } else {
            a.inputForward = parsed->forward;
            a.inputRight = parsed->right;
        }
    }

    void step_worlds() {
        const bool inBrook = zone_ == CoopZone::birch_brook;
        std::array<birch::Vec3,birch::ChunkStreamer::maxAdditionalObservers> observers;
        std::size_t count = 0;
        for (const auto &[_,a] : actors_) {
            if (scheduler_.session_lifecycle(a.session) == birch::net::SessionLifecycle::connected && count < observers.size())
                observers[count++] = inBrook ? a.brookPos : a.wrensPos;
        }
        auto positions = std::span{observers}.first(count);
        birchBrook_.stream_actor_positions(inBrook ? positions : positions.first(0));
        birchBrook_.pump();
        if (wrensShelf_) {
            wrensShelf_->stream_actor_positions(inBrook ? positions.first(0) : positions);
            wrensShelf_->pump();
        }
        const auto nowTick = scheduler_.simulation_tick();
        for (auto &[_, a] : actors_) {
            const auto lc = scheduler_.session_lifecycle(a.session);
            const bool active = lc && *lc == birch::net::SessionLifecycle::connected && a.hp > 0.F && !a.menuOpen;
            if (!active || (nowTick > a.lastInputTick + kInputTimeoutTicks)) {
                a.inputForward = 0.F;
                a.inputRight = 0.F;
                a.jumpPressed = false;
                a.jumpHeld = false;
            }
            const float sinY = std::sin(a.yaw);
            const float cosY = std::cos(a.yaw);
            // Match Birch's camera forward = {sin(yaw), 0, -cos(yaw)}, right = {cos(yaw), 0, sin(yaw)}.
            float dx = sinY * a.inputForward + cosY * a.inputRight;
            float dz = -cosY * a.inputForward + sinY * a.inputRight;
            const bool brook = zone_ == CoopZone::birch_brook;
            auto *world = brook ? &birchBrook_ : wrensShelf_;
            const auto handle = brook ? a.brookHandle : a.wrensHandle;
            if (world && handle) {
                if (auto feet = world->step_actor_motor(*handle, {{dx, 0.F, dz}, a.jumpPressed}))
                    (brook ? a.brookPos : a.wrensPos) = *feet;
            }
            a.jumpPressed = false;
        }
        if (birchBrook_.ready())
            birchBrook_.tick({});
        if (wrensShelf_ && wrensShelf_->ready())
            wrensShelf_->tick({});
    }

    [[nodiscard]] std::vector<birch::net::GameCommandReceipt> step_tick() {
        return scheduler_.step_host_tick([this](birch::GrowthTick) { step_worlds(); });
    }

    [[nodiscard]] CavernPublicProjection project_public() const {
        const auto *ch = rewards_.chest(0);
        const float hp = guardian_hp();
        const birch::Vec3 wrensOrigin = wrensShelf_ ? wrensShelf_->position() : birchBrook_.position();
        const birch::Vec3 activeOrigin = (zone_ == CoopZone::birch_brook) ? birchBrook_.position() : wrensOrigin;
        CavernPublicProjection out{
            scheduler_.snapshot_revision(),
            scheduler_.visit(),
            zone_,
            activeOrigin,
            guardianFeet,
            hp,
            guardianMaxHp_,
            hp > 0.F,
            chestFeet,
            ch && ch->clear,
            ch && ch->opened,
            ch && ch->claimed,
            static_cast<std::uint32_t>(rewards_.key_count()),
            {},
        };
        for (const auto &[aid, a] : actors_) {
            const auto lc = scheduler_.session_lifecycle(a.session);
            if (!lc || *lc == birch::net::SessionLifecycle::detached)
                continue;
            const birch::Vec3 pos = (zone_ == CoopZone::birch_brook) ? a.brookPos : a.wrensPos;
            out.actors.push_back({aid, a.displayName, pos, a.yaw, a.pitch, a.hp > 0.F, a.menuOpen});
        }
        return out;
    }

    [[nodiscard]] std::optional<CavernPrivateProjection> project_private(birch::net::SessionId session) const {
        const auto aid = scheduler_.session_actor(session);
        if (!aid) return std::nullopt;
        const auto it = actors_.find(*aid);
        if (it == actors_.end()) return std::nullopt;
        const auto &a = it->second;
        return CavernPrivateProjection{a.actorId, a.hp, 100.F, a.xp,
                                       static_cast<std::uint32_t>(a.bagCapacity),
                                       static_cast<std::uint32_t>(a.bagItems.size()),
                                       a.lastAckedInputSeq};
    }

    [[nodiscard]] birch::net::GameSnapshotWire build_wire_snapshot(birch::net::SessionId session) const {
        const auto pub = project_public();
        const auto priv = project_private(session);
        return {
            scheduler_.snapshot_revision(),
            scheduler_.session_visit(session).value_or(scheduler_.visit()),
            encode_cavern_public(pub),
            priv ? encode_cavern_private(*priv) : std::vector<std::byte>{},
        };
    }

  private:
    struct ActorState {
        std::uint64_t actorId{};
        birch::net::SessionId session{};
        std::string displayName{};
        std::optional<birch::EntityHandle> brookHandle{};
        std::optional<birch::EntityHandle> wrensHandle{};
        birch::Vec3 brookPos{};
        birch::Vec3 wrensPos{};
        float yaw{-1.57079633F};
        float pitch{0.F};
        float inputForward{0.F};
        float inputRight{0.F};
        bool menuOpen{false};
        bool jumpHeld{}, jumpPressed{};
        std::uint32_t lastAckedInputSeq{0};
        birch::GrowthTick lastInputTick{0};
        float hp{100.F};
        float xp{0.F};
        std::size_t bagCapacity{4};
        std::vector<std::string> bagItems{};
        std::optional<CoopZone> travelVote{};
    };

    static birch::Vec3 shelf_spawn(std::uint64_t id) noexcept {
        return dungeon::spawn + birch::Vec3{0,0,(id % 2U) ? -.65F : .65F};
    }

    static float authoritative_weapon_damage(CoopWeaponKind w) noexcept {
        switch (w) {
        case CoopWeaponKind::cleaver: return 35.F;
        case CoopWeaponKind::ember_wand: return 40.F;
        case CoopWeaponKind::longbow: return 25.F;
        }
        return 0.F;
    }

    [[nodiscard]] float guardian_hp() const noexcept {
        if (!wrensShelf_ || !guardianHandle_)
            return guardianMaxHp_;
        return wrensShelf_->entity_health(*guardianHandle_).value_or(0.F);
    }

    void attach_wrens_shelf(birch::WorldPlay &wrens) {
        if (wrensAttached_ == &wrens)
            return;
        wrensAttached_ = &wrens;
        if (wrens.ready()) {
            guardianHandle_ = wrens.spawn_mortal_entity(
                guardianFeet, {0.F, guardianMaxHp_, guardianMaxHp_});
            for (auto &[aid, a] : actors_) {
                if (!a.wrensHandle) {
                    a.wrensPos = shelf_spawn(aid);
                    a.wrensHandle = wrens.spawn_mortal_entity(a.wrensPos, {0.F, 100.F, 100.F});
                    if (a.wrensHandle)
                        wrensHandleToActor_[*a.wrensHandle] = aid;
                }
            }
        }
        wrens.on_hit_confirmed([this](const birch::EntityRegistry &, const birch::EntityHitConfirmed &hit,
                                      birch::GameplayRules::Commands &) {
            if (!guardianHandle_ || hit.target != *guardianHandle_ || hit.appliedDelta >= 0.F)
                return;
            const auto found = wrensHandleToActor_.find(hit.actor);
            if (found == wrensHandleToActor_.end())
                return;
            actors_.at(found->second).xp += std::abs(hit.appliedDelta);
            if (guardian_hp() <= 0.F)
                (void)rewards_.clear(0);
        });
    }

    bool aimed_hit(const ActorState &a, const AttackIntentPayload &p) const {
        const auto *entity = wrensShelf_->entities().get(*guardianHandle_);
        if (!entity) return false;
        const auto eye = a.wrensPos + birch::kWorldEyeOffset;
        const birch::Vec3 dir{std::sin(p.yaw)*std::cos(p.pitch), std::sin(p.pitch), -std::cos(p.yaw)*std::cos(p.pitch)};
        const auto box = birch_demo::shade_hit_box(*guardianHandle_, entity->position);
        const float reach = p.weapon == CoopWeaponKind::cleaver ? 2.4F : 18.F;
        const auto hit = birch::cast_point(eye, eye + dir*reach, birch::HitTime::snapshot,
            wrensShelf_->terrain().solid_ray(eye, dir, reach), std::span{&box, 1U});
        return hit.entity == guardianHandle_;
    }

    bool within_chest_reach(const ActorState &a, std::uint8_t room) const {
        if (!wrensShelf_ || room != 0) return false;
        const auto eye = a.wrensPos + birch::kWorldEyeOffset;
        const auto delta = chestFeet + birch::Vec3{0,.42F,0} - eye;
        const float dist = length(delta);
        if (dist <= 0.F || dist > 3.F) return false;
        const auto ray = wrensShelf_->terrain().solid_ray(eye, delta / dist, dist);
        return ray.status == birch::QueryStatus::complete && !ray.hit;
    }

    void register_rules() {
        using namespace birch::net;

        scheduler_.register_command<AttackIntentPayload>(
            static_cast<std::uint16_t>(CoopCommand::attack_guardian), ProjectionAudience::public_world,
            decode_attack_intent,
            [this](const GameCommandContext &ctx, const AttackIntentPayload &p) -> GameCommandOutcome {
                auto it = actors_.find(ctx.actorId);
                if (it == actors_.end() || it->second.hp <= 0.F)
                    return {CommandStatus::rejected_actor_ineligible, 0, "actor_ineligible",
                            ProjectionAudience::omitted};
                if (zone_ != CoopZone::wrens_shelf || !wrensShelf_ || !wrensShelf_->ready() ||
                    !guardianHandle_ || !it->second.wrensHandle || guardian_hp() <= 0.F)
                    return {CommandStatus::rejected_target_missing, 0, "no_live_guardian",
                            ProjectionAudience::omitted};
                if (!aimed_hit(it->second, p))
                    return {CommandStatus::rejected_out_of_range, 0, "miss", ProjectionAudience::owner_private};
                const float dmg = authoritative_weapon_damage(p.weapon);
                if (!wrensShelf_->apply_entity_hit(*it->second.wrensHandle, *guardianHandle_,
                                                   birch::Attribute::health, -dmg))
                    return {CommandStatus::rejected_target_missing, 0, "hit_rejected", ProjectionAudience::omitted};
                return {CommandStatus::committed, 1, "hit_applied", ProjectionAudience::public_world};
            });

        scheduler_.register_command<ChestPayload>(
            static_cast<std::uint16_t>(CoopCommand::open_chest), ProjectionAudience::public_world,
            decode_chest_payload,
            [this](const GameCommandContext &ctx, const ChestPayload &p) -> GameCommandOutcome {
                auto it = actors_.find(ctx.actorId);
                if (it == actors_.end() || it->second.hp <= 0.F || zone_ != CoopZone::wrens_shelf)
                    return {CommandStatus::rejected_actor_ineligible, p.room, "ineligible",
                            ProjectionAudience::omitted};
                if (!within_chest_reach(it->second, p.room))
                    return {CommandStatus::rejected_out_of_range, p.room, "step_closer", ProjectionAudience::owner_private};
                if (!rewards_.open(p.room))
                    return {CommandStatus::rejected_already_owned, p.room, "chest_not_openable",
                            ProjectionAudience::omitted};
                return {CommandStatus::committed, p.room, "chest_opened_key_granted",
                        ProjectionAudience::public_world};
            });

        scheduler_.register_command<ChestPayload>(
            static_cast<std::uint16_t>(CoopCommand::claim_chest_bonus), ProjectionAudience::owner_private,
            decode_chest_payload,
            [this](const GameCommandContext &ctx, const ChestPayload &p) -> GameCommandOutcome {
                auto it = actors_.find(ctx.actorId);
                if (it == actors_.end() || it->second.hp <= 0.F || zone_ != CoopZone::wrens_shelf)
                    return {CommandStatus::rejected_actor_ineligible, p.room, "ineligible",
                            ProjectionAudience::omitted};
                if (!within_chest_reach(it->second, p.room))
                    return {CommandStatus::rejected_out_of_range, p.room, "step_closer", ProjectionAudience::owner_private};
                const auto *ch = rewards_.chest(p.room);
                if (!ch || !ch->opened || !ch->weapon)
                    return {CommandStatus::rejected_target_missing, p.room, "no_bonus_available",
                            ProjectionAudience::omitted};
                if (ch->claimed)
                    return {CommandStatus::rejected_already_owned, p.room, "already_claimed",
                            ProjectionAudience::omitted};
                std::string grantedId;
                const bool claimed = rewards_.claim(p.room, [&](DungeonWeapon w) {
                    if (it->second.bagItems.size() >= it->second.bagCapacity)
                        return false;
                    grantedId = std::string(dungeonWeaponIds[static_cast<std::size_t>(w)]);
                    it->second.bagItems.push_back(grantedId);
                    return true;
                });
                if (!claimed)
                    return {CommandStatus::rejected_actor_ineligible, p.room, "bag_full",
                            ProjectionAudience::omitted};
                return {CommandStatus::committed, p.room, grantedId, ProjectionAudience::owner_private};
            });

        scheduler_.register_command<TravelPayload>(
            static_cast<std::uint16_t>(CoopCommand::opt_in_travel), ProjectionAudience::public_world,
            decode_travel_payload,
            [this](const GameCommandContext &ctx, const TravelPayload &p) -> GameCommandOutcome {
                auto it = actors_.find(ctx.actorId);
                if (it == actors_.end() || it->second.hp <= 0.F)
                    return {CommandStatus::rejected_actor_ineligible, 0, "ineligible",
                            ProjectionAudience::omitted};
                if (p.destination == zone_)
                    return {CommandStatus::rejected_invalid_payload, 0, "already_in_zone",
                            ProjectionAudience::omitted};
                it->second.travelVote = p.destination;

                std::size_t connected = 0, voted = 0;
                for (const auto &[_, a] : actors_) {
                    const auto lc = scheduler_.session_lifecycle(a.session);
                    if (lc && *lc == SessionLifecycle::connected) {
                        ++connected;
                        if (a.travelVote == p.destination)
                            ++voted;
                    }
                }
                if (connected == 0 || voted < connected)
                    return {CommandStatus::committed, static_cast<std::uint64_t>(p.destination),
                            "travel_vote_recorded", ProjectionAudience::public_world};

                for (auto &[_, a] : actors_) {
                    a.travelVote.reset();
                    a.jumpHeld = a.jumpPressed = false;
                    a.inputForward = 0.F;
                    a.inputRight = 0.F;
                }

                const bool destReady = p.destination == CoopZone::birch_brook
                                           ? birchBrook_.ready()
                                           : (wrensShelf_ != nullptr && wrensShelf_->ready());
                if (!destReady)
                    return {CommandStatus::rejected_world_not_ready, static_cast<std::uint64_t>(p.destination),
                            "destination_not_ready", ProjectionAudience::omitted};

                zone_ = p.destination;
                if (zone_ == CoopZone::wrens_shelf)
                    for (auto &[_, a] : actors_) {
                        const auto aim = guardianFeet - a.wrensPos;
                        a.yaw = std::atan2(aim.x, -aim.z);
                        a.pitch = 0.F;
                    }
                const VisitId nextVisit{static_cast<std::uint64_t>(zone_), scheduler_.visit().incarnation + 1};
                scheduler_.set_visit(nextVisit);
                for (const auto &[_, a] : actors_) {
                    const auto lc = scheduler_.session_lifecycle(a.session);
                    if (lc && *lc != SessionLifecycle::detached)
                        (void)scheduler_.set_session_visit(a.session, nextVisit);
                }
                return {CommandStatus::committed, static_cast<std::uint64_t>(zone_), "party_traveled",
                        ProjectionAudience::public_world};
            });
    }

    birch::net::SessionScheduler scheduler_;
    birch::WorldPlay &birchBrook_;
    birch::WorldPlay *wrensShelf_{nullptr};
    const birch::WorldPlay *wrensAttached_{nullptr};
    std::optional<birch::EntityHandle> guardianHandle_{};
    DungeonRewards rewards_;
    CoopZone zone_{CoopZone::birch_brook};
    float guardianMaxHp_{60.F};
    std::optional<PartySpawns> brookSpawns_;
    std::uint64_t nextActorId_{1};
    std::map<std::uint64_t, ActorState> actors_{};
    std::map<birch::EntityHandle, std::uint64_t> wrensHandleToActor_{};
};

} // namespace dangerous_cavern
