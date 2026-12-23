#version 450
// Renderer::Impl::pipeline maps both vertex layouts to these locations.
// The GPU expands normalized bytes to floats before this shader runs.
layout(location=0) in vec3 position;
#ifdef BIRCH_WEBGL
layout(location=1) in vec3 normal;
#else
layout(location=1) in vec4 normal;
layout(location=5) flat out int vVoxelLayer;
#endif
layout(location=2) in vec4 color;
layout(set=1,binding=0) uniform Frame { mat4 vp; vec4 eye; vec4 params; } frame;
layout(location=0) out vec4 vColor;
layout(location=1) out vec3 vWorld;
layout(location=2) out float vDistance;
layout(location=3) out vec3 vNormal;
layout(location=4) out vec3 vToEye;
void main() {
    gl_Position = frame.vp * vec4(position, 1.0);
    vColor = color;
    vWorld = position;
    vNormal = normal.xyz;
#ifndef BIRCH_WEBGL
    // Packed terrain stores -layer in a signed byte. Recover the integer
    // after normalization and keep it flat across the triangle. Unpacked
    // draws supply a nonnegative red channel here, which selects layer 0.
    vVoxelLayer = max(0, int(round(-normal.w * 127.0)));
#endif
    vToEye = frame.eye.xyz - position;
    // Renderer::draw sets params.x per draw. World vertices (0) carry
    // haze-scaled distance. Negative values tell scene.frag to take a
    // different path for projected geometry (-1), sky (-2), atlas glyphs
    // (-3) or clouds (-4). Glyphs reuse normal.xy for atlas coordinates.
    vDistance = frame.params.x > 0.5 ? -frame.params.x : distance(position, frame.eye.xyz) * frame.params.y;
    if (frame.params.x == 1.0 && normal.z < -1.5) vDistance = -3.0;
}
