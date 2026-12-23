#version 450
layout(location=0) out vec2 uv;

void main() {
    // filter_pass draws three vertices without a vertex buffer. UV corners
    // (0,0), (2,0), (0,2) make one oversized triangle. Clipping leaves
    // [0,1] across the target with the texture origin at the top left.
    uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    gl_Position = vec4(uv * vec2(2.0, -2.0) + vec2(-1.0, 1.0), 0.0, 1.0);
}
