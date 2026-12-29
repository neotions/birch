// Shared between the surface and scattering variants. A point emitter
// reserves six consecutive tiles ordered +X, -X, +Y, -Y, +Z, -Z.
float visibilityAt(vec3 p, vec3 v, int tile, bool cube) {
    if (cube) {
        vec3 a = abs(v);
        int k = a.x >= a.y && a.x >= a.z ? 0 : (a.y >= a.z ? 1 : 2);
        tile += k * 2 + (v[k] >= 0.0 ? 0 : 1);
    }
    vec4 clip = localVP[tile] * vec4(p,1);
    if (clip.w <= 0.0) return 0.0;
    vec3 q = clip.xyz / clip.w;
    if (q.z <= 0.0 || q.z >= 1.0 || any(greaterThan(abs(q.xy), vec2(1.001)))) return 0.0;
    float texel = 1.0 / float(textureSize(localMap, 0).x);
    vec2 tileUV = clamp(.5 + q.xy * vec2(.5,-.5), 2.0 * texel, 1.0 - 2.0 * texel);
    vec2 atlasUV = (vec2(tile & 3, tile >> 2) + tileUV) * .25;
    float z = q.z - .0001;
#ifdef BIRCH_SUN_SHADOWS
    // Denser tiles can afford a filtered surface edge. Constrain all taps
    // to this tile, including along point-light face boundaries.
    if (textureSize(localMap, 0).x >= 1536) {
        vec2 origin = vec2(tile & 3, tile >> 2) * .25;
        float sum = 0.0;
        for (int y=-1; y<=1; ++y)
            for (int x=-1; x<=1; ++x) {
                vec2 pcf = clamp(atlasUV + vec2(x,y) * texel,
                                 origin + .5 * texel, origin + .25 - .5 * texel);
                sum += texture(localMap, vec3(pcf, z));
            }
        return sum / 9.0;
    }
#endif
    return texture(localMap, vec3(atlasUV, z));
}
