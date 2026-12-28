#include <metal_stdlib>
using namespace metal;

// SDL compiles this file at runtime on macOS. The entry points selected by
// nativeBackend and optional_shader in render.cpp mirror the GLSL variants.
// The vertex descriptor expands both packed terrain and full DrawVertex
// records into the same attributes before birch_vertex runs.
struct VertexInput {
    float3 position [[attribute(0)]];
    float4 normal [[attribute(1)]];
    float4 color [[attribute(2)]];
};

// 96 bytes, matching FrameUniforms and GLSL std140.
struct Frame {
    float4x4 vp;
    float4 eye;
    float4 params;
};

struct VertexOutput {
    float4 position [[position]];
    float4 color [[user(locn0)]];
    float3 world [[user(locn1)]];
    float viewDistance [[user(locn2)]];
    float3 normal [[user(locn3)]];
    float3 toEye [[user(locn4)]];
    uint voxelLayer [[user(locn5), flat]];
};

vertex VertexOutput birch_vertex(VertexInput in [[stage_in]],
                                 constant Frame &frame [[buffer(0)]]) {
    VertexOutput out;
    out.position = frame.vp * float4(in.position, 1.0);
    out.color = in.color;
    out.world = in.position;
    out.normal = in.normal.xyz;
    out.voxelLayer = uint(max(0.0, round(-in.normal.w * 127.0)));
    out.toEye = frame.eye.xyz - in.position;
    out.viewDistance = frame.params.x > 0.5 ? -frame.params.x : distance(in.position, frame.eye.xyz) * frame.params.y;
    if (frame.params.x == 1.0 && in.normal.z < -1.5) {
        out.viewDistance = -3.0;
    }
    return out;
}

constant float3 horizon = float3(0.66, 0.82, 0.83);
constant float3 zenith = float3(0.20, 0.49, 0.72);
constant float3 sunDirection = float3(-0.431, 0.861, -0.267);

