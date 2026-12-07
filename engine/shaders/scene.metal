#include <metal_stdlib>
using namespace metal;

// Keep this shader equivalent to scene.vert/scene.frag. SDL compiles the source
// at runtime on macOS. DrawVertex uses the pipeline's packed vertex descriptor.
struct VertexInput {
    float3 position [[attribute(0)]];
    float3 normal [[attribute(1)]];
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
};

vertex VertexOutput birch_vertex(VertexInput in [[stage_in]],
                                 constant Frame &frame [[buffer(0)]]) {
    VertexOutput out;
    out.position = frame.vp * float4(in.position, 1.0);
    out.color = in.color;
    out.world = in.position;
    out.normal = in.normal;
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
};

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

float4 shadeScene(VertexOutput in, texture2d<float> uiAtlas, sampler uiSampler,
                  Atmosphere at) {
    if (in.viewDistance < -3.5) { return shadeCloud(in, at); }
    if (in.viewDistance < -2.5) {
        return float4(in.color.rgb, in.color.a * uiAtlas.sample(uiSampler, in.normal.xy).r);
    }
    if (in.viewDistance < -1.5) { return float4(sceneSky(in.normal, at), 1.0); }
    if (in.viewDistance < 0.0) { return in.color; }
    float fog = clamp(1.0 - exp(-pow(in.viewDistance * 0.0075, 1.55)), 0.0, 0.88);
    const float3 fogTint = at.sun.a > 0.0
        ? mix(horizon, atmosphereColor(normalize(-in.toEye), false, at), at.sun.a) : horizon;
    if (in.color.a < 1.0 && in.normal.y > 0.9) {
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
    float green = smoothstep(0.018, 0.12, base.g - max(base.r, base.b)) * max(n.y, 0.0);
    if (green > 0.0) {
        float variation = broadNoise(in.world.xz * 0.23);
        base *= mix(float3(1.0), mix(float3(0.91, 0.95, 0.92), float3(1.13, 1.10, 0.96), variation), green);
    }
    float grey = dot(base, float3(0.2126, 0.7152, 0.0722));
    base = clamp(mix(float3(grey), base, 1.10), 0.0, 1.0);
    return float4(mix(base * (ambient + direct), fogTint, fog), in.color.a);
}

fragment float4 birch_fragment(VertexOutput in [[stage_in]], texture2d<float> uiAtlas [[texture(0)]],
                               sampler uiSampler [[sampler(0)]]) [[color(0)]] {
    return shadeScene(in, uiAtlas, uiSampler, Atmosphere{});
}

fragment float4 birch_weather_fragment(VertexOutput in [[stage_in]],
                                       texture2d<float> uiAtlas [[texture(0)]],
                                       sampler uiSampler [[sampler(0)]],
                                       constant Atmosphere &at [[buffer(0)]]) [[color(0)]] {
    return shadeScene(in, uiAtlas, uiSampler, at);
}
