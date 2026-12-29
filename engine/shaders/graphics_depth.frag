#version 450
layout(location=0) in vec4 vColor;
layout(location=2) in float vDistance;
layout(location=3) in vec3 vNormal;

void main() {
    // Both camera and sun maps use this shader. Surviving fragments write
    // depth through the pipeline alone. The camera pass flattens projected
    // foreground to depth zero to suppress distance blur and outlines.
#ifndef BIRCH_WATER_DEPTH
    if (vColor.a < 0.998 || (vDistance >= 0.0 && vNormal.z < -1.5)) discard;
#endif
}