float lattice(float2 p) {
    float3 q = fract(p.xyx * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

float broadNoise(float2 p) {
    float2 cell = floor(p);
    float2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(lattice(cell), lattice(cell + float2(1, 0)), f.x),
               mix(lattice(cell + float2(0, 1)), lattice(cell + float2(1, 1)), f.x), f.y);
}

float3 sky(float3 ray) {
    float3 d = normalize(ray);
    float height = smoothstep(-0.13, 0.82, d.y);
    float3 blue = mix(horizon, zenith, height);
    float towardSun = clamp(dot(d, sunDirection), 0.0, 1.0);
    float halo = pow(towardSun, 10.0) * 0.23;
    float disk = smoothstep(0.9982, 0.9990, towardSun);
    return mix(blue, float3(1.0, 0.90, 0.65), max(disk, halo));
}

// Match the byte offsets of SceneFragmentUniforms, including the final
// matrix used by birch_shadow_fragment.
struct Atmosphere {
    float4 sun, horizon, zenith, key, ambient;
    float4 volumeMin, volumeMax, lightPosition[8], lightColor[8];
    float4 spotPosition, spotAxis, spotColor;
    float4 dynamicPosition[8], dynamicColor[8];
    float4 haze, surfaceParams, roof[16];
    float4 surfaceStyle, graphicsEffects;
    float4 lightingExt, foregroundAnchor, foregroundParams;
    float4 limb, bank, drift, scatterLow, scatterHigh;
    float4x4 shadowVP;
};

float bandDirect(float light, float strength) {
    return mix(light, floor(light * 4.0 + 0.5) * 0.25, strength);
}

float3 softCapIrradiance(float3 extra, float cap) {
    if (cap <= 0.0) return extra;
    float l = dot(extra, float3(0.2126, 0.7152, 0.0722));
    return l > 0.0001 ? extra * (cap / (cap + l)) : extra;
}

float3 pointDiffuse(float3 position, float3 normal, float4 light, float3 tint,
                    float3 eye, Atmosphere at, bool allowHaze) {
    if (light.w <= 0.0) return float3(0.0);
    float3 delta = light.xyz - position;
    float d2 = dot(delta, delta);
    float support = light.w * light.w;
    if (d2 >= support) return float3(0.0);
    float falloff = 1.0 - d2 / support;
    float facing = dot(normal, delta * rsqrt(max(d2, 0.0001)));
    if (!allowHaze || at.haze.w <= 0.0)
        return tint * falloff * falloff * max(0.0, facing);
    // Low-angle scattering and a short halo in the air around a visible
    // fixture. A light behind a closer fragment contributes no halo.
    float along = dot(delta, eye) / max(0.0001, dot(eye, eye));
    float3 radial = delta - eye * along;
    float radius = min(0.58, 0.062 * light.w);
    float halo = clamp(1.0 - dot(radial, radial) / max(0.0001, radius * radius), 0.0, 1.0);
    halo *= smoothstep(0.0, 0.18, along) * (1.0 - smoothstep(0.73, 0.98, along));
    float diffuse = max(0.0, 0.85 * facing + 0.15);
    return tint * falloff * falloff * (diffuse + 0.24 * halo * halo);
}

float3 displayColor(float3 linearColor) { return sqrt(max(float3(0.0), linearColor)); }

float3 atmosphereColor(float3 d, bool disk, Atmosphere at) {
    float elevation = smoothstep(-0.06, 0.84, d.y);
    float3 linearSky = mix(at.horizon.rgb, at.zenith.rgb, elevation);
    float sunward = max(dot(d.xz, normalize(at.sun.xz)), 0.0);
    float lowSky = 1.0 - smoothstep(0.015, 0.41, abs(d.y));
    linearSky += float3(0.85, 0.25, 0.066) * at.horizon.a * lowSky * pow(sunward, 5.0);
    linearSky += float3(0.092, 0.028, 0.095) * at.zenith.a * lowSky * (0.22 + 0.78 * sunward);
    if (disk) {
        float nearSun = max(dot(d, at.sun.xyz), 0.0);
        float visibility = at.key.a * smoothstep(-0.025, -0.002, d.y);
        float diskCore = smoothstep(0.99972, 0.99991, nearSun) * visibility;
        float corona = pow(nearSun, 27.0) * at.key.a * 0.10;
        float3 diskTint = mix(float3(1.0, 0.49, 0.15), float3(1.0, 0.92, 0.76),
                              smoothstep(0.05, 0.58, at.sun.y));
        linearSky = mix(linearSky + diskTint * corona, diskTint, diskCore);
    }
    return displayColor(clamp(linearSky, 0.0, 1.0));
}

float3 sceneSky(float3 ray, Atmosphere at) {
    const float3 legacy = sky(ray);
    return at.sun.a > 0.0 ? mix(legacy, atmosphereColor(normalize(ray), true, at), at.sun.a)
                          : legacy;
}

float4 shadeCloud(VertexOutput in, Atmosphere at) {
    float3 n = normalize(in.normal);
    float3 shade = float3(0.79 + 0.13 * (n.y * 0.5 + 0.5) +
                          0.10 * max(0.0, dot(n, sunDirection)));
    if (at.sun.a > 0.0) {
        float illumination = 0.26 + 0.72 * max(0.0, dot(n, at.sun.xyz));
        float3 light = at.ambient.rgb * (0.94 + 0.12 * n.y) + at.key.rgb * illumination;
        const float3 ray = normalize(-in.toEye);
        light += float3(0.25, 0.073, 0.028) * at.horizon.a *
                 pow(max(dot(ray.xz, normalize(at.sun.xz)), 0.0), 3.0);
        shade = mix(shade, displayColor(light), at.sun.a);
    }
    return float4(in.color.rgb * shade, in.color.a);
}

float4 water(float2 p, float3 toEye, float4 tint, Atmosphere at) {
    float3 normal = normalize(float3(0.023 * cos(dot(p, float2(4.2, 2.8))), 1.0,
                                     0.019 * cos(dot(p, float2(-1.9, 5.5)))));
    float3 view = normalize(toEye);
    float grazing = 1.0 - clamp(abs(dot(view, normal)), 0.0, 1.0);
    float reflection = (view.y >= 0.0 ? 0.10 : 0.035) + 0.66 * pow(grazing, 4.0);
    float3 reflected = sceneSky(reflect(-view, normal), at);
    float3 color = tint.rgb * float3(0.85, 0.91, 0.95);
    if (at.sun.a > 0.0) {
        color *= mix(float3(1.0), displayColor(at.ambient.rgb * 1.18 + at.key.rgb * 0.15), at.sun.a);
        const float3 linearMix = displayColor(mix(color * color, reflected * reflected, reflection));
        return float4(mix(mix(color, reflected, reflection), linearMix, at.sun.a),
                      mix(tint.a, 0.91, reflection));
    }
    return float4(mix(color, reflected, reflection), mix(tint.a, 0.91, reflection));
}

// The liquid receives a soft pool of local light, independent of the view.
// Never project a highlight or an image of a luminous feature onto it.
float3 surfaceLight(float3 world, float4 lamp, float3 tint) {
    float3 d = lamp.xyz - world;
    float d2 = dot(d, d);
    if (lamp.w <= 0.0 || d2 >= lamp.w * lamp.w) return float3(0.0);
    float energy = 1.0 - d2 / (lamp.w * lamp.w);
    return tint * (0.11 * energy * energy);
}

float3 portableSurfaceLight(float3 world, Atmosphere at) {
    float3 light = float3(0.0);
    for (int i = 0; i < int(at.surfaceParams.z); ++i)
        if (at.lightColor[i].w > 0.0)
            light += surfaceLight(world, at.lightPosition[i], at.lightColor[i].rgb);
    return light;
}

float4 movingWater(float3 world, float3 eye, float3 face, float4 tint, bool interior, float shelter, Atmosphere at) {
    float seconds = at.surfaceParams.y;
    bool curtain = face.y < 0.0;
    float3 light = float3(0.0);
    if (interior)
        for (int i = 0; i < int(at.surfaceParams.z); ++i)
            light += surfaceLight(world, at.lightPosition[i], at.lightColor[i].rgb);
    if (!interior && at.graphicsEffects.w > 0.0)
        light += portableSurfaceLight(world, at);
    float3 dynLight = float3(0.0);
    for (int i = 0; i < int(at.lightingExt.x); ++i)
        dynLight += surfaceLight(world, at.dynamicPosition[i], at.dynamicColor[i].rgb);
    if (at.spotPosition.w > 0.0) {
        float3 beam = world - at.spotPosition.xyz;
        float facing = dot(beam * rsqrt(max(0.0001, dot(beam, beam))), at.spotAxis.xyz);
        dynLight += surfaceLight(world, at.spotPosition, at.spotColor.rgb) *
                    smoothstep(at.spotAxis.w, at.spotColor.w, facing);
    }
    light += softCapIrradiance(dynLight, at.lightingExt.z * 0.25);
    float day = mix(1.0, at.ambient.w, at.sun.a);
    float illumination = interior ? sqrt(max(0.0, at.volumeMax.w)) : mix(0.32, 1.0, day);
    // The current is pigment, not an emitter. At night the outdoor
    // atmosphere attenuates the entire base, including the bright crest.
    float3 exposure = interior ? float3(1.0) :
        mix(displayColor(at.ambient.rgb * 1.18 + at.key.rgb * 0.15), float3(1.0), day);
    if (interior && at.surfaceParams.w > 0.0) {
        illumination = mix(0.32, 1.0, day);
        exposure = mix(displayColor(at.ambient.rgb * 1.18 + at.key.rgb * 0.15), float3(1.0), day)
                 * mix(1.0, sqrt(max(0.0, at.volumeMax.w)), shelter);
    }
    if (curtain) {
        // Opposite faces of a translucent sheet must share a phase.
        // Otherwise their overlap exposes the mesh's triangle draw order.
        float u = dot(world.xz, abs(face.zx));
        // Broad variations in the falling sheet move downwards. No grid,
        // hard vertical lines or bright flecks on the entire face.
        float wash = sin(0.43 * world.y + 2.0 * seconds + 1.3 * sin(u * 1.15));
        float veil = 0.55 + 0.08 * wash + 0.08 * sin(u * 2.05 + 0.36 * wash);
        float3 sheet = mix(tint.rgb * float3(0.42, 0.77, 0.94), float3(0.25, 0.77, 0.97), veil);
        return float4(sheet * (0.81 + 0.19 * illumination) * exposure + light, 0.61 + 0.15 * veil);
    }

    float speed = min(1.0, length(face.xz));
    float turbulence = clamp((1.0 - face.y) / 0.085, 0.0, 1.0);
    float grazing = 1.0 - abs(eye.y) * rsqrt(max(0.0001, dot(eye, eye)));
    float3 color = tint.rgb * (0.33 + 0.67 * illumination) * float3(0.69, 0.96, 1.09);
    if (speed + turbulence > 0.01) {
        // Opposing components fade out as the current turns. Keeping the
        // wave coordinates in world space avoids stretching at bends.
        float2 pulse = sin(world.xz * 0.81 - sign(face.xz) * (seconds * 1.33));
        float drift = dot(abs(face.xz), pulse);
        float3 current = mix(float3(0.018, 0.46, 0.56), float3(0.15, 0.75, 0.89), turbulence);
        color = mix(color, current * (0.74 + 0.26 * illumination + 0.075 * drift), speed * 0.75);
    }
    color = color * exposure + light * (0.95 - 0.23 * speed);
    return float4(color, mix(min(tint.a, 0.64), 0.80, grazing * grazing));
}

float4 shadeScene(VertexOutput in, texture2d<float> uiAtlas, sampler uiSampler,
                  texture2d_array<float> voxelTiles, sampler voxelSampler, Atmosphere at,
                  float legacyVisibility = 1.0, float atmosphereVisibility = 1.0) {
    if (in.viewDistance < -3.5) { return shadeCloud(in, at); }
    if (in.viewDistance < -2.5) {
        float glyph = uiAtlas.sample(uiSampler, in.normal.xy).r;
        if (in.normal.z < -2.5) glyph = smoothstep(0.16f, 0.66f, glyph);
        return float4(in.color.rgb, in.color.a * glyph);
    }
    if (in.viewDistance < -1.5) { return float4(sceneSky(in.normal, at), 1.0); }
    if (in.viewDistance < 0.0) {
        float nLen = length(in.normal);
        if (at.lightingExt.w > 0.5 && nLen > 0.25 && nLen < 0.75) {
            float3 n = in.normal / nLen;
            float3 anchor = at.foregroundAnchor.xyz;
            float openness = 0.5 + 0.5 * n.y;
            float3 fgAmbient = mix(float3(0.65, 0.69, 0.76), float3(0.78, 0.81, 0.83), openness);
            float3 fgDirect = float3(0.25, 0.21, 0.15) * max(dot(n, sunDirection), 0.0) * at.foregroundParams.y;
            if (at.sun.a > 0.0) {
                float sunTerm = max(dot(n, at.sun.xyz), 0.0) * at.foregroundParams.y;
                float3 local = at.ambient.rgb * mix(0.60, 1.0, openness) + at.key.rgb * sunTerm;
                fgAmbient = mix(fgAmbient + fgDirect, displayColor(local), at.sun.a);
                fgDirect = float3(0.0);
            }
            float3 base = in.color.rgb;
            float3 lit = base * max(fgAmbient + fgDirect, float3(at.foregroundAnchor.w));
            float3 extra = float3(0.0);
            bool inVol = at.volumeMin.w > 0.0 && all(anchor >= at.volumeMin.xyz) &&
                         all(anchor <= at.volumeMax.xyz);
            for (int i = 0; i < int(at.surfaceParams.z); ++i) {
                if (inVol || at.lightColor[i].w > 0.0) {
                    float3 d = at.lightPosition[i].xyz - anchor;
                    float d2 = dot(d, d);
                    float sup = at.lightPosition[i].w * at.lightPosition[i].w;
                    if (at.lightPosition[i].w > 0.0 && d2 < sup) {
                        float f = 1.0 - d2 / sup;
                        float face = max(0.0, 0.75 * dot(n, d * rsqrt(max(d2, 0.0001))) + 0.25);
                        extra += at.lightColor[i].rgb * (f * f * face);
                    }
                }
            }
            for (int i = 0; i < int(at.lightingExt.x); ++i) {
                float3 d = at.dynamicPosition[i].xyz - anchor;
                float d2 = dot(d, d);
                float sup = at.dynamicPosition[i].w * at.dynamicPosition[i].w;
                if (at.dynamicPosition[i].w > 0.0 && d2 < sup) {
                    float f = 1.0 - d2 / sup;
                    float face = max(0.0, 0.75 * dot(n, d * rsqrt(max(d2, 0.0001))) + 0.25);
                    extra += at.dynamicColor[i].rgb * (f * f * face);
                }
            }
            extra *= at.foregroundParams.x;
            if (any(extra != float3(0.0))) {
                extra = softCapIrradiance(extra, at.lightingExt.z);
                lit = displayColor(lit * lit + base * base * extra);
            }
            return float4(clamp(lit, 0.0, 1.0), in.color.a);
        }
        return in.color;
    }
    float fog = clamp(1.0 - exp(-pow(in.viewDistance * 0.0075, 1.55)), 0.0, 0.88);
    float3 fogTint = at.sun.a > 0.0
        ? mix(horizon, atmosphereColor(normalize(-in.toEye), false, at), at.sun.a) : horizon;
    bool interior = at.volumeMin.w > 0.0 && all(in.world >= at.volumeMin.xyz) &&
                    all(in.world <= at.volumeMax.xyz);
    float shelter = 1.0;
    if (interior && at.surfaceParams.w > 0.0) {
        float u = clamp(15.0 * (in.world.z - at.volumeMin.z) / (at.volumeMax.z - at.volumeMin.z), 0.0, 15.0);
        int i = min(14, int(u));
        float2 lip = mix(at.roof[i].xy, at.roof[i+1].xy, u - float(i));
        float reach = at.surfaceParams.w;
        // The same field shades the stream, walls, actors and roof soffit.
        shelter = smoothstep(-0.23 * reach, reach, in.world.x - lip.x)
                * smoothstep(0.0, 0.65, lip.y - in.world.y);
        fog *= 1.0 - 0.72 * shelter;
    }
    if (interior && at.haze.w > 0.0) {
        fogTint = at.haze.rgb;
        fog = min(0.96, 1.0 - exp(-in.viewDistance * at.haze.w));
    }
    if (in.normal.z < -1.5) {
        return float4(mix(in.color.rgb, fogTint, fog * at.lightingExt.y), in.color.a);
    }
    if (at.surfaceParams.x > 0.0 && in.color.a < 0.998 &&
        (in.normal.y > 0.9 || abs(in.normal.y + 0.75) < 0.03)) {
        float4 waterTint = movingWater(in.world, in.toEye, in.normal, in.color, interior, shelter, at);
        return float4(mix(waterTint.rgb, fogTint, fog), waterTint.a);
    }
    // Match the GLSL cutoff: opaque interpolants can round below one.
    if (in.color.a < 0.998 && in.normal.y > 0.9) {
        float4 surface = water(in.world.xz, in.toEye, in.color, at);
        if (at.graphicsEffects.w > 0.0)
            surface.rgb += portableSurfaceLight(in.world, at);
        float3 dynWater = float3(0.0);
        for (int i = 0; i < int(at.lightingExt.x); ++i)
            dynWater += surfaceLight(in.world, at.dynamicPosition[i], at.dynamicColor[i].rgb);
        surface.rgb += softCapIrradiance(dynWater, at.lightingExt.z * 0.25);
        return float4(mix(surface.rgb, fogTint, fog), surface.a);
    }
    float3 n = normalize(in.normal + float3(0.0001));
    float sunlight = max(dot(n, sunDirection), 0.0);
    if (at.graphicsEffects.x > 0.0) sunlight = bandDirect(sunlight, at.graphicsEffects.x);
    sunlight *= legacyVisibility;
    float openness = 0.5 + 0.5 * n.y;
    float3 ambient = mix(float3(0.65, 0.69, 0.76), float3(0.78, 0.81, 0.83), openness);
    float3 direct = float3(0.25, 0.21, 0.15) * sunlight;
    if (at.sun.a > 0.0) {
        float sunlightAtTime = max(dot(n, at.sun.xyz), 0.0);
        if (at.graphicsEffects.x > 0.0)
            sunlightAtTime = bandDirect(sunlightAtTime, at.graphicsEffects.x);
        sunlightAtTime *= atmosphereVisibility;
        const float3 local = at.ambient.rgb * mix(0.57, 1.0, openness) +
                             at.key.rgb * sunlightAtTime;
        ambient = mix(ambient + direct, displayColor(local), at.sun.a);
        direct = float3(0.0);
    }
    float3 base = in.color.rgb;
    if (in.voxelLayer > 0u && in.voxelLayer < voxelTiles.get_array_size()) {
        float2 uv = (abs(n.y) > .5 ? in.world.xz : abs(n.x) > .5 ? in.world.zy : in.world.xy) * 3.0;
        float4 texel = voxelTiles.sample(voxelSampler, uv, in.voxelLayer);
        float3 srgb = select(texel.rgb * 12.92, 1.055 * pow(max(texel.rgb, float3(0.0)), float3(1.0 / 2.4)) - .055,
                             texel.rgb > float3(.0031308));
        base = mix(base, srgb * length(in.normal), texel.a);
    }
    float green = smoothstep(0.018, 0.12, base.g - max(base.r, base.b)) * max(n.y, 0.0);
    if (green > 0.0) {
        float variation = broadNoise(in.world.xz * 0.23);
        base *= mix(float3(1.0), mix(float3(0.91, 0.95, 0.92), float3(1.13, 1.10, 0.96), variation), green);
    }
    float grey = dot(base, float3(0.2126, 0.7152, 0.0722));
    if (at.surfaceStyle.x != 1.10)
        base = clamp(mix(float3(grey), base, at.surfaceStyle.x), 0.0, 1.0);
    else
        base = clamp(mix(float3(grey), base, 1.10), 0.0, 1.0);
    float3 lit = base * (ambient + direct);
    if (interior) {
        float3 light = float3(at.volumeMax.w);
        for (int i = 0; i < int(at.surfaceParams.z); ++i)
            light += pointDiffuse(in.world, n, at.lightPosition[i], at.lightColor[i].rgb, in.toEye, at, true);
        if (at.haze.w > 0.0) {
            light *= 0.82 + 0.18 * openness;
            base = mix(base, float3(grey), 0.10);
        }
        if (at.surfaceParams.w > 0.0) {
            float3 lamps = max(light - float3(at.volumeMax.w), float3(0.0));
            lit *= mix(1.0, sqrt(max(0.0, at.volumeMax.w)), shelter);
            lit = displayColor(lit * lit + base * base * lamps);
        } else {
            lit = displayColor(base * base * light);
        }
    }
    if (!interior && at.graphicsEffects.w > 0.0) {
        float3 extra = float3(0.0);
        for (int i = 0; i < int(at.surfaceParams.z); ++i)
            if (at.lightColor[i].w > 0.0)
                extra += pointDiffuse(in.world, n, at.lightPosition[i], at.lightColor[i].rgb, in.toEye, at, false);
        if (any(extra != float3(0.0)))
            lit = displayColor(lit * lit + base * base * extra);
    }
    float3 dynExtra = float3(0.0);
    for (int i = 0; i < int(at.lightingExt.x); ++i)
        dynExtra += pointDiffuse(in.world, n, at.dynamicPosition[i], at.dynamicColor[i].rgb, in.toEye, at, true);
    if (at.spotPosition.w > 0.0) {
        float3 beam = in.world - at.spotPosition.xyz;
        float facing = dot(beam * rsqrt(max(dot(beam, beam), 0.0001)), at.spotAxis.xyz);
        dynExtra += pointDiffuse(in.world, n, at.spotPosition, at.spotColor.rgb, in.toEye, at, true) *
                    smoothstep(at.spotAxis.w, at.spotColor.w, facing);
    }
    if (any(dynExtra != float3(0.0))) {
        dynExtra = softCapIrradiance(dynExtra, at.lightingExt.z);
        lit = displayColor(lit * lit + base * base * dynExtra);
    }
    if (any(at.surfaceStyle.yzw != float3(0.0))) {
        float brightness = dot(lit, float3(0.2126, 0.7152, 0.0722));
        float warmth = mix(at.surfaceStyle.y, at.surfaceStyle.z, clamp(2.0 * brightness - 0.5, 0.0, 1.0));
        float3 c = clamp(lit, 0.0, 1.0);
        lit += c * (1.0 - c) * (at.surfaceStyle.w + warmth * float3(1.0, -0.2, -1.0));
    }
    return float4(mix(lit, fogTint, fog), in.color.a);
}

fragment float4 birch_fragment(VertexOutput in [[stage_in]], texture2d<float> uiAtlas [[texture(0)]],
                               sampler uiSampler [[sampler(0)]],
                               texture2d_array<float> voxelTiles [[texture(1)]],
                               sampler voxelSampler [[sampler(1)]]) [[color(0)]] {
    Atmosphere current{};
    current.surfaceStyle.x = 1.10;
    current.lightingExt.y = 1.0;
    return shadeScene(in, uiAtlas, uiSampler, voxelTiles, voxelSampler, current);
}

fragment float4 birch_weather_fragment(VertexOutput in [[stage_in]],
                                       texture2d<float> uiAtlas [[texture(0)]],
                                       sampler uiSampler [[sampler(0)]],
                                       texture2d_array<float> voxelTiles [[texture(1)]],
                                       sampler voxelSampler [[sampler(1)]],
                                       constant Atmosphere &at [[buffer(0)]]) [[color(0)]] {
    return shadeScene(in, uiAtlas, uiSampler, voxelTiles, voxelSampler, at);
}

float directVisibility(float3 world, float3 normal, float3 sun, constant Atmosphere &at,
                       depth2d<float> shadowDepth, sampler compareDepth) {
    float light = max(0.0, dot(normal, sun));
    if (light <= 0.0) return 1.0;
    float texelScale = 1024.0 / float(shadowDepth.get_width());
    float3 ndc = (at.shadowVP * float4(world + normal * (0.04 * texelScale), 1.0)).xyz;
    float edge = max(abs(ndc.x), abs(ndc.y));
    if (edge >= 1.0 || ndc.z <= 0.0 || ndc.z >= 1.0) return 1.0;
    float fade = (1.0 - smoothstep(0.78, 1.0, edge)) * smoothstep(0.0, 0.06, ndc.z) *
                 (1.0 - smoothstep(0.94, 1.0, ndc.z));
    float2 uv = ndc.xy * float2(0.5, -0.5) + 0.5;
    float2 stepSize = 0.85 / float2(shadowDepth.get_width(), shadowDepth.get_height());
    float z = ndc.z - texelScale * (0.00025 + 0.00060 * (1.0 - light));
    float visibility = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            visibility += shadowDepth.sample_compare(compareDepth, uv + float2(x,y) * stepSize, z);
    return mix(1.0, visibility / 9.0, at.graphicsEffects.y * fade);
}

fragment float4 birch_shadow_fragment(VertexOutput in [[stage_in]],
                                       texture2d<float> uiAtlas [[texture(0)]],
                                       texture2d_array<float> voxelTiles [[texture(1)]],
                                       depth2d<float> shadowDepth [[texture(2)]],
                                       sampler uiSampler [[sampler(0)]],
                                       sampler voxelSampler [[sampler(1)]],
                                       sampler compareDepth [[sampler(2)]],
                                       constant Atmosphere &at [[buffer(0)]]) {
    float legacy = 1.0, weather = 1.0;
    bool enclosed = at.volumeMin.w > 0.0 && at.surfaceParams.w <= 0.0 &&
                    all(in.world >= at.volumeMin.xyz) && all(in.world <= at.volumeMax.xyz);
    bool specialWater = in.color.a < 0.998 && (in.normal.y > 0.9 ||
                        (at.surfaceParams.x > 0.0 && abs(in.normal.y + 0.75) < 0.03));
    if (in.viewDistance >= 0.0 && in.normal.z >= -1.5 && !enclosed && !specialWater) {
        float3 n = normalize(in.normal + float3(0.0001));
        if (at.graphicsEffects.z > 0.0)
            weather = directVisibility(in.world, n, at.sun.xyz, at, shadowDepth, compareDepth);
        else
            legacy = directVisibility(in.world, n, sunDirection, at, shadowDepth, compareDepth);
    }
    return shadeScene(in, uiAtlas, uiSampler, voxelTiles, voxelSampler, at, legacy, weather);
}

struct SceneMrtOutput {
    float4 color [[color(0)]];
    float4 emission [[color(1)]];
};

float4 computeEmission(VertexOutput in, Atmosphere at) {
    if (in.viewDistance < -1.5) return float4(0.0, 0.0, 0.0, in.color.a);
    if (in.viewDistance < 0.0) {
        float nLen = length(in.normal);
        if (at.lightingExt.w > 0.5 && nLen > 0.25 && nLen < 0.75)
            return float4(0.0, 0.0, 0.0, in.color.a);
        float fgPeak = max(in.color.r, max(in.color.g, in.color.b));
        return float4(in.color.rgb * smoothstep(0.55, 0.85, fgPeak), in.color.a);
    }
    if (in.normal.z < -1.5) {
        float fog = clamp(1.0 - exp(-pow(in.viewDistance * 0.0075, 1.55)), 0.0, 0.88);
        bool interior = at.volumeMin.w > 0.0 && all(in.world >= at.volumeMin.xyz) &&
                        all(in.world <= at.volumeMax.xyz);
        if (interior && at.surfaceParams.w > 0.0) {
            float u = clamp(15.0 * (in.world.z - at.volumeMin.z) / (at.volumeMax.z - at.volumeMin.z), 0.0, 15.0);
            int i = min(14, int(u));
            float2 lip = mix(at.roof[i].xy, at.roof[i+1].xy, u - float(i));
            float reach = at.surfaceParams.w;
            float shelter = smoothstep(-0.23 * reach, reach, in.world.x - lip.x)
                          * smoothstep(0.0, 0.65, lip.y - in.world.y);
            fog *= 1.0 - 0.72 * shelter;
        }
        if (interior && at.haze.w > 0.0)
            fog = min(0.96, 1.0 - exp(-in.viewDistance * at.haze.w));
        float emitWeight = in.color.a >= 0.99 ? 1.0 : in.color.a * in.color.a * 0.55;
        return float4(mix(in.color.rgb, float3(0.0), fog * at.lightingExt.y) * emitWeight, in.color.a);
    }
    return float4(0.0, 0.0, 0.0, in.color.a);
}

fragment SceneMrtOutput birch_mrt_fragment(VertexOutput in [[stage_in]],
                                           texture2d<float> uiAtlas [[texture(0)]],
                                           sampler uiSampler [[sampler(0)]],
                                           texture2d_array<float> voxelTiles [[texture(1)]],
                                           sampler voxelSampler [[sampler(1)]],
                                           constant Atmosphere &at [[buffer(0)]]) {
    return {shadeScene(in, uiAtlas, uiSampler, voxelTiles, voxelSampler, at),
            computeEmission(in, at)};
}

fragment SceneMrtOutput birch_shadow_mrt_fragment(VertexOutput in [[stage_in]],
                                                  texture2d<float> uiAtlas [[texture(0)]],
                                                  texture2d_array<float> voxelTiles [[texture(1)]],
                                                  depth2d<float> shadowDepth [[texture(2)]],
                                                  sampler uiSampler [[sampler(0)]],
                                                  sampler voxelSampler [[sampler(1)]],
                                                  sampler compareDepth [[sampler(2)]],
                                                  constant Atmosphere &at [[buffer(0)]]) {
    float legacy = 1.0, weather = 1.0;
    bool enclosed = at.volumeMin.w > 0.0 && at.surfaceParams.w <= 0.0 &&
                    all(in.world >= at.volumeMin.xyz) && all(in.world <= at.volumeMax.xyz);
    bool specialWater = in.color.a < 0.998 && (in.normal.y > 0.9 ||
                        (at.surfaceParams.x > 0.0 && abs(in.normal.y + 0.75) < 0.03));
    if (in.viewDistance >= 0.0 && in.normal.z >= -1.5 && !enclosed && !specialWater) {
        float3 n = normalize(in.normal + float3(0.0001));
        if (at.graphicsEffects.z > 0.0)
            weather = directVisibility(in.world, n, at.sun.xyz, at, shadowDepth, compareDepth);
        else
            legacy = directVisibility(in.world, n, sunDirection, at, shadowDepth, compareDepth);
    }
    return {shadeScene(in, uiAtlas, uiSampler, voxelTiles, voxelSampler, at, legacy, weather),
            computeEmission(in, at)};
}

// Post-processing mirrors graphics.vert and graphics.frag. The color entry
// handles operations 0 through 3. The depth entry has a second texture for
// distance blur (2) and outlines (4). Both receive settings in buffer 0.
struct FilterVertex {
    float4 position [[position]];
    float2 uv;
};

vertex FilterVertex birch_filter_vertex(uint index [[vertex_id]]) {
    float2 uv = float2((index << 1) & 2, index & 2);
    return {float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0), uv};
}

