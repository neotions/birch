#version 450
layout(location=0) in vec4 vColor;
layout(location=1) in vec3 vWorld;
layout(location=2) in float vDistance;
layout(location=3) in vec3 vNormal;
layout(location=4) in vec3 vToEye;
layout(location=0) out vec4 outColor;
#ifndef BIRCH_WEBGL
layout(set=2,binding=0) uniform sampler2D uiAtlas;
layout(set=2,binding=1) uniform sampler2DArray voxelTiles;
layout(location=5) flat in int vVoxelLayer;
#endif

#ifdef BIRCH_ATMOSPHERE
#ifdef BIRCH_WEBGL
uniform vec4 atSun, atHorizon, atZenith, atKey, atAmbient;
#else
layout(set=3,binding=0) uniform Atmosphere {
    vec4 atSun, atHorizon, atZenith, atKey, atAmbient;
    vec4 volumeMin, volumeMax, light0Pos, light0Color, light1Pos, light1Color;
    vec4 spotPosition, spotAxis, spotColor;
    vec4 movingPosition, movingColor;
};
#endif
#endif

#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
vec3 pointDiffuse(vec3 normal, vec4 light, vec3 tint) {
    if (light.w <= 0.0) return vec3(0.0);
    vec3 delta = light.xyz - vWorld;
    float d2 = dot(delta, delta);
    float falloff = clamp(1.0 - d2 / (light.w * light.w), 0.0, 1.0);
    return tint * falloff * falloff * max(0.0, dot(normal, delta * inversesqrt(max(d2, 0.0001))));
}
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

void main() {
#ifdef BIRCH_ATMOSPHERE
    if (vDistance < -3.5) { outColor = shadeCloud(vNormal, normalize(-vToEye)); return; }
#endif
#ifndef BIRCH_WEBGL
    if (vDistance < -2.5) {
        outColor = vec4(vColor.rgb, vColor.a * texture(uiAtlas, vNormal.xy).r);
        return;
    }
#endif
    // Negative distances are the unlit presentation layers, not world geometry.
    if (vDistance < -1.5) { outColor = vec4(sceneSky(vNormal), 1.0); return; }
    if (vDistance < 0.0) { outColor = vColor; return; }

    float fog = clamp(1.0 - exp(-pow(vDistance * 0.0075, 1.55)), 0.0, 0.88);
    vec3 atmosphericFog = horizon;
#ifdef BIRCH_ATMOSPHERE
    atmosphericFog = fogColor(normalize(-vToEye), atSun.a);
#endif
    if (vNormal.z < -1.5) {
        // Dynamic emissive triangles are still occluded by world depth.
        outColor = vec4(mix(vColor.rgb, atmosphericFog, fog), vColor.a);
        return;
    }
    // Upward-facing translucent terrain is the liquid surface.
    // Leave room for interpolation error on opaque triangles. Packed liquid
    // alpha is at most 254/255, below this cutoff.
    if (vColor.a < 0.998 && vNormal.y > 0.9) {
        vec4 surface = water(vWorld.xz, vToEye, vColor);
        outColor = vec4(mix(surface.rgb, atmosphericFog, fog), surface.a);
        return;
    }

    vec3 n = normalize(vNormal + vec3(0.0001));
    float sunlight = max(dot(n, sunDirection), 0.0);
    float openness = 0.5 + 0.5 * n.y;
    vec3 ambient = mix(vec3(0.65, 0.69, 0.76), vec3(0.78, 0.81, 0.83), openness);
    vec3 direct = vec3(0.25, 0.21, 0.15) * sunlight;
    vec3 base = vColor.rgb;
#ifndef BIRCH_WEBGL
    if (vVoxelLayer > 0 && vVoxelLayer < textureSize(voxelTiles, 0).z) {
        // World-aligned projection: one tile per one-third-metre terrain cell.
        // The sampler wraps UVs directly, preserving derivatives across tile seams.
        vec2 uv = (abs(n.y) > .5 ? vWorld.xz : abs(n.x) > .5 ? vWorld.zy : vWorld.xy) * 3.0;
        vec4 texel = texture(voxelTiles, vec3(uv, float(vVoxelLayer)));
        vec3 srgb = mix(texel.rgb * 12.92, 1.055 * pow(max(texel.rgb, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055,
                        greaterThan(texel.rgb, vec3(.0031308)));
        base = mix(base, srgb * length(vNormal), texel.a);
    }
#endif
#ifdef BIRCH_ATMOSPHERE
    if (atSun.a > 0.0) {
        vec3 local = atAmbient.rgb * mix(0.57, 1.0, openness) +
                     atKey.rgb * max(dot(n, atSun.xyz), 0.0);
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
    base = clamp(mix(vec3(grey), base, 1.10), 0.0, 1.0);
    vec3 lit = base * (ambient + direct);
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
    if (volumeMin.w > 0.0 && all(greaterThanEqual(vWorld, volumeMin.xyz)) &&
        all(lessThanEqual(vWorld, volumeMax.xyz))) {
        vec3 light = vec3(volumeMax.w) + pointDiffuse(n, light0Pos, light0Color.rgb) +
                     pointDiffuse(n, light1Pos, light1Color.rgb);
        lit = displayColor(base * base * light);
    }
#endif
#if defined(BIRCH_ATMOSPHERE) && !defined(BIRCH_WEBGL)
    if (movingPosition.w > 0.0) {
        vec3 extra = pointDiffuse(n, movingPosition, movingColor.rgb);
        lit = displayColor(lit * lit + base * base * extra);
    }
    if (spotPosition.w > 0.0) {
        vec3 beam = vWorld - spotPosition.xyz;
        float facing = dot(beam * inversesqrt(max(dot(beam, beam), 0.0001)), spotAxis.xyz);
        vec3 extra = pointDiffuse(n, spotPosition, spotColor.rgb) *
                     smoothstep(spotAxis.w, spotColor.w, facing);
        lit = displayColor(lit * lit + base * base * extra);
    }
#endif
    outColor = vec4(mix(lit, atmosphericFog, fog), vColor.a);
}
