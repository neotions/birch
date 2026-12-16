#pragma once

#include "birch/entities.hpp"
#include "loot_types.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <random>
#include <string>

namespace dangerous_cavern {
inline constexpr std::uint8_t noFish = 3;
enum class Skill : unsigned { fishing, cutting, cooking };
struct SkillProgress {
    // Three 12-bit XP counters, three catch records (cm) and four flags.
    std::uint64_t bits{};
    static constexpr std::array thresholds{0U,50U,125U,225U,375U,575U,850U,1200U,1650U,2200U};
    static constexpr std::uint64_t floatKit=1ULL<<60, arrived=1ULL<<61;
    unsigned xp(Skill s) const { return (bits >> (12*unsigned(s))) & 4095U; }
    unsigned level(Skill s) const {
        return static_cast<unsigned>(std::upper_bound(thresholds.begin(),thresholds.end(),xp(s))-thresholds.begin());
    }
    bool valid() const {
        return !(bits>>62) && xp(Skill::fishing)<=2200 && xp(Skill::cutting)<=2200 && xp(Skill::cooking)<=2200;
    }
    void grant(Skill s,unsigned amount) {
        bits+=std::uint64_t{std::min(amount,2200U-xp(s))}<<(12*unsigned(s));
    }
    unsigned record(unsigned species) const {return (bits>>(36+8*species))&255U;}
    void land(unsigned species,unsigned cm) {
        if(cm>record(species)) bits+=std::uint64_t{cm-record(species)}<<(36+8*species);
    }
    friend bool operator==(const SkillProgress &,const SkillProgress &)=default;
};
enum class Work : std::uint8_t { idle, rod, casting, drift, bite, fight, cutting, split, pan };
struct Workshop {
    Work mode{};
    std::uint8_t site{}, species{}, panFish{noFish};
    bool held{}, turned{}, cool{};
    std::uint32_t age{}, serial{}, basket{}, smoker{}, lockout{};
    float tension{}, progress{}, heat{}, x{}, y{}, z{};
    void stop() {
        mode=Work::idle; age=0; held=turned=cool=false; tension=progress=heat=0;
        panFish = noFish;
    }
};
// Only this subset crosses the durable save boundary. The three weapon
// bits are independent of the portal and of the current class.
struct Rewards {
    static constexpr float supperDamage = 1.15F;
    std::uint32_t coins{};
    std::uint8_t unlocks{};
    std::uint64_t feastUntil{}; // UTC seconds, set by the authority
    static constexpr std::uint8_t blade = 1, bow = 2, ice = 4, discount = 8, strangeMatter = 16;
    static constexpr std::uint8_t touchedRail = 32, turnedRail = 64, crossedUpfall = 128;
    // A position holds a canonical catalog slot. Zero is the legacy, identity layout.
    std::uint64_t layout{};
    SkillProgress skills{};
    std::uint64_t returnUntil{}, matterUntil{}; // Independent travel cooldowns, UTC seconds.
    [[nodiscard]] unsigned binding(unsigned position) const {
        return !layout || position>=10 ? position : unsigned((layout>>(4*position))&15U);
    }
    bool assign(unsigned item, unsigned position) {
        if (item>=10 || position>=10) return false;
        const auto other=binding(position);
        std::uint64_t next{};
        for (unsigned i=0;i<10;++i)
            next|=std::uint64_t{i==position ? item : binding(i)==item ? other : binding(i)}<<(4*i);
        layout=next==0x9876543210ULL ? 0 : next;
        return true;
    }
    [[nodiscard]] bool valid() const {
        unsigned seen=0;
        for (unsigned i=0;i<10;++i) seen|=1U<<binding(i);
        if (seen!=1023U || layout>>40) return false;
        constexpr auto latest = 253402300799ULL;
        const bool story = !(unlocks & turnedRail) || ((unlocks & touchedRail) && (unlocks & strangeMatter));
        const bool crossing = !(unlocks & crossedUpfall) || (unlocks & strangeMatter);
        return skills.valid() && story && crossing && feastUntil <= latest &&
               returnUntil <= latest && matterUntil <= latest && (!matterUntil || (unlocks & strangeMatter));
    }
    [[nodiscard]] unsigned price(bool damage) const {
        return (damage ? 6U : 4U) - ((unlocks & discount) ? 1U : 0U);
    }
    [[nodiscard]] bool feasting(std::uint64_t now) const {
        return now < feastUntil;
    }
    [[nodiscard]] std::uint64_t feast_remaining(std::uint64_t now) const noexcept {
        return feasting(now) ? feastUntil - now : 0U;
    }
    friend bool operator==(const Rewards &, const Rewards &) = default;
};

inline std::uint64_t reward_time() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(
        duration_cast<seconds>(system_clock::now().time_since_epoch()).count());
}

namespace trail {
// The host pre-rolls once per player, per cache. Inventory pressure and
// repeated interaction can never reroll an unopened chest.
struct Rolls {
    struct Draw {
        unsigned chance, choice;
    };
    std::array<Draw, 4> draws{};
    Rolls() {
        std::mt19937 gen(std::random_device{}());
        for (auto &draw : draws)
            draw = {std::uniform_int_distribution<unsigned>(0, 99)(gen),
                    std::uniform_int_distribution<unsigned>(0, 5)(gen)};
    }
};
} // namespace trail

enum class Talk : std::uint8_t { none, nell, ned, rail };
enum class Reply : std::uint8_t { highWater, manifest, fishery, supper, leave };