float3 filterSeed(texture2d<float> image, uint2 p, bool glow, bool chromaAware) {
    uint2 size = uint2(image.get_width(), image.get_height());
    float3 c = image.read(min(p, size - 1)).rgb;
    if (!glow) return c;
    float luma = dot(c, float3(0.2126, 0.7152, 0.0722));
    if (chromaAware) {
        float hi = max(c.r, max(c.g, c.b));
        float lo = min(c.r, min(c.g, c.b));
        float sat = hi > 0.0001 ? (hi - lo) / hi : 0.0;
        float gate = max(smoothstep(0.92, 0.99, luma),
                         smoothstep(0.85, 0.98, hi) * smoothstep(0.45, 0.75, sat));
        return c * gate;
    }
    return c * smoothstep(0.69, 0.89, luma);
}

float filterDepth(depth2d<float> depth, sampler nearest, int2 p, float farPlane) {
    int2 size = int2(depth.get_width(), depth.get_height());
    float2 uv = (float2(clamp(p, int2(0), size - 1)) + 0.5) / float2(size);
    float z = depth.sample(nearest, uv);
    const float nearPlane = 0.07;
    return nearPlane / max(nearPlane / farPlane, (1.0 - z) + z * nearPlane / farPlane);
}

float axialDepth(depth2d<float> depth, sampler nearest, int2 p, float farPlane, int stepSize,
                 bool closest) {
    float a = filterDepth(depth, nearest, p + int2(stepSize, 0), farPlane);
    float b = filterDepth(depth, nearest, p - int2(stepSize, 0), farPlane);
    float c = filterDepth(depth, nearest, p + int2(0, stepSize), farPlane);
    float d = filterDepth(depth, nearest, p - int2(0, stepSize), farPlane);
    return closest ? min(min(a, b), min(c, d)) : max(max(a, b), max(c, d));
}

