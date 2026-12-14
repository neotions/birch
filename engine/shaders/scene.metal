#include <metal_stdlib>
using namespace metal;

// Keep this shader equivalent to scene.vert/scene.frag. SDL compiles the source
// at runtime on macOS. DrawVertex uses the pipeline's packed vertex descriptor.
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

struct Atmosphere {
    float4 sun, horizon, zenith, key, ambient;
    float4 volumeMin, volumeMax, lightPosition[8], lightColor[8];
    float4 spotPosition, spotAxis, spotColor;
    float4 movingPosition, movingColor;
    float4 haze, surfaceParams, roof[16];
};

float3 pointDiffuse(float3 position, float3 normal, float4 light, float3 tint,
                    float3 eye, Atmosphere at) {
    if (light.w <= 0.0) return float3(0.0);
    float3 delta = light.xyz - position;
    float d2 = dot(delta, delta);
    float support = light.w * light.w;
    if (d2 >= support) return float3(0.0);
    float falloff = 1.0 - d2 / support;
    float facing = dot(normal, delta * rsqrt(max(d2, 0.0001)));
    if (at.haze.w <= 0.0)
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

float4 movingWater(float3 world, float3 eye, float3 face, float4 tint, bool interior, float shelter, Atmosphere at) {
    float seconds = at.surfaceParams.y;
    bool curtain = face.y < 0.0;
    float3 light = float3(0.0);
    if (interior)
        for (int i = 0; i < int(at.surfaceParams.z); ++i)
            light += surfaceLight(world, at.lightPosition[i], at.lightColor[i].rgb);
    if (at.movingPosition.w > 0.0)
        light += surfaceLight(world, at.movingPosition, at.movingColor.rgb);
    if (at.spotPosition.w > 0.0) {
        float3 beam = world - at.spotPosition.xyz;
        float facing = dot(beam * rsqrt(max(0.0001, dot(beam, beam))), at.spotAxis.xyz);
        light += surfaceLight(world, at.spotPosition, at.spotColor.rgb) *
                 smoothstep(at.spotAxis.w, at.spotColor.w, facing);
    }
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
                  texture2d_array<float> voxelTiles, sampler voxelSampler, Atmosphere at) {
    if (in.viewDistance < -3.5) { return shadeCloud(in, at); }
    if (in.viewDistance < -2.5) {
        return float4(in.color.rgb, in.color.a * uiAtlas.sample(uiSampler, in.normal.xy).r);
    }
    if (in.viewDistance < -1.5) { return float4(sceneSky(in.normal, at), 1.0); }
    if (in.viewDistance < 0.0) { return in.color; }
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
        return float4(mix(in.color.rgb, fogTint, fog), in.color.a);
    }
    if (at.surfaceParams.x > 0.0 && in.color.a < 0.998 &&
        (in.normal.y > 0.9 || abs(in.normal.y + 0.75) < 0.03)) {
        float4 waterTint = movingWater(in.world, in.toEye, in.normal, in.color, interior, shelter, at);
        return float4(mix(waterTint.rgb, fogTint, fog), waterTint.a);
    }
    // Match the GLSL cutoff: opaque interpolants can round below one.
    if (in.color.a < 0.998 && in.normal.y > 0.9) {
        float4 surface = water(in.world.xz, in.toEye, in.color, at);
        return float4(mix(surface.rgb, fogTint, fog), surface.a);
    }
    float3 n = normalize(in.normal + float3(0.0001));
    float sunlight = max(dot(n, sunDirection), 0.0);
    float openness = 0.5 + 0.5 * n.y;
    float3 ambient = mix(float3(0.65, 0.69, 0.76), float3(0.78, 0.81, 0.83), openness);
    float3 direct = float3(0.25, 0.21, 0.15) * sunlight;
    if (at.sun.a > 0.0) {
        const float3 local = at.ambient.rgb * mix(0.57, 1.0, openness) +
                             at.key.rgb * max(dot(n, at.sun.xyz), 0.0);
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
    base = clamp(mix(float3(grey), base, 1.10), 0.0, 1.0);
    float3 lit = base * (ambient + direct);
    if (interior) {
        float3 light = float3(at.volumeMax.w);
        for (int i = 0; i < int(at.surfaceParams.z); ++i)
            light += pointDiffuse(in.world, n, at.lightPosition[i], at.lightColor[i].rgb, in.toEye, at);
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
    if (at.movingPosition.w > 0.0) {
        float3 extra = pointDiffuse(in.world, n, at.movingPosition, at.movingColor.rgb, in.toEye, at);
        lit = displayColor(lit * lit + base * base * extra);
    }
    if (at.spotPosition.w > 0.0) {
        float3 beam = in.world - at.spotPosition.xyz;
        float facing = dot(beam * rsqrt(max(dot(beam, beam), 0.0001)), at.spotAxis.xyz);
        float3 extra = pointDiffuse(in.world, n, at.spotPosition, at.spotColor.rgb, in.toEye, at) *
                       smoothstep(at.spotAxis.w, at.spotColor.w, facing);
        lit = displayColor(lit * lit + base * base * extra);
    }
    return float4(mix(lit, fogTint, fog), in.color.a);
}

fragment float4 birch_fragment(VertexOutput in [[stage_in]], texture2d<float> uiAtlas [[texture(0)]],
                               sampler uiSampler [[sampler(0)]],
                               texture2d_array<float> voxelTiles [[texture(1)]],
                               sampler voxelSampler [[sampler(1)]]) [[color(0)]] {
    return shadeScene(in, uiAtlas, uiSampler, voxelTiles, voxelSampler, Atmosphere{});
}

fragment float4 birch_weather_fragment(VertexOutput in [[stage_in]],
                                       texture2d<float> uiAtlas [[texture(0)]],
                                       sampler uiSampler [[sampler(0)]],
                                       texture2d_array<float> voxelTiles [[texture(1)]],
                                       sampler voxelSampler [[sampler(1)]],
                                       constant Atmosphere &at [[buffer(0)]]) [[color(0)]] {
    return shadeScene(in, uiAtlas, uiSampler, voxelTiles, voxelSampler, at);
}
