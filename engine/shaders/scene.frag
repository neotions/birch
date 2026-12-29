#version 450
#ifdef BIRCH_SUN_SHADOWS
#extension GL_GOOGLE_include_directive : require
#endif
// CMake builds the base, atmosphere and sun-shadow variants from this file.
// Follow a fragment from main() below. Its inputs come from scene.vert.
layout(location=0) in vec4 vColor;
layout(location=1) in vec3 vWorld;
layout(location=2) in float vDistance;
layout(location=3) in vec3 vNormal;
layout(location=4) in vec3 vToEye;
layout(location=0) out vec4 outColor;
#ifdef BIRCH_EMISSION_MRT
layout(location=1) out vec4 outEmission;
#endif
#ifndef BIRCH_WEBGL
// Projected passes bind glyphs, high-altitude sky and world bind cloud coverage.
layout(set=2,binding=0) uniform sampler2D coverage;
layout(set=2,binding=1) uniform sampler2DArray voxelTiles;
layout(location=5) flat in int vVoxelLayer;
#endif

#ifdef BIRCH_SUN_SHADOWS
layout(set=2,binding=2) uniform sampler2DShadow shadowDepth;
layout(set=2,binding=3) uniform sampler2DShadow localMap;
#endif

#ifdef BIRCH_ATMOSPHERE
#ifdef BIRCH_WEBGL
uniform vec4 atSun, atHorizon, atZenith, atKey, atAmbient;
#else
// Match SceneFragmentUniforms in render.cpp. surfaceParams packs the water
// switch, seconds, active lamp count and sky falloff. graphicsEffects packs
// banding, shadow strength, sun selection and the world-space lamp flag.
layout(set=3,binding=0) uniform Atmosphere {
    vec4 atSun, atHorizon, atZenith, atKey, atAmbient;
    vec4 volumeMin, volumeMax, lightPosition[8], lightColor[8];
    vec4 spotPosition, spotAxis, spotColor;
    vec4 dynamicPosition[8], dynamicColor[8];
    vec4 haze, surfaceParams, roof[16];
    vec4 surfaceStyle, graphicsEffects;
    vec4 lightingExt, foregroundAnchor, foregroundParams;
    vec4 limb, bank, drift, scatterLow, scatterHigh;
#ifdef BIRCH_SUN_SHADOWS
    mat4 shadowVP, localVP[13];
    vec4 localPosition[3], localTile[3];
#endif
};
#endif
#endif

#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
float bandDirect(float light) {
    return mix(light, floor(light * 4.0 + 0.5) * 0.25, graphicsEffects.x);
}

vec3 softCapIrradiance(vec3 extra, float cap) {
    if (cap <= 0.0) return extra;
    float l = dot(extra, vec3(0.2126, 0.7152, 0.0722));
    return l > 0.0001 ? extra * (cap / (cap + l)) : extra;
}

#ifdef BIRCH_SUN_SHADOWS
#include "local_visibility.glsl"
#endif
vec3 pointDiffuse(vec3 normal, vec4 light, vec3 tint, bool allowHaze) {
    if (light.w <= 0.0) return vec3(0.0);
    vec3 delta = light.xyz - vWorld;
    float d2 = dot(delta, delta);
    float support = light.w * light.w;
    if (d2 >= support) return vec3(0.0);
#ifdef BIRCH_SUN_SHADOWS
    for (int j=0; j<3 && localPosition[j].w > 0.0; ++j) {
        if (all(equal(localPosition[j], light))) {
            vec3 p = vWorld + normal * .025;
            tint *= visibilityAt(p, p-light.xyz, int(localTile[j].x), localTile[j].y > .5);
            break;
        }
    }
#endif
    float falloff = 1.0 - d2 / support;
    float facing = dot(normal, delta * inversesqrt(max(d2, 0.0001)));
    if (!allowHaze || haze.w <= 0.0)
        return tint * falloff * falloff * max(0.0, facing);
    // Low-angle scattering and a short halo in the air around a visible
    // fixture. A light behind a closer fragment contributes no halo.
    float along = dot(delta, vToEye) / max(0.0001, dot(vToEye, vToEye));
    vec3 radial = delta - vToEye * along;
    float radius = min(0.58, 0.062 * light.w);
    float halo = clamp(1.0 - dot(radial, radial) / max(0.0001, radius * radius), 0.0, 1.0);
    halo *= smoothstep(0.0, 0.18, along) * (1.0 - smoothstep(0.73, 0.98, along));
    float diffuse = max(0.0, 0.85 * facing + 0.15);
    return tint * falloff * falloff * (diffuse + 0.24 * halo * halo);
}
#endif

const vec3 horizon = vec3(0.66, 0.82, 0.83);
const vec3 zenith = vec3(0.20, 0.49, 0.72);
const vec3 sunDirection = vec3(-0.431, 0.861, -0.267);

