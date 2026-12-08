#version 450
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
    vVoxelLayer = max(0, int(round(-normal.w * 127.0)));
#endif
    vToEye = frame.eye.xyz - position;
    vDistance = frame.params.x > 0.5 ? -frame.params.x : distance(position, frame.eye.xyz) * frame.params.y;
    if (frame.params.x == 1.0 && normal.z < -1.5) vDistance = -3.0;
}
