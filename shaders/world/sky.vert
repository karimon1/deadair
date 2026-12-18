#version 330 core
// DEAD AIR - sky surfaces (skylight brushes) project the procedural sky by view direction.
in vec3 aPos;
uniform mat4 uViewProj;
out vec3 vWorld;
void main() {
    vWorld = aPos;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
