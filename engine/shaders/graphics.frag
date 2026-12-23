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
    vec4 settings; // operation, strength, distance strength, far plane (metres)
};

vec3 seed(ivec2 pixel) {
    vec3 c = texelFetch(image, min(pixel, textureSize(image, 0) - 1), 0).rgb;
    if (settings.y > 0.0)
        c *= smoothstep(0.69, 0.89, dot(c, vec3(0.2126, 0.7152, 0.0722)));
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
        outColor = vec4((4.0 * tap(vec2(0)) + 2.0 * axial + diagonal) / 16.0, 1.0);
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
