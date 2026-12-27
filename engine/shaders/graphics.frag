#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 outColor;
layout(set=2,binding=0) uniform sampler2D image;
#ifdef BIRCH_FILTER_DEPTH
layout(set=2,binding=1) uniform sampler2D sceneDepth;
#endif
layout(set=3,binding=0) uniform Filter {
    // Renderer::Impl::filter_pass supplies one operation for the whole draw.
    // 0 downsamples, 1 blurs, 2 mixes, 3 blooms and 4 draws depth outlines.
    // 5 composites contact AO and uses .z for focal length in pixels.
    // 6 fades UI blur across the region starting at .z with width .w in pixels.
    vec4 settings; // operation, strength, distance strength, far plane (metres)
};

vec3 seed(ivec2 pixel) {
    vec3 c = texelFetch(image, min(pixel, textureSize(image, 0) - 1), 0).rgb;
    if (settings.y > 0.0) {
        float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
        if (settings.z > 0.5) {
            float hi = max(c.r, max(c.g, c.b));
            float lo = min(c.r, min(c.g, c.b));
            float sat = hi > 0.0001 ? (hi - lo) / hi : 0.0;
            float gate = max(smoothstep(0.92, 0.99, luma),
                             smoothstep(0.85, 0.98, hi) * smoothstep(0.45, 0.75, sat));
            c *= gate;
        } else {
            c *= smoothstep(0.69, 0.89, luma);
        }
    }
    return c;
}

vec3 tap(vec2 offset) { return texture(image, uv + offset).rgb; }

#ifdef BIRCH_FILTER_DEPTH
float depthAt(ivec2 pixel) {
    ivec2 size = textureSize(sceneDepth, 0);
    float z = texelFetch(sceneDepth, clamp(pixel, ivec2(0), size - 1), 0).r;
    // Invert the forward projection used by drawDepth to get metres along
    // the view axis. Keep the near plane in sync with viewProjection.
    const float nearPlane = 0.07;
    return nearPlane / max(nearPlane / settings.w, (1.0 - z) + z * nearPlane / settings.w);
}

float axialDepth(ivec2 p, int stepSize, bool closest) {
    float a = depthAt(p + ivec2(stepSize, 0));
    float b = depthAt(p - ivec2(stepSize, 0));
    float c = depthAt(p + ivec2(0, stepSize));
    float d = depthAt(p - ivec2(0, stepSize));
    return closest ? min(min(a, b), min(c, d)) : max(max(a, b), max(c, d));
}

// Reconstruct view-space offsets (screen Y down, positive Z forward).
// Use the nearer depth difference on each axis so an edge across open
// space does not tilt the receiving plane toward an unrelated surface.
vec3 tangentAt(ivec2 p, ivec2 axis, float z, vec3 ray, float focal) {
    float a = depthAt(p + axis), b = depthAt(p - axis);
    bool positive = abs(a - z) <= abs(b - z);
    float sampleZ = positive ? a : b;
    return vec3(vec2(axis) * (sampleZ / focal), 0.0) + ray * (positive ? a - z : z - b);
}

float contactAO(ivec2 p, float z, float focal, float farPlane) {
    ivec2 size = textureSize(sceneDepth, 0);
    // Zero-depth foreground, clear sky and distant haze neither receive
    // nor project a dark outline. Ignore samples beyond the screen.
    if (z < 0.08 || z >= min(55.0, farPlane * 0.999) ||
        p.x < 1 || p.y < 1 || p.x >= size.x - 1 || p.y >= size.y - 1) return 0.0;
    vec3 ray = vec3((vec2(p) + 0.5 - 0.5 * vec2(size)) / focal, 1.0);
    vec3 dx = tangentAt(p, ivec2(1,0), z, ray, focal);
    vec3 dy = tangentAt(p, ivec2(0,1), z, ray, focal);
    vec3 n = normalize(cross(dy, dx));
    // A fixed spiral avoids frame noise. Cap the footprint close to the
    // lens and reject samples outside a sphere of radius 85 cm.
    float radius = clamp(0.85 * focal / z, 2.0, 36.0);
    vec2 axis = vec2(1.0, 0.0);
    float sum = 0.0;
    for (int i = 0; i < 16; ++i) {
        ivec2 offset = ivec2(round(axis * (1.0 + (radius - 1.0) * (float(i) / 16.0))));
        axis = vec2(-0.73737 * axis.x - 0.67549 * axis.y, 0.67549 * axis.x - 0.73737 * axis.y);
        ivec2 q = p + offset;
        if (q.x < 0 || q.y < 0 || q.x >= size.x || q.y >= size.y) continue;
        float d = depthAt(q);
        if (d < 0.08 || d >= farPlane * 0.999) continue;
        vec3 delta = vec3(vec2(offset) * (d / focal), 0.0) + ray * (d - z);
        float d2 = dot(delta, delta);
        float cosine = (dot(n, delta) - 0.004) * inversesqrt(max(d2, 0.00001));
        sum += max(0.0, cosine - 0.08) * max(0.0, 1.0 - d2 / (0.85 * 0.85));
    }
    return min(0.42, sum * (1.65 / 16.0)) * (1.0 - smoothstep(30.0, 55.0, z));
}
#endif

