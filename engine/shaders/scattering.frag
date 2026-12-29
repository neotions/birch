#version 450
#extension GL_GOOGLE_include_directive : require
layout(location=0) in vec2 uv;
layout(location=0) out vec4 result;
layout(set=2,binding=0) uniform sampler2D source;
#ifdef BIRCH_RESOLVE
layout(set=2,binding=1) uniform sampler2D cameraDepth;
layout(set=3,binding=0) uniform Resolve { vec4 params; };
#else
layout(set=2,binding=1) uniform sampler2DShadow sunMap;
layout(set=2,binding=2) uniform sampler2DShadow localMap;
// Matches ScatteringFrame. At most one cone and two omnidirectional sources.
layout(set=3,binding=0) uniform Air {
    mat4 sunVP, localVP[13];
    vec4 origin, forward, right, up, sunlight, sunDir, control;
    vec4 position[3], tint[3], axis[3], cone[3];
    vec4 volumeMin, volumeMax, roof[16];
};
#endif

float linearDepth(float z, float farPlane) {
    return .07 / max(.07 / farPlane, (1.0 - z) + z * .07 / farPlane);
}

#ifdef BIRCH_RESOLVE
void main() {
    result = vec4(0);
    float z = texture(cameraDepth, uv).r;
    if (z == 0.0) return; // projected foreground
    float distance = min(linearDepth(z, params.w), params.x);
    ivec2 size = textureSize(source, 0);
    vec2 coord = uv * vec2(size) - .5;
    ivec2 base = ivec2(floor(coord));
    float weight = 0.0;
    vec3 sum = vec3(0);
    for (int i=0; i<4; ++i) {
        ivec2 p = base + ivec2(i & 1, i >> 1);
        vec2 bilinear = 1.0 - abs(coord - vec2(p));
        vec4 sampleAir = texelFetch(source, clamp(p, ivec2(0), size - 1), 0);
        float delta = abs(distance - sampleAir.a * params.x);
        float w = bilinear.x * bilinear.y * (1.0 - smoothstep(.25, .55 + distance * .08, delta));
        sum += w * sampleAir.rgb;
        weight += w;
    }
    result.rgb = sum / max(.05, weight);
}
#else
#include "local_visibility.glsl"
bool interior(vec3 p) {
    return volumeMin.w > 0.0 && all(greaterThanEqual(p, volumeMin.xyz)) &&
           all(lessThanEqual(p, volumeMax.xyz));
}
float sunVisibility(vec3 p) {
    float sky = 1.0;
    if (interior(p)) {
        float reach = volumeMax.w;
        if (reach <= 0.0) return 0.0;
        float u = clamp(15.0 * (p.z-volumeMin.z)/(volumeMax.z-volumeMin.z), 0.0, 15.0);
        int i = min(14, int(u));
        vec2 lip = mix(roof[i].xy, roof[i+1].xy, u-float(i));
        sky -= smoothstep(-.23 * reach, reach, p.x-lip.x) * smoothstep(0.0, .65, lip.y-p.y);
    }
    vec3 q = (sunVP * vec4(p, 1)).xyz;
    float edge = max(abs(q.x), abs(q.y));
    if (edge >= 1.0 || q.z <= 0.0 || q.z >= 1.0) return 0.0;
    return sky * (1.0 - smoothstep(.78, 1.0, edge)) *
           texture(sunMap, vec3(.5 + q.xy * vec2(.5, -.5), q.z - .00015));
}

vec3 localSource(int i, vec3 p) {
    if (cone[i].z > .5 && !interior(p)) return vec3(0);
    vec3 v = p - position[i].xyz;
    float r2 = dot(v, v) / (position[i].w * position[i].w);
    if (r2 >= 1.0) return vec3(0);
    float falloff = (1.0-r2) * (1.0-r2);
    if (axis[i].w > -1.0)
        falloff *= smoothstep(axis[i].w, cone[i].x,
                              dot(v, axis[i].xyz) * inversesqrt(max(.00001, dot(v,v))));
    return tint[i].rgb * falloff * visibilityAt(p, v, int(tint[i].w), cone[i].y > .5);
}

void main() {
    float z = texture(source, uv).r;
    result = vec4(0);
    if (z == 0.0) return;
    float depth = linearDepth(z, origin.w);
    vec3 ray = forward.xyz + right.xyz * (uv.x*2.0-1.0) + up.xyz * (1.0-uv.y*2.0);
    float reach = min(depth * length(ray), control.y);
    ray = normalize(ray);
    int steps = int(control.x);
    float stepM = reach / float(steps);
    float stepT = exp(-control.z * stepM);
    float T = 1.0;
    vec3 sum = vec3(0);
    float cosine = max(0.0, dot(sunDir.xyz, ray));
    vec3 sun = sunlight.rgb * (.35 + .65 * cosine * cosine);
    // Stable screen-space jitter avoids moving noise in a stationary view.
    float offset = .15 + .7 * fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(.06711056,.00583715))));
    for (int j=0; j<steps; ++j) {
        vec3 p = origin.xyz + ray * ((float(j) + offset) * stepM);
        vec3 light = vec3(0);
        if (sunlight.w > 0.0) light += sun * sunVisibility(p);
        for (int i=0; i<int(control.w); ++i) light += localSource(i, p);
        sum += T * (1.0 - stepT) * light;
        T *= stepT;
    }
    // The scene already applies extinction. Add only the missing in-scatter.
    result = vec4(1.0 - exp(-sum), min(depth / control.y, 1.0));
}
#endif
