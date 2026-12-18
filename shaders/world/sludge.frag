#version 330 core
// DEAD AIR - reflective toxic sludge. Two scrolling distorted texture layers, a fresnel
// reflection of the sky tint with fake specular streaks, and a self-illuminated glow.
#include "common/noise.glsl"
#include "common/fog.glsl"

in vec3 vWorld;
uniform sampler2DArray uTex;
uniform float uLayer;
uniform float uTime;
uniform vec3 uCamPos;
uniform vec3 uSkyTint;
out vec4 fragColor;

void main() {
    vec2 base = vWorld.xz / 96.0;
    vec2 warp = vec2(vnoise(base * 3.0 + uTime * 0.3), vnoise(base * 3.0 - uTime * 0.25)) * 0.25;
    vec3 a = texture(uTex, vec3(base + warp + vec2(uTime * 0.03, 0.0), uLayer)).rgb;
    vec3 b = texture(uTex, vec3(base * 1.7 - warp + vec2(0.0, uTime * 0.05), uLayer)).rgb;
    vec3 col = (a + b) * 0.55;

    vec3 view = normalize(uCamPos - vWorld);
    float fres = pow(1.0 - clamp(view.y, 0.0, 1.0), 3.0);
    vec3 refl = uSkyTint * 0.9 + vec3(0.3) * step(0.92, vnoise(vec2(vWorld.x * 0.02 + uTime * 0.4, vWorld.z * 0.2)));
    col = mix(col, refl, fres * 0.6);
    col += vec3(0.15, 0.4, 0.05) * (0.6 + 0.4 * sin(uTime * 2.0 + vWorld.x * 0.03));

    float dist = length(vWorld - uCamPos);
    fragColor = vec4(applyFog(col, dist * 0.6), 1.0);
}