#ifdef BIRCH_SUN_SHADOWS
float directVisibility(vec3 normal, vec3 sunDirection) {
    float light = max(0.0, dot(normal, sunDirection));
    if (light <= 0.0 || graphicsEffects.y <= 0.0) return 1.0;
    // The sun projection is orthographic (w = 1). Offset the receiver
    // along its normal to reduce self-shadowing and fade at the map edges.
    int mapSize = textureSize(shadowDepth, 0).x;
    float texelScale = (mapSize >= 8192 ? 2048.0 : mapSize >= 4096 ? 1536.0 : 1024.0) / float(mapSize);
    vec3 ndc = (shadowVP * vec4(vWorld + normal * (0.04 * texelScale), 1.0)).xyz;
    float edge = max(abs(ndc.x), abs(ndc.y));
    if (edge >= 1.0 || ndc.z <= 0.0 || ndc.z >= 1.0) return 1.0;
    float fade = (1.0 - smoothstep(0.78, 1.0, edge)) * smoothstep(0.0, 0.06, ndc.z) *
                 (1.0 - smoothstep(0.94, 1.0, ndc.z));
    vec2 uv = ndc.xy * vec2(0.5, -0.5) + 0.5;
    vec2 stepSize = 0.85 / vec2(textureSize(shadowDepth, 0));
    float z = ndc.z - texelScale * (0.00025 + 0.00060 * (1.0 - light));
    // Each comparison returns 1 for a lit sample. Averaging nine tests
    // softens the shadow boundary without averaging unrelated depths.
    float visibility = 0.0;
    int radius = mapSize >= 4096 ? 2 : 1;
    for (int y = -radius; y <= radius; ++y)
        for (int x = -radius; x <= radius; ++x)
            visibility += texture(shadowDepth, vec3(uv + vec2(x,y) * stepSize, z));
    return mix(1.0, visibility / (radius == 2 ? 25.0 : 9.0), graphicsEffects.y * fade);
}
#endif

float lattice(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float broadNoise(vec2 p) {
    vec2 cell = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(lattice(cell), lattice(cell + vec2(1, 0)), f.x),
               mix(lattice(cell + vec2(0, 1)), lattice(cell + vec2(1, 1)), f.x), f.y);
}

#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
// The apparent limb is a cone of constant depression around the vertical.
// Sampling it in ray space preserves curvature under pitch, roll and zoom.
vec3 highSky(vec3 d) {
    float altitude = (d.y + limb.x) / limb.y;
    float solar = max(dot(d, atSun.xyz), 0.0);
    vec3 rim = sqrt(atHorizon.rgb) * (0.78 + 0.5 * pow(solar, 6.0));
    vec3 space = sqrt(atZenith.rgb);
    vec3 skyLight = mix(space, rim * vec3(0.73, 0.51, 0.7), exp(-max(altitude, 0.0)));
    skyLight += rim * exp(-abs(altitude) * 4.0) * 0.92;
    skyLight += vec3(0.55, 0.49, 0.41) * exp(-abs(altitude - 0.035) * 45.0);
    if (altitude > 0.45) {
        // Octahedral direction coordinates anchor pinpoints to the sky.
        vec2 st = d.xz / dot(abs(d), vec3(1.0)) * 630.0;
        float h = lattice(floor(st));
        float star = max(0.0, 1.0 - 3.6 * length(fract(st) - 0.5));
        skyLight += star * smoothstep(0.986, 1.0, h) * limb.z * smoothstep(0.45, 2.1, altitude);
    }
    vec3 core = vec3(1.0, 0.85, 0.6);
    skyLight += atKey.w * (vec3(0.35, 0.16, 0.10) * pow(solar, 23.0)
                 + core * (0.45 * pow(solar, 270.0) + 0.86 * pow(solar, 2100.0)));
    skyLight = mix(skyLight, vec3(1.0, 1.0, 0.93), smoothstep(0.99974, 0.99982, solar) * atKey.w);
    return mix(skyLight, rim, smoothstep(0.0, 0.32, -altitude));
}

