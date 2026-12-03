#version 450
layout(location=0) in vec4 vColor;
layout(location=1) in vec3 vWorld;
layout(location=2) in float vDistance;
layout(location=3) in vec3 vNormal;
layout(location=0) out vec4 outColor;
#ifndef BIRCH_WEBGL
layout(set=2,binding=0) uniform sampler2D uiAtlas;
#endif

const vec3 horizon = vec3(0.66, 0.82, 0.83);
const vec3 zenith = vec3(0.20, 0.49, 0.72);
const vec3 sunDirection = vec3(-0.431, 0.861, -0.267);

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

vec3 sky(vec3 ray) {
    vec3 d = normalize(ray);
    float height = smoothstep(-0.13, 0.82, d.y);
    vec3 blue = mix(horizon, zenith, height);
    float towardSun = clamp(dot(d, sunDirection), 0.0, 1.0);
    float halo = pow(towardSun, 10.0) * 0.23;
    float disk = smoothstep(0.9982, 0.9990, towardSun);
    return mix(blue, vec3(1.0, 0.90, 0.65), max(disk, halo));
}

void main() {
#ifndef BIRCH_WEBGL
    if (vDistance < -2.5) {
        outColor = vec4(vColor.rgb, vColor.a * texture(uiAtlas, vNormal.xy).r);
        return;
    }
#endif
    // Negative distances are the unlit presentation layers, not world geometry.
    if (vDistance < -1.5) { outColor = vec4(sky(vNormal), 1.0); return; }
    if (vDistance < 0.0) { outColor = vColor; return; }

    vec3 n = normalize(vNormal + vec3(0.0001));
    float sunlight = max(dot(n, sunDirection), 0.0);
    float openness = 0.5 + 0.5 * n.y;
    vec3 ambient = mix(vec3(0.65, 0.69, 0.76), vec3(0.78, 0.81, 0.83), openness);
    vec3 direct = vec3(0.25, 0.21, 0.15) * sunlight;
    vec3 base = vColor.rgb;

    // Broad patches on green, upward-facing surfaces: read as land, not a texture grid.
    float green = smoothstep(0.018, 0.12, base.g - max(base.r, base.b)) * max(n.y, 0.0);
    if (green > 0.0) {
        float variation = broadNoise(vWorld.xz * 0.23);
        base *= mix(vec3(1.0), mix(vec3(0.91, 0.95, 0.92), vec3(1.13, 1.10, 0.96), variation), green);
    }
    float grey = dot(base, vec3(0.2126, 0.7152, 0.0722));
    base = clamp(mix(vec3(grey), base, 1.10), 0.0, 1.0);
    vec3 lit = base * (ambient + direct);
    float fog = 1.0 - exp(-pow(vDistance * 0.0075, 1.55));
    outColor = vec4(mix(lit, horizon, clamp(fog, 0.0, 0.88)), vColor.a);
}