fragment float4 birch_filter_fragment(FilterVertex in [[stage_in]],
                                      texture2d<float> image [[texture(0)]],
                                      sampler linear [[sampler(0)]],
                                      constant float4 &settings [[buffer(0)]]) {
    int op = int(settings.x);
    if (op == 0) {
        uint2 p = uint2(in.position.xy) * 2;
        bool glow = settings.y > 0.0;
        bool chroma = settings.z > 0.5;
        return float4(0.25 * (filterSeed(image, p, glow, chroma) + filterSeed(image, p + uint2(1,0), glow, chroma) +
                              filterSeed(image, p + uint2(0,1), glow, chroma) +
                              filterSeed(image, p + uint2(1,1), glow, chroma)), 1.0);
    }
    if (op == 1) {
        float2 d = settings.y / float2(image.get_width(), image.get_height());
        float3 axial = image.sample(linear, in.uv + float2(d.x, 0)).rgb +
                       image.sample(linear, in.uv + float2(-d.x, 0)).rgb +
                       image.sample(linear, in.uv + float2(0, d.y)).rgb +
                       image.sample(linear, in.uv + float2(0, -d.y)).rgb;
        float3 diagonal = image.sample(linear, in.uv + d).rgb + image.sample(linear, in.uv - d).rgb +
                          image.sample(linear, in.uv + float2(d.x, -d.y)).rgb +
                          image.sample(linear, in.uv + float2(-d.x, d.y)).rgb;
        float gain = settings.z > 0.0 ? settings.z : 1.0;
        return float4(gain * (4.0 * image.sample(linear, in.uv).rgb + 2.0 * axial + diagonal) / 16.0, 1.0);
    }
    if (op == 6) {
        float t = (in.position.x - settings.z) / settings.w;
        return float4(image.sample(linear, in.uv).rgb, 1.0 - smoothstep(0.0, 1.0, t));
    }
    if (op == 2)
        return float4(image.sample(linear, in.uv).rgb, settings.y);
    return float4(clamp(1.6 * settings.y * image.sample(linear, in.uv).rgb, 0.0, 1.0), 1.0);
}

