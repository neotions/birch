#pragma once

#include "../../app/dangerous_item_visual.hpp"
#include "dungeon_items.hpp"

namespace dangerous_cavern::portraits {

using birch::DrawList;
using birch::DrawVertex;
using birch::Vec3;
using birch_demo::DangerousItem;

inline constexpr std::array starterSlots{7U, 2U, 4U};
inline constexpr std::array classColors{
    birch::Color{.56F,.86F,.67F,1.F}, birch::Color{.79F,.67F,1.F,1.F}, birch::Color{1.F,.70F,.45F,1.F}};

// Render the actual held kit once in a presentation pose. Cards and bag
// thumbnails share this small normalized mesh at any drawable resolution.
inline DrawList make_portrait(std::size_t slot, bool magic, bool strange=false) {
    const auto &variants = magic ? campaignWeaponVariants : dungeonWeaponVariants;
    const auto variant = std::ranges::find(variants, slot, &birch_demo::DangerousWeaponVariant::slot);
    birch_demo::DangerousHeldPose pose{};
    if (variant != variants.end()) {
        pose.kind = variant->base;
        pose.accent = variant->accent;
        pose.silhouette = variant->silhouette;
    } else {
        pose.kind = static_cast<DangerousItem>(slot-2U);
    }
    if (const auto *look = strange ? strange_look(slot) : nullptr)
        pose.silhouette = look->silhouette;
    const bool bow = pose.kind == DangerousItem::bow;
    const bool jar = pose.kind == DangerousItem::damagePotion || pose.kind == DangerousItem::healingPotion;
    pose.hand.position = {0.F, bow ? 0.F : -.2F, 2.8F};
    pose.hand.angles = bow ? Vec3{.08F,1.20F,.40F} : Vec3{-.20F,-.33F, jar ? -.10F : -.50F};
    pose.glow = 1.F;
    DrawList project, scratch;
    birch::app::draw_held_dangerous_item(project, scratch, 512, 512, 46.F, pose, 0.F, true);

    // UI has no depth pass. Keep the glow behind the solid voxels and
    // project opaque faces back-to-front, preserving the edges of each box.
    DrawList out;
    struct Face { std::size_t start; float depth; };
    std::vector<Face> faces;
    Vec3 low{512,512,0}, high{};
    for (std::size_t i = 0; i < project.vertices.size();) {
        const auto &a = project.vertices[i];
        if (a.position.z == 1.F) {
            out.vertices.push_back(a);
            ++i;
            continue;
        }
        float depth = 0;
        for (std::size_t j = 0; j < 6; ++j) {
            const auto p = project.vertices[i+j].position;
            low.x = std::min(low.x,p.x); low.y = std::min(low.y,p.y);
            high.x = std::max(high.x,p.x); high.y = std::max(high.y,p.y);
            depth += p.z;
        }
        faces.push_back({i,depth});
        i+=6;
    }
    std::stable_sort(faces.begin(),faces.end(),[](Face a,Face b) {return a.depth>b.depth;});
    for (const auto face : faces)
        for (std::size_t i=0; i<6; ++i) {
            auto v=project.vertices[face.start+i];
            v.color = {std::min(1.F,v.color.r*1.25F),std::min(1.F,v.color.g*1.25F),
                       std::min(1.F,v.color.b*1.25F),1.F};
            out.vertices.push_back(v);
        }
    const auto middle = (low + high) * .5F;
    const auto unit = 1.F / std::max(high.y-low.y, high.x-low.x);
    for (auto &v : out.vertices) {
        v.position = (v.position-middle)*unit;
        v.position.z = 0;
    }
    return out;
}

inline void draw(DrawList &out, std::size_t slot, float cx, float cy, float size, bool magic=false,
                 bool strange=false) {
    static const auto models = [] {
        std::array<DrawList,11 + strangeSet.size()> kit;
        for (std::size_t i=0; i<10; ++i) kit[i]=make_portrait(i,false);
        kit[10]=make_portrait(0,true);
        for (std::size_t i=0; i<strangeSet.size(); ++i)
            kit[11+i]=make_portrait(birch_demo::firstDangerousItemSlot + static_cast<std::size_t>(strangeSet[i].item),false,true);
        return kit;
    }();
    const auto *look = strange ? strange_look(slot) : nullptr;
    const auto index = look ? 11U + (look - strangeSet.data()) : slot==0 && magic ? 10U : slot;
    for (auto v : models.at(index).vertices) {
        v.position=Vec3{cx,cy,0}+v.position*size;
        out.vertices.push_back(v);
    }
}
} // namespace dangerous_cavern::portraits
