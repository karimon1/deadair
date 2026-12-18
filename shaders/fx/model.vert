#version 330 core
// DEAD AIR - props, characters, items and the first-person weapon.
#include "common/retro.glsl"

in vec3 aPos;
in vec3 aNormal;
in vec2 aUV;
in vec4 aColor;  // rgb + emissive class in alpha (0 lit, 0.5 glow, 1 animated screen)

uniform mat4 uModel;
uniform mat4 uViewProj;
uniform float uSnap;

out vec3 vWorld;
out vec3 vNormal;
out vec2 vUV;
out vec4 vColor;

void main() {
    vec4 w = uModel * vec4(aPos, 1.0);
    vWorld = w.xyz;
    vNormal = normalize(mat3(uModel) * aNormal);
    vUV = aUV;
    vColor = aColor;
    gl_Position = snapVertex(uViewProj * w, uSnap);
}
