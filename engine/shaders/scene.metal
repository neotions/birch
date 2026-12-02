#include <metal_stdlib>
using namespace metal;

// Keep this shader equivalent to scene.vert/scene.frag. SDL compiles the source
// at runtime on macOS. Shader inputs use the pipeline's vertex descriptor, so
// the packed C++ DrawVertex (float3, float3, float4) needs no Metal-side padding.
struct VertexInput {
    float3 position [[attribute(0)]];
    float3 normal [[attribute(1)]];
    float4 color [[attribute(2)]];
};

// 96 bytes, matching FrameUniforms and the GLSL std140 Frame block exactly.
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
    // SDL's native clip-space convention is +Y up, depth 0..1 on every backend.
    out.position = frame.vp * float4(in.position, 1.0);
    out.color = in.color;
    out.world = in.position;
    out.normal = in.normal;
    out.viewDistance = frame.params.x > 0.5 ? -1.0 : distance(in.position, frame.eye.xyz);
    return out;
}

fragment float4 birch_fragment(VertexOutput in [[stage_in]]) [[color(0)]] {
    if (in.viewDistance < 0.0) {
        return in.color;
    }
    float sun = max(dot(normalize(in.normal + float3(0.0001)),
                        normalize(float3(-0.4, 1.0, -0.3))), 0.0);
    float3 lit = in.color.rgb * (0.64 + sun * 0.36);
    float3 q = abs(fract(in.world + 0.0005) - 0.5);
    float3 n = abs(in.normal);
    float edge = n.y > 0.5 ? max(q.x, q.z) : n.x > 0.5 ? max(q.y, q.z) : max(q.x, q.y);
    lit *= mix(1.0, 0.91, smoothstep(0.478, 0.50, edge));
    float fog = 1.0 - exp(-pow(in.viewDistance * 0.006, 1.7));
    float3 fogColor = float3(0.40, 0.77, 0.81);
    return float4(mix(lit, fogColor, clamp(fog, 0.0, 0.86)), in.color.a);
}
