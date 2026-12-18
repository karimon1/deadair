#version 330 core
// DEAD AIR - sludge surfaces: slow heaving motion on upward faces.
in vec3 aPos;
uniform mat4 uViewProj;
uniform float uTime;
out vec3 vWorld;
void main() {
    vec3 p = aPos;
    p.y += sin(p.x * 0.05 + uTime * 1.3) * 1.2 + cos(p.z * 0.07 + uTime * 0.9) * 1.0;
    vWorld = p;
    gl_Position = uViewProj * vec4(p, 1.0);
}
