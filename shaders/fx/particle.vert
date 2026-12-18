#version 330 core
// DEAD AIR - particle / beam billboards (expanded on the CPU).
in vec3 aPos;
in vec2 aUV;
in vec4 aColor;
uniform mat4 uViewProj;
out vec2 vUV;
out vec4 vColor;
void main() {
    vUV = aUV;
    vColor = aColor;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
