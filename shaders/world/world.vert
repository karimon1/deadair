#version 330 core
// DEAD AIR - world geometry vertex shader: baked vertex light + style channels, optional
// vertex snapping and affine (non perspective-correct) texture coordinates.
#include "common/retro.glsl"

in vec3 aPos;
in vec3 aNormal;
in vec2 aUV;
in vec3 aLight;
in vec3 aStyled;
in vec3 aStyleColor;
in float aLayer;

uniform mat4 uViewProj;
uniform vec3 uStyle;   // current intensity of the flicker / buzz / pulse light styles
uniform float uSnap;

out vec3 vWorld;
out vec3 vNormal;
out vec3 vLight;
out vec2 vUV;
noperspective out vec2 vUVAffine;
flat out float vLayer;

void main() {
    vWorld = aPos;
    vNormal = aNormal;
    vLight = aLight + aStyleColor * dot(aStyled, uStyle);
    vUV = aUV;
    vUVAffine = aUV;
    vLayer = aLayer;
    gl_Position = snapVertex(uViewProj * vec4(aPos, 1.0), uSnap);
}