// Reconstruct view-space offsets (screen Y down, positive Z forward).
// Use the nearer depth difference on each axis so an edge across open
// space does not tilt the receiving plane toward an unrelated surface.
float3 tangentAt(depth2d<float> depth, sampler nearest, float farPlane, int2 p, int2 axis, float z, float3 ray, float focal) {
    float a = filterDepth(depth, nearest, p + axis, farPlane), b = filterDepth(depth, nearest, p - axis, farPlane);
    bool positive = abs(a - z) <= abs(b - z);
    float sampleZ = positive ? a : b;
    return float3(float2(axis) * (sampleZ / focal), 0.0) + ray * (positive ? a - z : z - b);
}

float contactAO(depth2d<float> depth, sampler nearest, int2 p, float z, float focal, float farPlane) {
    int2 size = int2(depth.get_width(), depth.get_height());
    // Zero-depth foreground, clear sky and distant haze neither receive
    // nor project a dark outline. Ignore samples beyond the screen.
    if (z < 0.08 || z >= min(55.0, farPlane * 0.999) ||
        p.x < 1 || p.y < 1 || p.x >= size.x - 1 || p.y >= size.y - 1) return 0.0;
    float3 ray = float3((float2(p) + 0.5 - 0.5 * float2(size)) / focal, 1.0);
    float3 dx = tangentAt(depth, nearest, farPlane, p, int2(1,0), z, ray, focal);
    float3 dy = tangentAt(depth, nearest, farPlane, p, int2(0,1), z, ray, focal);
    float3 n = normalize(cross(dy, dx));
    // A fixed spiral avoids frame noise. Cap the footprint close to the
    // lens and reject samples outside a sphere of radius 85 cm.
    float radius = clamp(0.85 * focal / z, 2.0, 36.0);
    float2 axis = float2(1.0, 0.0);
    float sum = 0.0;
    for (int i = 0; i < 16; ++i) {
        int2 offset = int2(round(axis * (1.0 + (radius - 1.0) * (float(i) / 16.0))));
        axis = float2(-0.73737 * axis.x - 0.67549 * axis.y, 0.67549 * axis.x - 0.73737 * axis.y);
        int2 q = p + offset;
        if (q.x < 0 || q.y < 0 || q.x >= size.x || q.y >= size.y) continue;
        float d = filterDepth(depth, nearest, q, farPlane);
        if (d < 0.08 || d >= farPlane * 0.999) continue;
        float3 delta = float3(float2(offset) * (d / focal), 0.0) + ray * (d - z);
        float d2 = dot(delta, delta);
        float cosine = (dot(n, delta) - 0.004) * rsqrt(max(d2, 0.00001));
        sum += max(0.0, cosine - 0.08) * max(0.0, 1.0 - d2 / (0.85 * 0.85));
    }
    return min(0.42, sum * (1.65 / 16.0)) * (1.0 - smoothstep(30.0, 55.0, z));
}