struct Provisions {
    Rewards saved;
    Workshop work{};
    std::uint8_t selectedFish{noFish};
    bool shoalActive{};
    // Only filled on the intended recipient's private snapshot.
    std::string offerFrom;
    std::uint8_t offerItem{};
    std::uint32_t offerSerial{};
    std::uint8_t claimed{}, highWater{}, stall{};
    std::uint8_t emptyCaches{};
    std::uint32_t browseSerial{};
    LootView loot{};
  private:
    // Session state follows this player across travel and reconnect. Only the
    // active LootView is sent to the client. Zero original coins means unrolled.
    struct CacheStock {
        std::uint8_t originalCoins{}, remaining{};
    };
    std::array<CacheStock, LootView::hart> caches_{};
    birch::EntityHandle lootActor_{};

  public:
    bool looting(birch::EntityHandle actor, std::uint32_t serial) const {
        return serial && serial == loot.serial && loot.remaining && actor == lootActor_;
    }
    void end_loot() {
        loot = {.serial = loot.serial};
        lootActor_ = {};
    }
    std::uint8_t reserved_unlocks() const {
        // Two unopened rare rows cannot promise the same equipment.
        std::uint8_t reserved = 0;
        for (const auto &stock : caches_) {
            if (stock.remaining & loot_bit(LootItem::scimitar)) reserved |= Rewards::blade;
            if (stock.remaining & loot_bit(LootItem::longbow)) reserved |= Rewards::bow;
            if (stock.remaining & loot_bit(LootItem::ice)) reserved |= Rewards::ice;
        }
        return reserved;
    }
    void begin_loot(birch::EntityHandle actor, std::uint8_t source, std::uint8_t coins, std::uint8_t rows) {
        end_loot();
        end_talk();
        if (work.lockout)
            return tell("Wait until the fighting stops to search.");
        if (source < caches_.size()) {
            auto &stock = caches_[source];
            if (!stock.originalCoins)
                stock = {coins, rows};
            rows = stock.remaining;
            coins = rows & loot_bit(LootItem::coins) ? stock.originalCoins : 0;
        }
        if (!rows)
            return tell("Already searched");
        if (++loot.serial == 0) ++loot.serial;
        lootActor_ = actor;
        loot.source = source;
        loot.coins = coins;
        loot.remaining = rows;
    }
    void collected(LootItem item) {
        loot.remaining &= static_cast<std::uint8_t>(~loot_bit(item));
        if (item == LootItem::coins) loot.coins = 0;
        if (loot.source < caches_.size()) {
            caches_[loot.source].remaining = loot.remaining;
            // High Water reads these bits for the two clues and the manifest.
            const auto bit = static_cast<std::uint8_t>(1U << loot.source);
            if (!loot.remaining || item == LootItem::clue || item == LootItem::manifest)
                claimed |= bit;
            if (!loot.remaining) emptyCaches |= bit;
        }
        if (!loot.remaining) end_loot();
    }
    // The Hart chest and the Brook shelf share the permanent unlock with
    // rare caches. Retire just that row without rerolling the cache.
    void unlock_ice() {
        saved.unlocks |= Rewards::ice;
        if (loot.remaining & loot_bit(LootItem::ice)) collected(LootItem::ice);
        for (std::size_t i = 0; i < caches_.size(); ++i) {
            auto &rows = caches_[i].remaining;
            if (!(rows & loot_bit(LootItem::ice))) continue;
            rows &= static_cast<std::uint8_t>(~loot_bit(LootItem::ice));
            if (!rows) {
                const auto bit = static_cast<std::uint8_t>(1U << i);
                emptyCaches |= bit;
                claimed |= bit;
            }
        }
    }
    std::uint8_t railCue{};
    std::uint32_t railSerial{};
    Talk talk{};
    std::uint32_t talkSerial{};
    bool fisheryAccepted{};
    // Only the authority retains the actor generation and original offer. An
    // earlier greeting cannot turn into a claim while a teammate finishes.
    birch::EntityHandle talkActor{};
    Reply offeredReply{Reply::leave};
    Reply nell_offer() const {
        if (saved.unlocks & Rewards::discount) return Reply::leave;
        if (claimed & 8U) return Reply::manifest;
        return highWater == 0 ? Reply::highWater : Reply::leave;
    }
    Reply ned_offer(unsigned stage, bool taken) const {
        if (stage >= 3 && !taken) return Reply::supper;
        return !stage && !fisheryAccepted && !taken ? Reply::fishery : Reply::leave;
    }
    void begin_talk(birch::EntityHandle actor, Talk speaker, Reply offer) {
        end_loot();
        if (work.lockout) {
            end_talk();
            return tell("Wait until the fighting stops to talk.");
        }
        if (++talkSerial == 0) ++talkSerial;
        talkActor = actor;
        talk = speaker;
        offeredReply = offer;
    }
    void end_talk() {
        talk = Talk::none;
        talkActor = {};
        offeredReply = Reply::leave;
    }
    void enter_combat() {
        // A reply may still be in flight when the player takes a hit.
        // Expire the offer itself so it can't be used after combat either.
        end_talk();
        end_loot();
        work.lockout = 720;
    }
    // Kept outside ExpeditionView. A bell replay must not refill a chest.
    std::uint64_t messageUntil{};
    std::string message;
    void tell(std::string text) {
        message = std::move(text);
        messageUntil = reward_time() + 5;
    }
    void supper(std::uint64_t now) {
        saved.feastUntil = now + 3600;
        tell("Fisher's Supper  +15% damage for one hour");
    }
};
} // namespace dangerous_cavern
