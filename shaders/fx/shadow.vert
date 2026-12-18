#version 330 core
// DEAD AIR - blob shadow quads under characters and items.
in vec3 aPos;
in vec2 aUV;
uniform mat4 uViewProj;
out vec2 vUV;
void main() {
    vUV = aUV;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
