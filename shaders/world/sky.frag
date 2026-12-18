#version 330 core
// DEAD AIR - procedural sky: a jaundiced gradient, smeared cloud bands and an enormous pale
// disc that is probably the sun. Broadcast scanlines are baked into the sky itself.
#include "common/noise.glsl"

in vec3 vWorld;
uniform vec3 uCamPos;
uniform float uTime;
uniform vec3 uSkyTint;
out vec4 fragColor;

void main() {
    vec3 dir = normalize(vWorld - uCamPos);
    float h = clamp(dir.y, -0.2, 1.0);
    vec3 horizon = uSkyTint * vec3(1.25, 1.2, 0.85);
    vec3 zenith = vec3(0.04, 0.12, 0.13);
    vec3 col = mix(horizon, zenith, pow(max(h, 0.0), 0.6));

    // cloud bands, stretched in one direction
    vec2 p = dir.xz / max(dir.y, 0.08);
    float c = fbm2(vec2(p.x * 0.6 + uTime * 0.02, p.y * 2.5));
    col = mix(col, uSkyTint * 0.55, smoothstep(0.45, 0.8, c) * 0.7);

    // the disc
    vec3 sunDir = normalize(vec3(0.3, 0.85, -0.4));
    float d = acos(clamp(dot(dir, sunDir), -1.0, 1.0));
    float disc = smoothstep(0.16, 0.15, d);
    float rings = step(0.5, fract(d * 40.0 - uTime * 0.3)) * smoothstep(0.35, 0.16, d);
    col = mix(col, vec3(1.0, 0.98, 0.85), disc * (0.85 + 0.15 * sin(uTime * 3.0)));
    col += vec3(0.25, 0.3, 0.1) * rings * 0.35;

    // scanlines in screen space
    col *= 0.88 + 0.12 * step(0.5, fract(gl_FragCoord.y * 0.5));
    fragColor = vec4(col, 1.0);
}
