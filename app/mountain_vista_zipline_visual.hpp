#pragma once

#include "../games/birch_demo/mountain_vista_zipline.hpp"
#include "birch/render.hpp"

namespace birch::app {

inline void draw_vista_zipline(DrawList &scene, const birch_demo::VistaZipline &line) {
    using namespace birch_demo::vista_zipline;
    const auto line_segment = [&](Vec3 a, Vec3 b, float width, Color tint) {
        const auto axis = normalized(b-a);
        auto right = normalized(cross(Vec3{0.F,1.F,0.F},axis));
        if (right == Vec3{})
            right = {1.F,0.F,0.F};
        const auto up = cross(axis,right);
        const auto orient = [&](Vec3 local) {return right*local.x+up*local.y+axis*local.z;};
        const auto first = scene.vertices.size();
        scene.box({-width*.5F,-width*.5F,0.F},{width,width,length(b-a)},tint);
        for (std::size_t i = first; i < scene.vertices.size(); ++i) {
            auto &vertex = scene.vertices[i];
            vertex.position = a+orient(vertex.position);
            vertex.normal = orient(vertex.normal);
        }
    };
    constexpr Color cable{.32F,.35F,.36F,1.F}, clamp{.78F,.46F,.13F,1.F};
    const auto start = world_position(launchAnchor), finish = world_position(landingAnchor);
    line_segment(start,finish,.064F,cable);
    line_segment(start+Vec3{0.F,.06F,0.F},start+Vec3{0.F,-.26F,0.F},.18F,clamp);
    line_segment(finish+Vec3{0.F,.06F,0.F},finish+Vec3{0.F,-.26F,0.F},.18F,clamp);
    const auto at = line.trolley();
    scene.box(at+Vec3{-.16F,-.16F,-.11F},{.32F,.25F,.22F},clamp);
    line_segment(at,at-Vec3{0.F,.47F,0.F},.059F,cable);
    scene.box(at+Vec3{-.12F,-.51F,-.29F},{.24F,.085F,.58F},clamp);
}

} // namespace birch::app