// Soft, wind-advected inversion layer. Trace only the interval in which
// the view can intersect the rolling surface, bounded by the first solid.
// bank = mean height, relief, slope along -Z, horizontal feature size.
// drift.xyz is integrated wind travel, w is the dense local veil.
float billows(vec2 uv) {
    // cloud_coverage.hpp bakes the five warped octaves once. Explicit LOD
    // is needed because neighbouring rays can stop at different depths.
    return 2.0 * textureLod(coverage, uv / 16.0 + 0.5, 0.0).r;
}
vec4 scattering(vec3 eye, vec3 d, float reach) {
    float sun = max(0.0, dot(d, atSun.xyz));
    float deep = drift.w;
    bool skyRay = reach > 1e5;
    float od = skyRay ? 0.0 : reach * limb.w;
    float hazeWeight = 1.0 - exp(-od);
    vec3 horizonGlow = sqrt(atHorizon.rgb) * (0.78 + 0.5 * pow(sun, 6.0));
    vec3 air = mix(scatterLow.rgb, horizonGlow, 0.35 + 0.65 * smoothstep(500.0, 8200.0, reach));
    // Let the last silhouettes recede into the same thin shell as the sky.
    float distanceFade = skyRay ? 0.0 : smoothstep(5600.0, 8100.0, reach);
    if (distanceFade > 0.0) {
        air = mix(air, highSky(d), distanceFade);
        hazeWeight = mix(hazeWeight, 1.0, distanceFade);
    }
    float drop = d.y + d.z * bank.z;
    float alt = eye.y - bank.x + eye.z * bank.z;
    float span = bank.y;
    float first = 0.0, last = min(4700.0, reach);
    // Clip to the two crossings of the curved layer's upper bound.
    // Rays looking into space miss it entirely, including near the limb.
    float bend = limb.x / 2600.0;
    float root = sqrt(max(0.0, drop * drop - 4.0 * bend * (alt - span)));
    first = max(0.0, (-drop - root) / (2.0 * bend));
    last = min(last, (-drop + root) / (2.0 * bend));
    if (drop < -0.0001)
        last = min(last, max(0.0, (-span-alt) / drop) + 240.0);
    float weight = 0.0;
    vec3 dust = vec3(0.0);
    if (last > first && deep < 0.995) {
        float stride = (last - first) / 18.0;
        float jitter = fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(0.06711056,0.00583715))));
        float dist = first + stride * (0.22 + jitter * 0.56);
        for (int i = 0; i < 18; ++i, dist += stride) {
            vec3 p = (eye - drift.xyz + d * dist) / bank.w;
            vec2 uv = p.xz + p.y * vec2(0.32, -0.55);
            // The remote deck falls away below the limb as the ground curves.
            float relief = (alt + drop * dist + dist * dist * bend) / span;
            float density = (billows(uv) - 0.92) - relief;
            if (density <= 0.0) continue;
            // Lit crowns and crevices on the sunward side of each billow.
            float occlusion = billows(uv + atSun.xz * 0.24) - 0.92 - relief;
            float scatter = clamp(0.48 + 0.48 * relief - 0.93 * occlusion + 0.2 * sun, 0.0, 1.0);
            vec3 light = mix(scatterLow.rgb, scatterHigh.rgb, scatter);
            float opacity = (1.0 - exp(-min(1.0, density) * stride * 0.024))
                          * (1.0 - smoothstep(0.8, 0.995, deep));
            float a = opacity * (1.0-weight);
            dust += a * mix(light, horizonGlow, smoothstep(1300.0, 4900.0, dist));
            weight += a;
            if (weight > 0.985) break;
        }
    }
    // Composite front to back. Return unassociated RGB and coverage for
    // the same fog blend used by lit surfaces and translucent particles.
    vec3 result = dust + (1.0 - weight) * hazeWeight * air;
    weight += (1.0 - weight) * hazeWeight;
    if (deep > 0.0) {
        vec3 p = (eye - drift.xyz * 0.36 + d * min(36.0, reach)) * vec3(0.047, 0.12, 0.056);
        float swirl = billows(p.xy + vec2(0.54, 0.36) * p.z);
        swirl += 0.24 * (billows(3.9 * p.xy + p.z) - 0.95);
        float veil = 1.0 - exp(-min(reach, 240.0) * max(0.004, 0.012 + 0.038 * swirl) * deep);
        vec3 tint = mix(scatterLow.rgb, scatterHigh.rgb,
                        clamp(-0.08 + 0.43 * swirl + 0.25 * sun + 0.17*d.y, 0.0, 1.0));
        float shaft = 0.5 + 0.5 * sin(dot(drift.xyz, vec3(0.013, 0.18, 0.029)));
        tint *= mix(1.0, 0.52 + 0.3 * shaft + 0.21 * sun, deep);
        result = mix(result, tint, veil);
        weight = mix(weight, 1.0, veil);
    }
    return vec4(result / max(weight, 0.0001), weight);
}
#endif

vec3 sky(vec3 ray) {
    vec3 d = normalize(ray);
    float height = smoothstep(-0.13, 0.82, d.y);
    vec3 blue = mix(horizon, zenith, height);
    float towardSun = clamp(dot(d, sunDirection), 0.0, 1.0);
    float halo = pow(towardSun, 10.0) * 0.23;
    float disk = smoothstep(0.9982, 0.9990, towardSun);
    return mix(blue, vec3(1.0, 0.90, 0.65), max(disk, halo));
}

