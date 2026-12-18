#version 330 core
// DEAD AIR - soft-edged (but dithered, never smooth) contact shadow.
#include "common/noise.glsl"
in vec2 vUV;
uniform float uStrength;
out vec4 fragColor;
void main() {
    float r = length(vUV * 2.0 - 1.0);
    float a = smoothstep(1.0, 0.3, r) * uStrength;
    a *= step(0.25, hash12(floor(gl_FragCoord.xy * 0.5)) * 0.5 + a);
    if (a < 0.01) discard;
    fragColor = vec4(0.0, 0.0, 0.0, a * 0.75);
}
