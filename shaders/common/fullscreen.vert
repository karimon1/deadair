#version 330 core
// DEAD AIR - fullscreen triangle generated from gl_VertexID (no vertex buffer needed).
// Shared by every post-processing pass that has no vertex shader of its own.
out vec2 vUV;
void main() {
    vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