#ifdef BIRCH_ATMOSPHERE
vec3 displayColor(vec3 linearColor) { return sqrt(max(vec3(0.0), linearColor)); }

vec3 atmosphereColor(vec3 d, bool disk) {
    float elevation = smoothstep(-0.06, 0.84, d.y);
    vec3 linearSky = mix(atHorizon.rgb, atZenith.rgb, elevation);
    float sunward = max(dot(d.xz, normalize(atSun.xz)), 0.0);
    float lowSky = 1.0 - smoothstep(0.015, 0.41, abs(d.y));
    linearSky += vec3(0.85, 0.25, 0.066) * atHorizon.a * lowSky * pow(sunward, 5.0);
    linearSky += vec3(0.092, 0.028, 0.095) * atZenith.a * lowSky * (0.22 + 0.78 * sunward);
    if (disk) {
        float nearSun = max(dot(d, atSun.xyz), 0.0);
        float diskVisibility = atKey.a * smoothstep(-0.025, -0.002, d.y);
        float diskCore = smoothstep(0.99972, 0.99991, nearSun) * diskVisibility;
        float corona = pow(nearSun, 27.0) * atKey.a * 0.10;
        vec3 sunDisk = mix(vec3(1.0, 0.49, 0.15), vec3(1.0, 0.92, 0.76),
                           smoothstep(0.05, 0.58, atSun.y));
        linearSky = mix(linearSky + sunDisk * corona, sunDisk, diskCore);
    }
    return displayColor(clamp(linearSky, 0.0, 1.0));
}

vec3 fogColor(vec3 direction, float cycleWeight) {
    return cycleWeight > 0.0
        ? mix(horizon, atmosphereColor(direction, false), cycleWeight) : horizon;
}

vec4 shadeCloud(vec3 normal, vec3 ray) {
    vec3 n = normalize(normal);
    vec3 shade = vec3(0.79 + 0.13 * (n.y * 0.5 + 0.5) +
                      0.10 * max(0.0, dot(n, sunDirection)));
    if (atSun.a > 0.0) {
        float illumination = 0.26 + 0.72 * max(0.0, dot(n, atSun.xyz));
        vec3 light = atAmbient.rgb * (0.94 + 0.12 * n.y) + atKey.rgb * illumination;
        light += vec3(0.25, 0.073, 0.028) * atHorizon.a *
                 pow(max(dot(ray.xz, normalize(atSun.xz)), 0.0), 3.0);
        shade = mix(shade, displayColor(light), atSun.a);
    }
    return vec4(vColor.rgb * shade, vColor.a);
}
#endif

vec3 sceneSky(vec3 ray) {
    vec3 legacy = sky(ray);
#ifdef BIRCH_ATMOSPHERE
    if (atSun.a > 0.0)
        return mix(legacy, atmosphereColor(normalize(ray), true), atSun.a);
#endif
    return legacy;
}

vec4 water(vec2 p, vec3 toEye, vec4 tint) {
    // Small changes in surface angle give the reflected sky a faint ripple.
    vec3 normal = normalize(vec3(0.023 * cos(dot(p, vec2(4.2, 2.8))), 1.0,
                                 0.019 * cos(dot(p, vec2(-1.9, 5.5)))));
    vec3 view = normalize(toEye);
    float grazing = 1.0 - clamp(abs(dot(view, normal)), 0.0, 1.0);
    float reflection = (view.y >= 0.0 ? 0.10 : 0.035) + 0.66 * pow(grazing, 4.0);
    vec3 reflected = sceneSky(reflect(-view, normal));
    vec3 color = tint.rgb * vec3(0.85, 0.91, 0.95);
#ifdef BIRCH_ATMOSPHERE
    if (atSun.a > 0.0) {
        vec3 waterLight = mix(vec3(1.0), displayColor(atAmbient.rgb * 1.18 + atKey.rgb * 0.15), atSun.a);
        color *= waterLight;
        vec3 linearMix = displayColor(mix(color * color, reflected * reflected, reflection));
        return vec4(mix(mix(color, reflected, reflection), linearMix, atSun.a),
                    mix(tint.a, 0.91, reflection));
    }
#endif
    return vec4(mix(color, reflected, reflection), mix(tint.a, 0.91, reflection));
}

#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
// The liquid receives a soft pool of local light, independent of the view.
// Never project a highlight or an image of a luminous feature onto it.
vec3 surfaceLight(vec3 world, vec4 lamp, vec3 tint) {
    vec3 d = lamp.xyz - world;
    float d2 = dot(d, d);
    if (lamp.w <= 0.0 || d2 >= lamp.w * lamp.w) return vec3(0.0);
    float energy = 1.0 - d2 / (lamp.w * lamp.w);
    return tint * (0.11 * energy * energy);
}