void main() {
    int op = int(settings.x);
    if (op == 0) {
        // Threshold the first bloom pass before averaging so an isolated
        // bright texel can seed a glow even if the block average is dark.
        ivec2 p = ivec2(gl_FragCoord.xy) * 2;
        outColor = vec4(0.25 * (seed(p) + seed(p + ivec2(1,0)) +
                               seed(p + ivec2(0,1)) + seed(p + ivec2(1,1))), 1.0);
    } else if (op == 1) {
        // Express radius in source texels even though the output is larger.
        // The weights sum to 16 (4 + 4*2 + 4*1), preserving uniform color.
        vec2 d = settings.y / vec2(textureSize(image, 0));
        vec3 axial = tap(vec2(d.x, 0)) + tap(vec2(-d.x, 0)) +
                     tap(vec2(0, d.y)) + tap(vec2(0, -d.y));
        vec3 diagonal = tap(d) + tap(-d) + tap(vec2(d.x, -d.y)) + tap(vec2(-d.x, d.y));
        // The center tap keeps an isolated bright pixel from forming a dark ring.
        // Optional settings.z > 0 scales mip energy during progressive tent upsampling.
        float gain = settings.z > 0.0 ? settings.z : 1.0;
        outColor = vec4(gain * (4.0 * tap(vec2(0)) + 2.0 * axial + diagonal) / 16.0, 1.0);
    } else if (op == 6) {
        float t = (gl_FragCoord.x - settings.z) / settings.w;
        outColor = vec4(tap(vec2(0)), 1.0 - smoothstep(0.0, 1.0, t));
    } else if (op == 2) {
        float soft = settings.y;
#ifdef BIRCH_FILTER_DEPTH
        if (settings.z > 0.0) {
            ivec2 p = ivec2(gl_FragCoord.xy);
            float z = depthAt(p);
            // Keep sky and the projected foreground out of the depth blur.
            // Near silhouettes also suppress blur across strong depth steps.
            if (z < settings.w * 0.999) {
                float focus = smoothstep(12.0, 60.0, z);
                float closest = min(axialDepth(p, 4, true), axialDepth(p, 9, true));
                focus *= smoothstep(0.6, 0.9, closest / z);
                soft = mix(soft, 1.0, settings.z * focus);
            }
        }
#endif
        // FilterBlend::soft uses this alpha to mix RGB into the original
        // scene. Its write mask preserves the destination alpha.
        outColor = vec4(tap(vec2(0)), soft);
    } else if (op == 3) {
        outColor = vec4(clamp(1.6 * settings.y * tap(vec2(0)), 0.0, 1.0), 1.0);
#ifdef BIRCH_FILTER_DEPTH
    } else if (op == 5) {
        ivec2 p = ivec2(gl_FragCoord.xy);
        outColor = vec4(0.0, 0.0, 0.0, settings.y * contactAO(p, depthAt(p), settings.z, settings.w));
    } else {
        ivec2 p = ivec2(gl_FragCoord.xy);
        float z = depthAt(p);
        // Ink the near side of a silhouette. A relative gap keeps the edge
        // threshold comparable at different distances from the camera.
        float edge = (axialDepth(p, 1, false) - z) / max(z, 0.01);
        float ink = z < 0.08 ? 0.0 : 0.68 * settings.y * smoothstep(0.025, 0.10, edge);
        outColor = vec4(0.018, 0.025, 0.037, ink);
#endif
    }
}
