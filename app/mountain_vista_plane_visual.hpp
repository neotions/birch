#pragma once

#include "../games/birch_demo/mountain_vista_plane.hpp"
#include "birch/animation.hpp"
#include "birch/ui_style.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace birch::app {

class VistaPlanePresentation {
  public:
    struct Camera { Vec3 eye, aim; };

    void orbit_mouse(float dx, float dy, bool invert) noexcept {
        constexpr float gain = .0024F;
        orbitYaw_ = std::remainder(orbitYaw_ + dx * gain, tau);
        orbitPitch_ = std::clamp(orbitPitch_ + dy * (invert ? -gain : gain), -.57F, 1.00F);
    }

    void update(bool riding, bool orbit, float throttle, double elapsed,
                float roll = 0.F,float pitch = 0.F) noexcept {
        if (!riding) {
            orbitYaw_ = orbitPitch_ = 0.F;
            orbitBlend_ = 0.F;
        }
        const auto dt = std::clamp(elapsed,0.0,.1);
        if (riding)
            orbitBlend_ = std::lerp(orbitBlend_,orbit ? 1.F : 0.F,
                                    static_cast<float>(1.0-std::exp(-dt*14.0)));
        const auto spin = AnimationTrack<float>{.08F,13.F,AnimationCurve::smooth}.sample(throttle);
        propeller_.advance(dt*static_cast<double>(spin));
        propBlur_ = AnimationTrack<float>{0.F,.18F,AnimationCurve::smooth}.sample(throttle);
        const auto step = static_cast<float>(1.0-std::exp(-dt*12.0));
        aileron_ = AnimationTrack<float>{aileron_,riding ? roll : 0.F}.sample(step);
        elevator_ = AnimationTrack<float>{elevator_,riding ? pitch : 0.F}.sample(step);
    }

    template <class Pose>
    [[nodiscard]] Camera camera(const WorldPlay &play, const Pose &pose) const {
        const auto horizontal = normalized(Vec3{pose.forward.x,0.F,pose.forward.z});
        const auto heading = std::atan2(horizontal.x,horizontal.z);
        const auto pivot = pose.position+Vec3{0.F,1.32F,0.F};
        const auto chase = pivot-horizontal*6.7F+Vec3{0.F,1.96F,0.F};
        const auto angle = heading+orbitYaw_;
        const auto arm = 6.7F*std::cos(orbitPitch_);
        const auto orbit = pivot+Vec3{-arm*std::sin(angle),1.96F+6.7F*std::sin(orbitPitch_),
                                      -arm*std::cos(angle)};
        const auto eye = play.mount_camera_sweep(pivot,lerp(chase,orbit,orbitBlend_),.24F);
        const auto target = lerp(pivot+horizontal*1.6F,pivot,orbitBlend_);
        return {eye, normalized(target - eye)};
    }

