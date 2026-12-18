#version 330 core
// DEAD AIR - post pass 5 (final): CRT presentation. Barrel curvature, scanlines, aperture
// grille, interlacing (alternate fields), halation and vignette. Written to the window.
#include "common/noise.glsl"

in vec2 vUV;
uniform sampler2D uSrc;
uniform vec2 uResolution;
uniform float uTime;
uniform float uFrame;
uniform float uScanlines;
uniform float uCurvature;
uniform float uInterlace;
uniform float uVignette;
out vec4 fragColor;

vec2 curve(vec2 uv) {
    uv = uv * 2.0 - 1.0;
    vec2 off = abs(uv.yx) / vec2(6.5, 5.0);
    uv = uv + uv * off * off;
    return uv * 0.5 + 0.5;
}

void main() {
    vec2 uv = uCurvature > 0.5 ? curve(vUV) : vUV;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        fragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    vec3 col = texture(uSrc, uv).rgb;
    // halation: cheap 4-tap glow around bright pixels
    vec2 px = 1.5 / uResolution;
    vec3 glow = texture(uSrc, uv + vec2(px.x, 0)).rgb + texture(uSrc, uv - vec2(px.x, 0)).rgb +
                texture(uSrc, uv + vec2(0, px.y)).rgb + texture(uSrc, uv - vec2(0, px.y)).rgb;
    col += max(glow * 0.25 - 0.6, 0.0) * 0.5;

    // scanlines: roughly one per 3 output pixels, darkest between lines
    float lines = uResolution.y / 3.0;
    float s = sin(uv.y * lines * 3.14159265);
    col *= 1.0 - uScanlines * 0.5 * (1.0 - s * s);
    // interlacing: alternate fields dim on alternate frames
    if (uInterlace > 0.5) {
        float field = mod(floor(gl_FragCoord.y), 2.0);
        col *= 1.0 - 0.08 * abs(field - mod(uFrame, 2.0));
    }
    // aperture grille
    float m = mod(gl_FragCoord.x, 3.0);
    vec3 mask = vec3(m < 1.0 ? 1.0 : 0.82, (m >= 1.0 && m < 2.0) ? 1.0 : 0.82, m >= 2.0 ? 1.0 : 0.82);
    col *= mix(vec3(1.0), mask, uScanlines * 0.6);
    col *= 1.0 + uScanlines * 0.25;  // compensate brightness lost to the mask
    // vignette
    vec2 v = uv * (1.0 - uv.yx);
    col *= mix(1.0, pow(clamp(v.x * v.y * 18.0, 0.0, 1.0), 0.35), uVignette);
    fragColor = vec4(col, 1.0);
}
