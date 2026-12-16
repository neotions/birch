#pragma once
#include "birch/entities.hpp"
#include "floor.hpp"

namespace casino {
enum class Activity { walking, approaching, sitting, playing, standing, leaving };

struct Patron {
    birch::EntityHandle id;
    std::unique_ptr<birch::SolidBox> body;
    Game game;
    std::size_t node;
    int outfit;
    Activity activity = Activity::walking;
    Place lastTable = Place::floor;
    unsigned leaveAfter{}, delay{}, reaction{}, reach{};
    float angle{}, stride{}, speed{}, seated{};
};

// Each live session owns this population. The registry is the position source.
// Only the owner of a stool can move into it or place bets from it.
class Patrons {
  public:
    explicit Patrons(birch::PhysicsWorld &world);
    void step(Vec3 player);
    std::span<const Patron> people() const {
        return patrons;
    }
    Vec3 position(const Patron &p) const {
        return registry.get(p.id)->position;
    }

  private:
    birch::EntityRegistry registry{8};
    std::vector<Patron> patrons;
    void play(Patron &p);
    void walk(Patron &p, Vec3 player);
};
} // namespace casino