fragment float4 birch_filter_depth_fragment(FilterVertex in [[stage_in]],
                                            texture2d<float> image [[texture(0)]],
                                            depth2d<float> depth [[texture(1)]],
                                            sampler linear [[sampler(0)]], sampler nearest [[sampler(1)]],
                                            constant float4 &settings [[buffer(0)]]) {
    if (int(settings.x) == 2) {
        float soft = settings.y;
        if (settings.z > 0.0) {
            int2 p = int2(in.position.xy);
            float z = filterDepth(depth, nearest, p, settings.w);
            if (z < settings.w * 0.999) {
                float focus = smoothstep(12.0, 60.0, z);
                float near = min(axialDepth(depth, nearest, p, settings.w, 4, true),
                                 axialDepth(depth, nearest, p, settings.w, 9, true));
                focus *= smoothstep(0.6, 0.9, near / z);
                soft = mix(soft, 1.0, settings.z * focus);
            }
        }
        return float4(image.sample(linear, in.uv).rgb, soft);
    }
    int2 p = int2(in.position.xy);
    float z = filterDepth(depth, nearest, p, settings.w);
    if (int(settings.x) == 5)
        return float4(0.0, 0.0, 0.0, settings.y * contactAO(depth, nearest, p, z, settings.z, settings.w));
    float edge = (axialDepth(depth, nearest, p, settings.w, 1, false) - z) / max(z, 0.01);
    float ink = z < 0.08 ? 0.0 : 0.68 * settings.y * smoothstep(0.025, 0.10, edge);
    return float4(0.018, 0.025, 0.037, ink);
}

// Keep the caster and occluder tests in sync with graphics_depth.frag.
fragment void birch_depth_fragment(VertexOutput in [[stage_in]]) {
    if (in.color.a < 0.998 || (in.viewDistance >= 0.0 && in.normal.z < -1.5))
        discard_fragment();
}