vec3 portableSurfaceLight(vec3 world) {
    vec3 light = vec3(0.0);
    for (int i = 0; i < int(surfaceParams.z); ++i)
        if (lightColor[i].w > 0.0)
            light += surfaceLight(world, lightPosition[i], lightColor[i].rgb);
    return light;
}

vec4 movingWater(vec3 world, vec3 eye, vec3 face, vec4 tint, bool interior, float shelter) {
    float seconds = surfaceParams.y;
    bool curtain = face.y < 0.0;
    vec3 light = vec3(0.0);
    if (interior)
        for (int i = 0; i < int(surfaceParams.z); ++i)
            light += surfaceLight(world, lightPosition[i], lightColor[i].rgb);
    if (!interior && graphicsEffects.w > 0.0)
        light += portableSurfaceLight(world);
    vec3 dynLight = vec3(0.0);
    for (int i = 0; i < int(lightingExt.x); ++i)
        dynLight += surfaceLight(world, dynamicPosition[i], dynamicColor[i].rgb);
    if (spotPosition.w > 0.0) {
        vec3 beam = world - spotPosition.xyz;
        float facing = dot(beam * inversesqrt(max(0.0001, dot(beam, beam))), spotAxis.xyz);
        dynLight += surfaceLight(world, spotPosition, spotColor.rgb) *
                    smoothstep(spotAxis.w, spotColor.w, facing);
    }
    light += softCapIrradiance(dynLight, lightingExt.z * 0.25);
    float day = mix(1.0, atAmbient.w, atSun.a);
    float illumination = interior ? sqrt(max(0.0, volumeMax.w)) : mix(0.32, 1.0, day);
    // The current is pigment, not an emitter. At night the outdoor
    // atmosphere attenuates the entire base, including the bright crest.
    vec3 exposure = interior ? vec3(1.0) :
        mix(displayColor(atAmbient.rgb * 1.18 + atKey.rgb * 0.15), vec3(1.0), day);
    if (interior && surfaceParams.w > 0.0) {
        illumination = mix(0.32, 1.0, day);
        exposure = mix(displayColor(atAmbient.rgb * 1.18 + atKey.rgb * 0.15), vec3(1.0), day)
                 * mix(1.0, sqrt(max(0.0, volumeMax.w)), shelter);
    }
    if (curtain) {
        // Opposite faces of a translucent sheet must share a phase.
        // Otherwise their overlap exposes the mesh's triangle draw order.
        float u = dot(world.xz, abs(face.zx));
        // Broad variations in the falling sheet move downwards. No grid,
        // hard vertical lines or bright flecks on the entire face.
        float wash = sin(0.43 * world.y + 2.0 * seconds + 1.3 * sin(u * 1.15));
        float veil = 0.55 + 0.08 * wash + 0.08 * sin(u * 2.05 + 0.36 * wash);
        vec3 sheet = mix(tint.rgb * vec3(0.42, 0.77, 0.94), vec3(0.25, 0.77, 0.97), veil);
        return vec4(sheet * (0.81 + 0.19 * illumination) * exposure + light, 0.61 + 0.15 * veil);
    }

    float speed = min(1.0, length(face.xz));
    float turbulence = clamp((1.0 - face.y) / 0.085, 0.0, 1.0);
    float grazing = 1.0 - abs(eye.y) * inversesqrt(max(0.0001, dot(eye, eye)));
    vec3 color = tint.rgb * (0.33 + 0.67 * illumination) * vec3(0.69, 0.96, 1.09);
    if (speed + turbulence > 0.01) {
        // Opposing components fade out as the current turns. Keeping the
        // wave coordinates in world space avoids stretching at bends.
        vec2 pulse = sin(world.xz * 0.81 - sign(face.xz) * (seconds * 1.33));
        float drift = dot(abs(face.xz), pulse);
        vec3 current = mix(vec3(0.018, 0.46, 0.56), vec3(0.15, 0.75, 0.89), turbulence);
        color = mix(color, current * (0.74 + 0.26 * illumination + 0.075 * drift), speed * 0.75);
    }
    color = color * exposure + light * (0.95 - 0.23 * speed);
    return vec4(color, mix(min(tint.a, 0.64), 0.80, grazing * grazing));
}
#endif

