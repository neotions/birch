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
};

vertex VertexOutput birch_vertex(VertexInput in [[stage_in]],
                                 constant Frame &frame [[buffer(0)]]) {
    VertexOutput out;
    out.position = frame.vp * float4(in.position, 1.0);
    out.color = in.color;
    out.world = in.position;
    out.normal = in.normal;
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

fragment float4 birch_fragment(VertexOutput in [[stage_in]], texture2d<float> uiAtlas [[texture(0)]],
                               sampler uiSampler [[sampler(0)]]) [[color(0)]] {
    if (in.viewDistance < -2.5) {
        return float4(in.color.rgb, in.color.a * uiAtlas.sample(uiSampler, in.normal.xy).r);
    }
    if (in.viewDistance < -1.5) { return float4(sky(in.normal), 1.0); }
    if (in.viewDistance < 0.0) { return in.color; }
    float3 n = normalize(in.normal + float3(0.0001));
    float sunlight = max(dot(n, sunDirection), 0.0);
    float openness = 0.5 + 0.5 * n.y;
    float3 ambient = mix(float3(0.65, 0.69, 0.76), float3(0.78, 0.81, 0.83), openness);
    float3 direct = float3(0.25, 0.21, 0.15) * sunlight;
    float3 base = in.color.rgb;
    float green = smoothstep(0.018, 0.12, base.g - max(base.r, base.b)) * max(n.y, 0.0);
    if (green > 0.0) {
        float variation = broadNoise(in.world.xz * 0.23);
        base *= mix(float3(1.0), mix(float3(0.91, 0.95, 0.92), float3(1.13, 1.10, 0.96), variation), green);
    }
    float grey = dot(base, float3(0.2126, 0.7152, 0.0722));
    base = clamp(mix(float3(grey), base, 1.10), 0.0, 1.0);
    float fog = 1.0 - exp(-pow(in.viewDistance * 0.0075, 1.55));
    return float4(mix(base * (ambient + direct), horizon, clamp(fog, 0.0, 0.88)), in.color.a);
}
