#include "game.hpp"
#include <sstream>

namespace johnmon {
namespace {
constexpr unsigned version = 1;
}
bool valid(const Journey &j) {
    if (int(j.pos.area) < 0 || int(j.pos.area) > int(Area::cave) || !walkable(tile(j.pos)))
        return false;
    if (j.devices < 0 || j.devices > maxDevices || j.randomState == 0 || j.encounter < 0 ||
        j.encounter >= 10 || j.grassSteps < 0 || j.grassSteps >= 9 || j.coins < 0 ||
        j.coins > maxCoins || j.tonics < 0 || j.tonics > maxTonics || j.stones < 0 ||
        j.stones > maxTonics || j.mission < Mission::available || j.mission > Mission::complete)
        return false;
    if (j.visits[0] < 0 || j.visits[0] >= int(forestPool.size()) || j.visits[1] < 0 ||
        j.visits[1] >= int(trailPool.size()) || j.visits[2] < 0 ||
        j.visits[2] >= int(cavePool.size()))
        return false;
    if (j.seen[0] || (j.caught & ~j.seen).any() ||
        ((wildArea(j.pos.area) || j.mission != Mission::available) && !j.cleared))
        return false;
    if (!j.starter)
        return j.team.empty() && !j.cleared && j.devices == 0 && j.seen.none();
    if (j.starter != 1 && j.starter != 4 && j.starter != 7)
        return false;
    if (j.team.empty() || int(j.team.size()) > teamLimit || j.team.front().hp <= 0 ||
        !j.caught[j.starter])
        return false;
    int partners = 0;
    for (const auto &m : j.team) {
        if (m.id < 1 || m.id > speciesCount || !j.caught[m.id] || m.level < 1 ||
            m.level > levelCap || m.xp < 0 || m.xp >= xpPerLevel || (m.level == levelCap && m.xp))
            return false;
        if (m.hp < 0 || m.hp > m.maxHp())
            return false;
        if (m.id <= 9) {
            if (m.id < j.starter || m.id > j.starter + 2 ||
                m.id - j.starter != (m.level >= 36   ? 2
                                     : m.level >= 16 ? 1
                                                     : 0))
                return false;
            ++partners;
        }
    }
    return partners == 1;
}
std::string encode(const Journey &j) {
    std::ostringstream out;
    out << "JM2 " << j.coins << ' ' << j.tonics << ' ' << j.stones << ' ' << int(j.mission) << ' ';
    for (int index : j.visits)
        out << index << ' ';
    out << int(j.pos.area) << ' ' << j.pos.x << ' ' << j.pos.y << ' ' << j.starter << ' '
        << j.devices << ' ' << j.cleared << ' ' << j.randomState << ' ' << j.encounter << ' '
        << j.grassSteps << ' ' << j.seen << ' ' << j.caught << ' ' << j.team.size() << '\n';
    for (auto m : j.team)
        out << m.id << ' ' << m.level << ' ' << m.hp << ' ' << m.xp << '\n';
    return out.str();
}
std::optional<Journey> decode(const std::string &bytes) {
    if (bytes.size() > birch::SaveSlot::max_payload_bytes)
        return {};
    std::istringstream in(bytes);
    Journey j;
    int area, count;
    // Keep the Birch slot version for compare-and-replace. Migrate the original
    // decimal bit masks in memory; only a player's explicit save changes disk.
    const bool extended = bytes.starts_with("JM2 ");
    if (extended) {
        int mission;
        in.ignore(4);
        if (!(in >> j.coins >> j.tonics >> j.stones >> mission))
            return {};
        j.mission = Mission(mission);
        for (auto &index : j.visits)
            if (!(in >> index))
                return {};
    }
    if (!(in >> area >> j.pos.x >> j.pos.y >> j.starter >> j.devices >> j.cleared >>
          j.randomState >> j.encounter >> j.grassSteps))
        return {};
    if (extended) {
        for (auto *mask : {&j.seen, &j.caught}) {
            std::string bits;
            if (!(in >> bits) || bits.size() > mask->size() || bits.size() < 40 ||
                bits.find_first_not_of("01") != std::string::npos)
                return {};
            *mask = decltype(j.seen)(bits);
        }
    } else {
        unsigned seen, caught;
        if (!(in >> seen >> caught) || seen >> 20 || caught >> 20 || area > int(Area::meadow) ||
            j.devices > 5 || j.grassSteps >= 3)
            return {};
        j.seen = seen;
        j.caught = caught;
    }
    if (!(in >> count) || count < 0 || count > teamLimit)
        return {};
    j.pos.area = Area(area);
    for (int i = 0; i < count; ++i) {
        Mon m{};
        if (!(in >> m.id >> m.level >> m.hp >> m.xp))
            return {};
        j.team.push_back(m);
    }
    if (!(in >> std::ws).eof() || !valid(j))
        return {};
    return j;
}
Game::Game(std::filesystem::path path, unsigned seed)
    : slot(std::move(path)), previous(slot.read(version)) {
    journey.randomState = seed ? seed : 1;
    journey.encounter = int(journey.roll(10));
    if (!canLoad() && previous.status != birch::SaveSlotStatus::missing)
        text = "Save unavailable. The existing file is protected.";
}
void Game::persist(Key key) {
    using Status = birch::SaveSlotStatus;
    if (key == Key::load) {
        auto read = slot.read(version);
        if (read.status != Status::ok || !read.snapshot) {
            text = "No readable save. Nothing changed.";
            return;
        }
        auto restored = decode(read.snapshot->payload);
        if (!restored) {
            text = "Invalid save. Nothing changed.";
            return;
        }
        previous = std::move(read);
        journey = std::move(*restored);
        screen = Page::field;
        loaded = true;
        text = "Journey restored.";
        return;
    }
    if (!loaded && previous.status != Status::missing) {
        text = "Existing save protected. Press F9 to resume it.";
        return;
    }
    birch::SaveSnapshot next{version, encode(journey)};
    if (!valid(journey) || slot.replace(previous, next) != Status::ok) {
        text = "Save failed or changed on disk. Nothing overwritten.";
        return;
    }
    previous = {Status::ok, std::move(next)};
    loaded = true;
    text = "Journey saved.";
}
} // namespace johnmon