void main() {
#ifdef BIRCH_EMISSION_MRT
    outEmission = vec4(0.0, 0.0, 0.0, vColor.a);
#endif
#ifdef BIRCH_ATMOSPHERE
    if (vDistance < -3.5) { outColor = shadeCloud(vNormal, normalize(-vToEye)); return; }
#endif
#ifndef BIRCH_WEBGL
    if (vDistance < -2.5) {
        float glyph = texture(coverage, vNormal.xy).r;
        if (vNormal.z < -2.5) glyph = smoothstep(0.16, 0.66, glyph);
        outColor = vec4(vColor.rgb, vColor.a * glyph);
#ifdef BIRCH_EMISSION_MRT
        outEmission = vec4(0.0, 0.0, 0.0, outColor.a);
#endif
        return;
    }
#endif
    // Negative distances are the unlit presentation layers, not world geometry.
    if (vDistance < -1.5) {
        outColor = vec4(sceneSky(vNormal), 1.0);
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
        if (limb.x > 0.0) {
            vec3 dir = normalize(vNormal);
            vec4 air = scattering(vWorld + vToEye, dir, 1e6);
            outColor.rgb = mix(highSky(dir), air.rgb, air.a);
        }
#endif
#ifdef BIRCH_EMISSION_MRT
        outEmission = vec4(0.0, 0.0, 0.0, 1.0);
#endif
        return;
    }
    if (vDistance < 0.0) {
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
        float nLen = length(vNormal);
        if (lightingExt.w > 0.5 && nLen > 0.25 && nLen < 0.75) {
            vec3 n = vNormal / nLen;
            vec3 anchor = foregroundAnchor.xyz;
            float openness = 0.5 + 0.5 * n.y;
            vec3 fgAmbient = mix(vec3(0.65, 0.69, 0.76), vec3(0.78, 0.81, 0.83), openness);
            vec3 fgDirect = vec3(0.25, 0.21, 0.15) * max(dot(n, sunDirection), 0.0) * foregroundParams.y;
            if (atSun.a > 0.0) {
                float sunTerm = max(dot(n, atSun.xyz), 0.0) * foregroundParams.y;
                vec3 local = atAmbient.rgb * mix(0.60, 1.0, openness) + atKey.rgb * sunTerm;
                fgAmbient = mix(fgAmbient + fgDirect, displayColor(local), atSun.a);
                fgDirect = vec3(0.0);
            }
            vec3 base = vColor.rgb;
            vec3 lit = base * max(fgAmbient + fgDirect, vec3(foregroundAnchor.w));
            vec3 extra = vec3(0.0);
            bool inVol = volumeMin.w > 0.0 && all(greaterThanEqual(anchor, volumeMin.xyz)) &&
                         all(lessThanEqual(anchor, volumeMax.xyz));
            for (int i = 0; i < int(surfaceParams.z); ++i) {
                if (inVol || lightColor[i].w > 0.0) {
                    vec3 d = lightPosition[i].xyz - anchor;
                    float d2 = dot(d, d);
                    float sup = lightPosition[i].w * lightPosition[i].w;
                    if (lightPosition[i].w > 0.0 && d2 < sup) {
                        float f = 1.0 - d2 / sup;
                        float face = max(0.0, 0.75 * dot(n, d * inversesqrt(max(d2, 0.0001))) + 0.25);
                        extra += lightColor[i].rgb * (f * f * face);
                    }
                }
            }
            for (int i = 0; i < int(lightingExt.x); ++i) {
                vec3 d = dynamicPosition[i].xyz - anchor;
                float d2 = dot(d, d);
                float sup = dynamicPosition[i].w * dynamicPosition[i].w;
                if (dynamicPosition[i].w > 0.0 && d2 < sup) {
                    float f = 1.0 - d2 / sup;
                    float face = max(0.0, 0.75 * dot(n, d * inversesqrt(max(d2, 0.0001))) + 0.25);
                    extra += dynamicColor[i].rgb * (f * f * face);
                }
            }
            extra *= foregroundParams.x;
            if (any(notEqual(extra, vec3(0.0)))) {
                extra = softCapIrradiance(extra, lightingExt.z);
                lit = displayColor(lit * lit + base * base * extra);
            }
            outColor = vec4(clamp(lit, 0.0, 1.0), vColor.a);
            return;
        }
#endif
        outColor = vColor;
#ifdef BIRCH_EMISSION_MRT
        // Bright unlit foreground accents (muzzle flares, glowing weapon optics)
        // feed the emission target; dark opaque frames write 0 and occlude world glow.
        float fgPeak = max(vColor.r, max(vColor.g, vColor.b));
        outEmission = vec4(vColor.rgb * smoothstep(0.55, 0.85, fgPeak), vColor.a);
#endif
        return;
    }

    float fog = clamp(1.0 - exp(-pow(vDistance * 0.0075, 1.55)), 0.0, 0.88);
    vec3 atmosphericFog = horizon;
#ifdef BIRCH_ATMOSPHERE
    atmosphericFog = fogColor(normalize(-vToEye), atSun.a);
#ifndef BIRCH_WEBGL
    if (limb.x > 0.0) {
        vec4 air = scattering(vWorld + vToEye, normalize(-vToEye), length(vToEye));
        atmosphericFog = air.rgb;
        fog = air.a;
    }
    bool interior = volumeMin.w > 0.0 && all(greaterThanEqual(vWorld, volumeMin.xyz)) &&
                    all(lessThanEqual(vWorld, volumeMax.xyz));
    float shelter = 1.0;
    if (interior && surfaceParams.w > 0.0) {
        float u = clamp(15.0 * (vWorld.z - volumeMin.z) / (volumeMax.z - volumeMin.z), 0.0, 15.0);
        int i = min(14, int(u));
        vec2 lip = mix(roof[i].xy, roof[i+1].xy, u - float(i));
        float reach = surfaceParams.w;
        // The same field shades the stream, walls, actors and roof soffit.
        shelter = smoothstep(-0.23 * reach, reach, vWorld.x - lip.x)
                * smoothstep(0.0, 0.65, lip.y - vWorld.y);
        fog *= 1.0 - 0.72 * shelter;
    }
    if (interior && haze.w > 0.0) {
        atmosphericFog = haze.rgb;
        fog = min(0.96, 1.0 - exp(-vDistance * haze.w));
    }
#endif
#endif
    if (vNormal.z < -1.5) {
        // Dynamic emissive triangles are still occluded by world depth.
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
        float emissiveFog = fog * lightingExt.y;
        outColor = vec4(mix(vColor.rgb, atmosphericFog, emissiveFog), vColor.a);
#ifdef BIRCH_EMISSION_MRT
        // Solid emissive cores (a >= 0.99) feed full energy into the bloom pyramid;
        // translucent geometric halo skirts attenuate by alpha^2 so close-up discs
        // do not double-bloom while distant cores stay crisp and consistent.
        float emitWeight = vColor.a >= 0.99 ? 1.0 : vColor.a * vColor.a * 0.55;
        outEmission = vec4(mix(vColor.rgb, vec3(0.0), emissiveFog) * emitWeight, vColor.a);
#endif
#else
        outColor = vec4(mix(vColor.rgb, atmosphericFog, fog), vColor.a);
#endif
        return;
    }
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
    if (surfaceParams.x > 0.0 && vColor.a < 0.998 &&
        (vNormal.y > 0.9 || abs(vNormal.y + 0.75) < 0.03)) {
        vec4 waterTint = movingWater(vWorld, vToEye, vNormal, vColor, interior, shelter);
        outColor = vec4(mix(waterTint.rgb, atmosphericFog, fog), waterTint.a);
        return;
    }
#endif
    // Upward-facing translucent terrain is the liquid surface.
    // Leave room for interpolation error on opaque triangles. Packed liquid
    // alpha is at most 254/255, below this cutoff.
    if (vColor.a < 0.998 && vNormal.y > 0.9) {
        vec4 surface = water(vWorld.xz, vToEye, vColor);
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
        if (graphicsEffects.w > 0.0)
            surface.rgb += portableSurfaceLight(vWorld);
        vec3 dynWater = vec3(0.0);
        for (int i = 0; i < int(lightingExt.x); ++i)
            dynWater += surfaceLight(vWorld, dynamicPosition[i], dynamicColor[i].rgb);
        surface.rgb += softCapIrradiance(dynWater, lightingExt.z * 0.25);
#endif
        outColor = vec4(mix(surface.rgb, atmosphericFog, fog), surface.a);
        return;
    }

    vec3 n = normalize(vNormal + vec3(0.0001));
    float sunlight = max(dot(n, sunDirection), 0.0);
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
    if (graphicsEffects.x > 0.0) sunlight = bandDirect(sunlight);
#endif
#ifdef BIRCH_SUN_SHADOWS
    bool receivesSun = !interior || surfaceParams.w > 0.0;
    if (receivesSun && graphicsEffects.z == 0.0 && sunlight > 0.0)
        sunlight *= directVisibility(n, sunDirection);
#endif
    float openness = 0.5 + 0.5 * n.y;
    vec3 ambient = mix(vec3(0.65, 0.69, 0.76), vec3(0.78, 0.81, 0.83), openness);
    vec3 direct = vec3(0.25, 0.21, 0.15) * sunlight;
    vec3 base = vColor.rgb;
#ifndef BIRCH_WEBGL
    if (vVoxelLayer > 0 && vVoxelLayer < textureSize(voxelTiles, 0).z) {
        // World-aligned projection: one tile per one-third-metre terrain cell.
        // The sampler wraps UVs directly, preserving derivatives across tile seams.
        vec2 uv = (abs(n.y) > .5 ? vWorld.xz : abs(n.x) > .5 ? vWorld.zy : vWorld.xy) * 3.0;
        // The sRGB sampler returns linear RGB. Convert to the vertex tint's
        // space before mixing. The packed normal length carries occlusion,
        // and tile alpha controls how much of the underlying tint survives.
        vec4 texel = texture(voxelTiles, vec3(uv, float(vVoxelLayer)));
        vec3 srgb = mix(texel.rgb * 12.92, 1.055 * pow(max(texel.rgb, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055,
                        greaterThan(texel.rgb, vec3(.0031308)));
        base = mix(base, srgb * length(vNormal), texel.a);
    }
#endif
#ifdef BIRCH_ATMOSPHERE
    if (atSun.a > 0.0) {
        float sunlightAtTime = max(dot(n, atSun.xyz), 0.0);
#ifndef BIRCH_WEBGL
        if (graphicsEffects.x > 0.0) sunlightAtTime = bandDirect(sunlightAtTime);
#endif
#ifdef BIRCH_SUN_SHADOWS
        if (receivesSun && graphicsEffects.z > 0.0 && sunlightAtTime > 0.0)
            sunlightAtTime *= directVisibility(n, atSun.xyz);
#endif
        vec3 local = atAmbient.rgb * mix(0.57, 1.0, openness) +
                     atKey.rgb * sunlightAtTime;
        ambient = mix(ambient + direct, displayColor(local), atSun.a);
        direct = vec3(0.0);
    }
#endif

    // Broad patches on green, upward-facing surfaces: read as land, not a texture grid.
    float green = smoothstep(0.018, 0.12, base.g - max(base.r, base.b)) * max(n.y, 0.0);
    if (green > 0.0) {
        float variation = broadNoise(vWorld.xz * 0.23);
        base *= mix(vec3(1.0), mix(vec3(0.91, 0.95, 0.92), vec3(1.13, 1.10, 0.96), variation), green);
    }
    float grey = dot(base, vec3(0.2126, 0.7152, 0.0722));
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
    if (surfaceStyle.x != 1.10)
        base = clamp(mix(vec3(grey), base, surfaceStyle.x), 0.0, 1.0);
    else
#endif
    base = clamp(mix(vec3(grey), base, 1.10), 0.0, 1.0);
    vec3 lit = base * (ambient + direct);
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
    if (interior) {
        vec3 light = vec3(volumeMax.w);
        for (int i = 0; i < int(surfaceParams.z); ++i)
            light += pointDiffuse(n, lightPosition[i], lightColor[i].rgb, true);
        if (haze.w > 0.0) {
            // Diffuse wrap toward open faces, preserving baked creases.
            light *= 0.82 + 0.18 * openness;
            base = mix(base, vec3(grey), 0.10);
        }
        if (surfaceParams.w > 0.0) {
            vec3 lamps = max(light - vec3(volumeMax.w), vec3(0.0));
            lit *= mix(1.0, sqrt(max(0.0, volumeMax.w)), shelter);
            lit = displayColor(lit * lit + base * base * lamps);
        } else {
            lit = displayColor(base * base * light);
        }
    }
    if (!interior && graphicsEffects.w > 0.0) {
        // Outside the volume, only lamps marked worldSpace contribute.
        // The .w flag is independent of the RGB intensity.
        vec3 extra = vec3(0.0);
        for (int i = 0; i < int(surfaceParams.z); ++i)
            if (lightColor[i].w > 0.0)
                extra += pointDiffuse(n, lightPosition[i], lightColor[i].rgb, false);
        if (any(notEqual(extra, vec3(0.0))))
            lit = displayColor(lit * lit + base * base * extra);
    }
#endif
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
    vec3 dynExtra = vec3(0.0);
    for (int i = 0; i < int(lightingExt.x); ++i)
        dynExtra += pointDiffuse(n, dynamicPosition[i], dynamicColor[i].rgb, true);
    if (spotPosition.w > 0.0) {
        vec3 beam = vWorld - spotPosition.xyz;
        float facing = dot(beam * inversesqrt(max(dot(beam, beam), 0.0001)), spotAxis.xyz);
        dynExtra += pointDiffuse(n, spotPosition, spotColor.rgb, true) *
                    smoothstep(spotAxis.w, spotColor.w, facing);
    }
    if (any(notEqual(dynExtra, vec3(0.0)))) {
        dynExtra = softCapIrradiance(dynExtra, lightingExt.z);
        lit = displayColor(lit * lit + base * base * dynExtra);
    }
#endif
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
    if (any(notEqual(surfaceStyle.yzw, vec3(0.0)))) {
        float brightness = dot(lit, vec3(0.2126, 0.7152, 0.0722));
        float warmth = mix(surfaceStyle.y, surfaceStyle.z, clamp(2.0 * brightness - 0.5, 0.0, 1.0));
        vec3 c = clamp(lit, 0.0, 1.0);
        lit += c * (1.0 - c) * (surfaceStyle.w + warmth * vec3(1.0, -0.2, -1.0));
    }
#endif
    outColor = vec4(mix(lit, atmosphericFog, fog), vColor.a);
}
