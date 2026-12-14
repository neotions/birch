#pragma once

#include "knockwater_hit_regions.hpp"
#include "trail_rewards.hpp"
#include "birch/render.hpp"

namespace dangerous_cavern::aim {
using namespace birch;

enum class Focus : unsigned { none, hostile, friendly, interact, world };

inline std::optional<Color> tint(Focus focus) {
    switch (focus) {
    case Focus::hostile: return Color{1.F,.36F,.31F,1.F};
    case Focus::friendly: return Color{.42F,1.F,.54F,1.F};
    case Focus::interact: return Color{.82F,.55F,1.F,1.F};
    case Focus::world: return Color{.39F,.75F,1.F,1.F};
    default: return {};
    }
}

inline Focus station_focus(knockwater::Use use) {
    using enum knockwater::Use;
    if (use == supper || use == ice) return Focus::friendly;
    return use == berry ? Focus::world : Focus::interact;
}

// Project a snapshot, never acquire a target or launch an entity. Six ticks per
// chord keeps the worst deviation from the simulated parabola below 1 mm.
template<class Ray>
PointHit predict(Vec3 eye, Vec3 direction, const birch_demo::DangerousWeaponVariant *variant,
                 std::span<const HitBox> targets, Ray ray, birch_demo::ArrowFlight flight = {}) {
    using namespace birch_demo::dangerous_item_detail;
    const auto speed = flight.speed * (variant ? variant->speedScale : 1.F);
    const auto range = wandBoltRange * (variant ? variant->rangeScale : 1.F);
    const float lifetime = range / speed;
    Vec3 from = eye;
    for (unsigned i = 1; ; ++i) {
        const float t = std::min(lifetime, static_cast<float>(i) * (6.F * kWorldFixedStep));
        const auto to = eye + direction * (speed * t) + flight.acceleration * (.5F*t*t);
        const auto hit = cast_point(from, to, HitTime::snapshot, ray(from, to), targets);
        if (hit.status != HitStatus::clear || t >= lifetime) return hit;
        from = to;
    }
}

inline void draw_drop(DrawList &air, Vec3 eye, const PointHit &hit,
                      Color tint = {1.F,.83F,.48F,1.F}) {
    if (hit.status != HitStatus::clear && hit.status != HitStatus::target &&
        hit.status != HitStatus::blocked) return;
    const float distance = length(hit.point-eye);
    if (distance < .75F) return;
    const bool contact = hit.status != HitStatus::clear;
    const auto back = (eye-hit.point) / distance;
    const auto surface = hit.voxel && lengthSquared(hit.voxel->normal) > .5F ? hit.voxel->normal : back;
    // At grazing angles a surface-aligned ring collapses into a solid line.
    // Tilt its far rim toward the eye, keeping the point of contact centered.
    const float tilt = std::max(0.F,.55F-dot(surface,back));
    const auto normal = normalized(surface + back*tilt);
    const auto u = normalized(cross(std::abs(normal.y) > .95F ? Vec3{0,0,1} : Vec3{0,1,0}, normal));
    const auto v = cross(normal,u);
    const float radius = std::clamp(distance*.012F, .046F, .24F);
    const auto center = hit.point + surface * (radius*(.22F+tilt));
    const auto first = air.vertices.size();
    // An open, dotted cup at the range limit. Only a real contact closes the ring.
    for (int i = contact ? 0 : 7; i < 12; ++i) {
        const float angle = static_cast<float>(i) * std::numbers::pi_v<float> / 6.F;
        const Vec3 at = center + (u*std::cos(angle) + v*std::sin(angle))*radius;
        const float side = radius * (i%3 == 0 ? .30F : .19F);
        const Vec3 size{side,side,side};
        air.box(at-size*.5F,size,{tint.r,tint.g,tint.b,contact ? .72F : .42F});
    }
    for (auto &vertex : std::span{air.vertices}.subspan(first))
        vertex.normal = kEmissiveWorldNormal;
}

class Feedback {
    std::vector<HitBox> props_;
    void add(Aabb bounds, Focus focus, Vec3 eye) {
        const auto delta = (bounds.min + bounds.max)*.5F - eye;
        if (lengthSquared(delta) < (kWorldInteractionReach+2.F)*(kWorldInteractionReach+2.F))
            props_.push_back({{}, static_cast<unsigned>(focus), bounds});
    }