    template <class Pose>
    void draw(DrawList &scene, DrawList &transparent, const Pose &pose) const {
        struct Part { Vec3 center,size; Color color; };
        constexpr Color ivory{.86F,.80F,.66F,1.F}, linen{.77F,.68F,.52F,1.F},
                        orange{.81F,.31F,.11F,1.F}, russet{.54F,.19F,.09F,1.F},
                        glass{.25F,.42F,.47F,1.F}, trim{.31F,.31F,.28F,1.F},
                        rubber{.15F,.17F,.18F,1.F}, steel{.59F,.60F,.57F,1.F};
        // Axes: +X right wing, +Y cabin roof, +Z propeller. The flight
        // position is low in the fuselage; the tyres reach the ground.
        constexpr std::array body{
            Part{{0.F,.04F,.02F},{.91F,.69F,2.28F},ivory},
            Part{{0.F,-.27F,.06F},{.74F,.20F,2.20F},russet},
            Part{{0.F,.07F,1.30F},{.77F,.64F,.57F},orange},
            Part{{0.F,.08F,1.68F},{.69F,.57F,.21F},orange},
            Part{{0.F,.08F,1.80F},{.38F,.31F,.14F},trim},
            Part{{0.F,.03F,-1.39F},{.65F,.49F,.76F},ivory},
            Part{{0.F,.055F,-1.95F},{.39F,.34F,.53F},ivory},
            Part{{0.F,.45F,.10F},{.81F,.56F,1.17F},glass},
            Part{{0.F,.74F,.11F},{.90F,.095F,1.26F},ivory},
            Part{{-.424F,.46F,.24F},{.045F,.56F,.11F},orange},
            Part{{ .424F,.46F,.24F},{.045F,.56F,.11F},orange},
            Part{{0.F,.43F,-.38F},{.85F,.56F,.14F},ivory},
            Part{{0.F,.85F,.09F},{3.90F,.135F,1.12F},ivory},
            Part{{0.F,.83F,.66F},{3.90F,.095F,.11F},linen},
            Part{{-2.34F,.82F,.035F},{.85F,.105F,.91F},ivory},
            Part{{ 2.34F,.82F,.035F},{.85F,.105F,.91F},ivory},
            Part{{-2.73F,.82F,.035F},{.23F,.11F,.69F},orange},
            Part{{ 2.73F,.82F,.035F},{.23F,.11F,.69F},orange},
            Part{{0.F,.16F,-1.90F},{1.74F,.105F,.55F},ivory},
            Part{{0.F,.42F,-1.99F},{.115F,.48F,.42F},orange},
            Part{{0.F,.67F,-2.06F},{.105F,.22F,.29F},orange},
            Part{{-.49F,-.43F,-.23F},{.13F,.26F,.17F},trim},
            Part{{ .49F,-.43F,-.23F},{.13F,.26F,.17F},trim},
            Part{{-.56F,-.58F,-.23F},{.19F,.38F,.42F},rubber},
            Part{{ .56F,-.58F,-.23F},{.19F,.38F,.42F},rubber},
            Part{{-.657F,-.58F,-.23F},{.028F,.19F,.21F},steel},
            Part{{ .657F,-.58F,-.23F},{.028F,.19F,.21F},steel},
            Part{{0.F,-.43F,1.32F},{.14F,.30F,.15F},trim},
            Part{{0.F,-.615F,1.32F},{.17F,.31F,.27F},rubber}
        };
        const auto basis = [&](Vec3 v) {return pose.right*v.x+pose.up*v.y+pose.forward*v.z;};
        const bool flipWinding = dot(cross(pose.right,pose.up),pose.forward) < 0.F;
        const auto part = [&](DrawList &list, Part p, auto rotate) {
            const auto first = list.vertices.size();
            list.box(-p.size*.5F,p.size,p.color);
            if (flipWinding)
                for (auto i = first; i < list.vertices.size(); i+=3U)
                    std::swap(list.vertices[i+1U],list.vertices[i+2U]);
            for (auto i = first; i < list.vertices.size(); ++i) {
                auto &v = list.vertices[i];
                v.position = pose.position+basis(p.center+rotate(v.position));
                v.normal = basis(rotate(v.normal));
                if (p.color.a < 1.F && v.normal.y > .88F)
                    v.normal.y = .85F; // A motion-blur blade is not a water surface.
            }
        };
        const auto flat = [](Vec3 v) {return v;};
        for (const auto &p : body)
            part(scene,p,flat);
        const auto flap = [](float theta) {
            return [theta](Vec3 v) {return Vec3{v.x,v.y*std::cos(theta)-v.z*std::sin(theta),
                                                 v.y*std::sin(theta)+v.z*std::cos(theta)};};
        };
        for (const auto side : {-1.F,1.F})
            part(scene,{{side*1.85F,.847F,-.54F},{1.16F,.073F,.25F},orange},
                 flap(aileron_*side*.30F));
        part(scene,{{0.F,.16F,-2.23F},{1.45F,.08F,.20F},orange},flap(elevator_*.28F));
        const auto blade = [&](DrawList &list,float theta,Color c) {
            for (const auto side : {-1.F,1.F})
                part(list,{{-.375F*side*std::sin(theta),.08F+.375F*side*std::cos(theta),1.91F},
                           {.10F,.75F,.045F},c},[theta](Vec3 v) {
                    return Vec3{v.x*std::cos(theta)-v.y*std::sin(theta),
                                v.x*std::sin(theta)+v.y*std::cos(theta),v.z};});
        };
        const float spin = propeller_.phase()*tau;
        blade(scene,spin,trim);
        if (propBlur_ > .025F) {
            blade(transparent,spin-.58F,{.46F,.42F,.36F,propBlur_});
            blade(transparent,spin-1.16F,{.46F,.42F,.36F,propBlur_*.65F});
        }
        part(scene,{{0.F,.08F,1.92F},{.25F,.22F,.16F},steel},flat);
    }

  private:
    static constexpr float tau = 2.F*std::numbers::pi_v<float>;
    float orbitYaw_{},orbitPitch_{},orbitBlend_{},propBlur_{};
    float aileron_{},elevator_{};
    AnimationLoop propeller_{1.0};
};

template <class Pose>
void draw_vista_flight_hud(DrawList &ui,float width,float height,const Pose &pose) {
    constexpr float w = 244.F, h = 54.F;
    if (width < w + 20.F || height < h + 30.F) return;
    const float x = (width-w)*.5F, y = height-72.F;
    constexpr Color text{.95F,.95F,.95F,1.F}, muted{.75F,.75F,.75F,1.F},
                    gold{.81F,.64F,.38F,1.F};
    ui::hud_card(ui,x,y,w,h);
    char speed[24]{}, power[24]{};
    std::snprintf(speed,sizeof(speed),"%.0f",static_cast<double>(std::abs(pose.speed)*3.6F));
    std::snprintf(power,sizeof(power),"%.0f%%",static_cast<double>(pose.throttle*100.F));
    ui.text(x+12.F,y+7.F,speed,3.06F,text);
    ui.text(x+18.F+ui.text_width(speed,3.06F),y+21.F,"km/h",1.46F,muted);
    ui.text(x+142.F,y+10.F,"Power",1.56F,muted);
    ui.text(x+w-12.F-ui.text_width(power,2.04F),y+8.F,power,2.04F,text);
    ui.rect(x+142.F,y+35.F,w-154.F,4.F,ui::panelInset);
    ui.rect(x+142.F,y+35.F,(w-154.F)*std::clamp(pose.throttle,0.F,1.F),4.F,gold);
}

} // namespace birch::app
