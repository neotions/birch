#pragma once

#include "audio/hazardous_audio.hpp"
#include "birch/column_runtime.hpp"
#include "birch/weather.hpp"
#include "gullrock_weather.hpp"

#include <cmath>

namespace birch_demo::rainwatch {
using namespace birch;

enum class Setting { oxbow, coast, valley };

inline auto stop(const ColumnRuntime &terrain, Vec3 at) {
    return terrain.rain_surface(static_cast<std::int64_t>(std::floor(at.x / kWorldVoxelSize)),
                                static_cast<std::int64_t>(std::floor(at.z / kWorldVoxelSize)));
}

// A roof quiets the gust. Outside, sample the silhouette upwind. Distant
// or low obstacles cast a weaker wind shadow than a nearby tall wall.
inline float wind_exposure(const ColumnRuntime &terrain, Vec3 at, Vec3 wind) {
    const auto overhead = stop(terrain, at);
    if (!overhead)
        return 0.F;
    if (overhead->height > at.y)
        return .16F;
    const auto upstream = -normalized(wind);
    float exposure = 1;
    for (const float distance : {1.5F, 3.5F, 7.F}) {
        const auto obstacle = stop(terrain, at + upstream * distance);
        if (!obstacle)
            continue;
        const float blocked = std::clamp((obstacle->height - at.y) / 2.F, 0.F, 1.F);
        exposure = std::min(exposure, 1.F - blocked * (.9F - distance * .08F));
    }
    return exposure;
}

// Each peal follows its flash. The first crash gives way to two softer
// echoes over the water. The PCM keeps its normal pitch in fast preview.
inline float thunder_gain(float seconds) {
    for (const float flash : gullrock::lightningSeconds) {
        const float age = seconds - flash - .87F;
        if (age < 0 || age > 7.F)
            continue;
        const auto peal = [](float t, float decay) {
            return t <= 0 ? 0.F : (1.F - std::exp(-32.F * t)) * std::exp(-decay * t);
        };
        return .91F * peal(age, 1.25F) + .41F * peal(age - .83F, .82F) +
               .23F * peal(age - 1.71F, .93F);
    }
    return 0.F;
}

inline void ambience(SoundSnapshot &sound, const WeatherSample &weather,
                     const ColumnRuntime &terrain, Setting setting = Setting::oxbow) {
    const auto roof = stop(terrain, sound.listener);
    if (!roof)
        return;
    const float rain = weather.rain_at(sound.listener) * (1.F - weather.snow_fraction(sound.listener));
    const bool covered = roof->height > sound.listener.y;
    const auto add = [&](SoundLoopId loop, float gain, Vec3 position) {
        if (gain > .001F && sound.count < sound.sources.size())
            sound.sources[sound.count++] = {7500U + loop, position, SoundCue::none, gain, loop};
    };
    if (setting == Setting::coast) {
        const auto wind = weather.wind_at(sound.listener);
        const float exposure = wind_exposure(terrain, sound.listener, wind);
        const float force = std::min(1.F, length(wind) / 18.F);
        const float gale = weather.overcast;
        add(kGullrockThunderLoop, thunder_gain(weather.seconds) * (covered ? .7F : 1.F),
            sound.listener + Vec3{-2.F, 2.F, 0});
        add(kGullrockWindLoop, (.78F * force + .22F * gale) * exposure, sound.listener);
        add(kGullrockSurfLoop, (.32F + .35F * gale + .33F * force) * (covered ? .5F : 1.F),
            sound.listener);
        add(kGullrockGullsLoop, (.38F - .27F * rain) * (covered ? .36F : 1.F),
            sound.listener + Vec3{-3.F, 3.F, -1.F});
    } else if (setting == Setting::valley) {
        const auto wind = weather.wind_at(sound.listener);
        const float gain = std::min(.48F, length(wind) * .068F);
        add(kGullrockWindLoop, gain * wind_exposure(terrain, sound.listener, wind), sound.listener);
    } else {
        add(kHazardousInsectsLoop, .28F * (1 - .86F * rain), sound.listener);
    }
    add(kRainwatchShowerLoop, rain * (covered ? .59F : .95F),
        sound.listener +
            Vec3{0, covered ? std::min(3.F, roof->height - sound.listener.y) : .2F, 0});
}

inline float noise(int x, int z, unsigned salt) {
    unsigned h =
        static_cast<unsigned>(x) * 0x77783b23U + static_cast<unsigned>(z) * 0x9e3779b9U + salt;
    h = (h ^ (h >> 16U)) * 0x85ebca6bU;
    return static_cast<float>((h ^ (h >> 13U)) & 65535U) / 65536.F;
}

// World-space translucent triangles share the water pass's depth test.
inline void append(std::vector<DrawVertex> &out, const ColumnRuntime &terrain,
                   const WeatherSample &weather, Vec3 eye, Vec3 aim,
                   Setting setting = Setting::oxbow, std::optional<float> dropTime = {}) {
    const bool coast = setting == Setting::coast;
    const bool valley = setting == Setting::valley;
    if (setting == Setting::oxbow && (weather.seconds < 16 || weather.seconds > 187))
        return;
    const auto quad = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, Color base, float upper) {
        Color tip = base;
        tip.a = upper;
        for (auto vertex : std::array{DrawVertex{a, kEmissiveWorldNormal, base},
                                      DrawVertex{b, kEmissiveWorldNormal, base},
                                      DrawVertex{c, kEmissiveWorldNormal, tip},
                                      DrawVertex{a, kEmissiveWorldNormal, base},
                                      DrawVertex{c, kEmissiveWorldNormal, tip},
                                      DrawVertex{d, kEmissiveWorldNormal, tip}})
            out.push_back(vertex);
    };
    // Both fronts travel east over water at 10 m. The island has exposed
    // shores in all directions, while the oxbow has a narrower view.
    const float startX = valley ? 88.F : coast ? 4.F : 54.F;
    const float startZ = valley ? 90.F : coast ? 0.F : 65.F;
    const float spanX = valley ? 20.F : coast ? 9.5F : 6.F;
    const float spanZ = valley ? 18.F : coast ? 8.5F : 5.F;
    const float baseY = valley ? 36.F : 10.F, midY = valley ? 99.F : 49.F;
    const float topY = valley ? 174.F : 85.F;
    for (int i = 0; i < 36; ++i) {
        const float x = startX + static_cast<float>(aim.x < 0 ? i : 35 - i) * spanX;
        const float air = std::clamp((std::abs(x - eye.x) - 12) / 24, 0.F, 1.F);
        const float strength = air * weather.rain_at({x, 10, 165});
        if (strength <= 0)
            continue;
        // A darker, wind-sheared curtain marks the leading edge from afar.
        // Fade it close to the camera so the foreground stays legible.
        const float front =
            (coast || valley) ? std::max(0.F,
                             1.F - std::abs(x - weather.profile.frontOrigin -
                                            weather.seconds * weather.profile.frontSpeed + 39.F) /
                                       48.F)
                  : 0.F;
        const float shear = (coast || valley) ? -weather.wind_at({x, 10, 165}).z * 1.8F : 0.F;
        for (int j = 0; j < 40; ++j) {
            const float z = startZ + static_cast<float>(j) * spanZ;
            if (valley && dot(Vec3{x, eye.y, z} - eye, aim) < -spanZ) continue;
            const float alpha = strength * (.037F + .05F * noise(i, j, 23)) * (1.F + 1.3F * front);
            const Color mist =
                coast ? Color{.29F, .38F, .46F, alpha} : Color{.54F, .64F, .71F, alpha};
            const float middle = z + shear, top = z + shear * 2.F;
            quad({x, baseY, z}, {x, baseY, z + spanZ}, {x, midY, middle + spanZ}, {x, midY, middle}, mist,
                 alpha * .65F);
            quad({x, midY, middle}, {x, midY, middle + spanZ}, {x, topY, top + spanZ}, {x, topY, top},
                 {mist.r, mist.g, mist.b, alpha * .65F}, 0);
        }
    }
    if (weather.rain_at(eye) == 0 && weather.rain_at(eye - Vec3{13, 0, 0}) == 0 &&
        weather.rain_at(eye + Vec3{13, 0, 0}) == 0)
        return;
    const auto side = std::abs(aim.y) > .99F ? Vec3{1, 0, 0} : normalized(Vec3{aim.z, 0, -aim.x});
    unsigned rings = 0;
    // The exposed island has four impact sites per square metre. Keep the
    // same 12 m draw radius and ring cap as the forest.
    const float spacing = coast ? .5F : valley ? .75F : 1.F;
    const int radiusCells = static_cast<int>(12.F / spacing);
    const int ex = static_cast<int>(std::floor(eye.x / spacing)),
              ez = static_cast<int>(std::floor(eye.z / spacing));
    for (int z = ez - radiusCells; z <= ez + radiusCells; ++z)
        for (int x = ex - radiusCells; x <= ex + radiusCells; ++x) {
            const Vec3 p{(static_cast<float>(x) + noise(x, z, 3)) * spacing, eye.y,
                         (static_cast<float>(z) + noise(x, z, 7)) * spacing};
            const float distance = length(p - eye);
            if (distance < .38F || distance > 12 || dot(aim, p - eye) < -2.F)
                continue;
            const float wet = weather.rain_at(p) * std::clamp((12 - distance) / 3, 0.F, 1.F);
            if (wet <= .001F)
                continue;
            const auto surface = stop(terrain, p);
            if (!surface || surface->height > eye.y + 7)
                continue;
            // Select a stable subset across the melt band. Snow settles
            // slowly, flutters, and casts no splash rings. Test the drifted
            // column too so flakes stay outside overhanging eaves.
            if (noise(x,z,91) < weather.snow_fraction({p.x,surface->height,p.z})) {
                const float time = dropTime.value_or(weather.seconds);
                const float cycle = time * (.14F + .09F * noise(x,z,41)) + noise(x,z,33);
                const float fall = 10.F * (1.F - (cycle - std::floor(cycle)));
                const float sway = std::sin(time * 1.6F + p.x + p.z * 3.F);
                const auto wind = weather.wind_at(p);
                const auto drift = wind * (.057F * wind_exposure(terrain,p,wind));
                const auto flake = Vec3{p.x,surface->height + fall,p.z} - drift * fall +
                                   side * (.32F * sway);
                const auto head = stop(terrain,flake);
                if (!head || flake.y <= head->height+.04F || lengthSquared(flake-eye)<.25F)
                    continue;
                const float radius = .012F + .017F * noise(x,z,43);
                const auto w = side * radius, h = Vec3{0,radius*1.4F,0};
                quad(flake-w,flake-h,flake+w,flake+h,{.87F,.94F,1.F,.86F*wet},.64F*wet);
                continue;
            }
            // A faster weather preview advances the front, not the fall speed of a drop.
            const float phase = dropTime.value_or(weather.seconds) * 1.75F + noise(x, z, 33);
            const float t = phase - std::floor(phase);
            const float fall = (1 - t) * 10.F;
            const float streak = (coast ? .30F : .22F) + noise(x, z, 11) * .18F;
            Vec3 bottom{p.x, surface->height + fall, p.z};
            Vec3 top{p.x, bottom.y + streak, p.z};
            if (coast || valley) {
                // Anchor each trajectory at its impact so the ring stays put.
                // A 10 m fall at 1.75 drops/s gives 17.5 m/s downwards.
                const auto wind = weather.wind_at(p);
                const Vec3 contact{p.x, surface->height + .6F, p.z};
                const auto drift = wind * (wind_exposure(terrain, contact, wind) / 17.5F);
                bottom -= drift * fall;
                top -= drift * (fall + streak);
                if (lengthSquared(bottom - eye) < 1.F)
                    continue;
                // A slanted streak can cross a roof edge between its impact
                // and its current position. Never draw it below that roof.
                const auto head = stop(terrain, bottom), tail = stop(terrain, top);
                if (!head || !tail || bottom.y < head->height || top.y < tail->height)
                    continue;
            }
            const auto w = side * (.005F + distance * .0008F);
            quad(bottom - w, bottom + w, top + w, top - w, {.79F, .87F, .94F, .65F * wet},
                 .07F * wet);
            if (!surface->water || t > .42F || rings >= 48 || surface->height > eye.y)
                continue;
            ++rings;
            const Vec3 center{p.x, surface->height + .032F, p.z};
            const float radius = .02F + t * .46F, alpha = wet * (.42F - t);
            constexpr std::array<Vec3, 8> loop{{{1, 0, 0},
                                                {.707F, 0, .707F},
                                                {0, 0, 1},
                                                {-.707F, 0, .707F},
                                                {-1, 0, 0},
                                                {-.707F, 0, -.707F},
                                                {0, 0, -1},
                                                {.707F, 0, -.707F}}};
            for (unsigned k = 0; k < loop.size(); ++k) {
                const auto a = loop[k], b = loop[(k + 1) % loop.size()];
                quad(center + a * radius, center + b * radius, center + b * (radius + .024F),
                     center + a * (radius + .024F), {.86F, .97F, 1, alpha}, 0);
            }
        }
}
} // namespace birch_demo::rainwatch
