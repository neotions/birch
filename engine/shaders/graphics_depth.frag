#version 450
layout(location=0) in vec4 vColor;
layout(location=2) in float vDistance;
layout(location=3) in vec3 vNormal;

void main() {
    // Filter out decorative and emissive triangles from the map. Projected
    // opaque surfaces use the same protection depth as the nearest world.
    if (vColor.a < 0.998 || (vDistance >= 0.0 && vNormal.z < -1.5)) discard;
}