  public:
    // Authoritative interaction props aren't mounted on the network viewer.
    // Reuse the F bounds there so looking around never waits on a round trip.
    void fixtures(bool cave, Vec3 eye) {
        using namespace knockwater;
        for (const auto &rail : flecks::rails)
            if (cave != (rail.site == flecks::Site::brook))
                add(flecks::bounds(rail),Focus::interact,eye);
        for (unsigned i = cave ? 4U : 0U; i < (cave ? 8U : 4U); ++i)
            add(trail::prop_bounds(trail::caches[i].at,false),Focus::friendly,eye);
        if (cave) {
            for (const auto &station : stations)
                add(station_bounds(station),station_focus(station.use),eye);
            for (unsigned i=0;i<berrySites.size();++i)
                add(station_bounds({Use::berry,plant_at(i),"Knockberries"}),Focus::world,eye);
        } else {
            for (unsigned i=0;i<trail::wares.size();++i)
                add(trail::prop_bounds(trail::counter_at(i),true),i ? Focus::interact : Focus::friendly,eye);
            constexpr Vec3 half{.35F,.35F,.35F};
            for (const auto pos : {threshold(),hearth_wand()}) add({pos-half,pos+half},Focus::interact,eye);
        }
    }

    template<class Pickups>
    Focus query(const WorldPlay &play, bool cave, Vec3 eye, Vec3 direction,
                std::span<const HitBox> enemies, const Pickups &pickups) {
        props_.clear();
        fixtures(cave,eye);
        for (const auto &item : pickups) {
            constexpr Vec3 half{.2F,.2F,.2F};
            add({item.position-half,item.position+half},Focus::interact,eye);
        }
        for (const auto &figure : play.figures()) {
            if (figure.name.empty() || lengthSquared(figure.bounds.min-eye)>100.F ||
                trail::prop(figure.name) || knockwater::is_station(figure.name)) continue;
            const auto *entity = figure.entity ? play.entities().get(*figure.entity) : nullptr;
            const bool plant = figure.gardenHalf || (entity && (entity->tags & kWorldPlantTag));
            const bool resident = !figure.model.empty() || figure.animal != Animal::human;
            add(figure.bounds, plant || resident ? Focus::world :
                figure.pickup || figure.solidBox || figure.terrainToolPickup ? Focus::interact :
                Focus::friendly, eye);
        }
        constexpr float range = birch_demo::dangerous_item_detail::wandBoltRange * dungeonWeaponVariants[2].rangeScale;
        const auto end = eye+direction*range;
        const auto enemy = enemies.empty() ? PointHit{} :
            cast_point(eye,end,HitTime::snapshot,knockwater::sightline(play.terrain(),eye,end),enemies);
        const float reach = std::min(kWorldInteractionReach,enemy.fraction*range);
        if (reach > .001F) {
            const auto nearby = play.terrain().visible_ray(eye,direction,reach);
            const auto prop = cast_point(eye,eye+direction*reach,HitTime::snapshot,nearby,props_);
            if (prop.entity) return static_cast<Focus>(prop.region);
            if (prop.voxel) {
                if (play.definition().plant_owner(prop.voxel->cell,prop.voxel->material)) return Focus::world;
                if (const auto focus = play.hover(eye,direction); focus && focus->showPrompt)
                    return Focus::interact;
            }
        }
        if (enemy.entity) return Focus::hostile;
        return Focus::none;
    }
};
} // namespace dangerous_cavern::aim
