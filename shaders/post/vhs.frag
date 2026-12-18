#version 330 core
// DEAD AIR - post pass 3: videotape degradation.
//   * horizontal signal distortion: per-line jitter and a slowly rolling tracking band
//   * chroma bleed: color information smeared horizontally (YIQ), luma kept sharper
//   * analog noise: grain, dropouts, head-switching noise at the bottom of the frame
//   * signal loss: blends into full static with rolling sync bars
#include "common/noise.glsl"

in vec2 vUV;
uniform sampler2D uSrc;
uniform sampler2D uNoise;
uniform vec2 uResolution;
uniform float uTime;
uniform float uFrame;
uniform float uBleed;
uniform float uNoiseAmt;
uniform float uDistort;
uniform float uSignalLoss;
uniform float uGlitch;
out vec4 fragColor;

vec3 rgb2yiq(vec3 c) {
    return vec3(dot(c, vec3(0.299, 0.587, 0.114)), dot(c, vec3(0.596, -0.274, -0.322)), dot(c, vec3(0.211, -0.523, 0.312)));
}
vec3 yiq2rgb(vec3 y) {
    return vec3(y.x + 0.956 * y.y + 0.621 * y.z, y.x - 0.272 * y.y - 0.647 * y.z, y.x - 1.106 * y.y + 1.703 * y.z);
}

void main() {
    vec2 uv = vUV;
    float line = floor(uv.y * 480.0);
    float distort = uDistort + uGlitch * 2.0 + uSignalLoss;

    // tracking band rolling down the picture
    float band = fract(uTime * 0.07);
    float inBand = smoothstep(0.05, 0.0, abs(uv.y - band)) * distort;
    float jitter = (hash12(vec2(line, floor(uTime * 30.0))) - 0.5) * 0.0018 * distort;
    jitter += inBand * (hash12(vec2(line * 0.37, uTime)) - 0.3) * 0.02;
    jitter += sin(uv.y * 30.0 + uTime * 4.0) * 0.0006 * distort;  // slow wobble
    // momentary sync glitch shifts whole blocks
    jitter += uGlitch * step(0.7, hash12(vec2(floor(uv.y * 12.0), floor(uTime * 20.0)))) * 0.05;
    uv.x += jitter;

    // chroma bleed: sample I/Q across a wide horizontal kernel, Y across a narrow one
    vec2 px = vec2(1.0 / uResolution.x, 0.0);
    float spread = 1.0 + uBleed * 6.0;
    vec3 yiq = vec3(0.0);
    float wsum = 0.0;
    for (int i = -3; i <= 3; ++i) {
        float w = 1.0 - abs(float(i)) / 4.0;
        vec3 s = rgb2yiq(texture(uSrc, uv + px * float(i) * spread).rgb);
        yiq.yz += s.yz * w;
        wsum += w;
    }
    yiq.yz /= wsum;
    vec3 sharp = rgb2yiq(texture(uSrc, uv).rgb);
    vec3 soft = rgb2yiq(texture(uSrc, uv + px * spread * 0.5).rgb);
    yiq.x = mix(sharp.x, (sharp.x + soft.x) * 0.5, uBleed * 0.6);
    yiq.yz *= 1.0 + uBleed * 0.2;  // tape oversaturates the smear slightly
    vec3 col = yiq2rgb(yiq);

    // analog noise
    vec2 nuv = gl_FragCoord.xy / 128.0 + vec2(hash11(uFrame), hash11(uFrame + 7.0));
    float grain = texture(uNoise, nuv).r - 0.5;
    col += grain * 0.12 * uNoiseAmt;
    float dropout = step(0.9985 - uNoiseAmt * 0.001, hash12(vec2(floor(uv.y * 240.0), floor(uTime * 15.0) + floor(uv.x * 3.0))));
    col = mix(col, vec3(0.9), dropout * uNoiseAmt);
    // head-switching noise at the bottom
    float head = smoothstep(0.025, 0.0, vUV.y) * (uNoiseAmt + uDistort) * 0.5;
    col = mix(col, vec3(hash12(gl_FragCoord.xy + uTime)), head);
    uv.x += head * 0.03;

    // signal loss: full static and rolling bars
    if (uSignalLoss > 0.0) {
        float st = hash12(floor(gl_FragCoord.xy * 0.5) + floor(uTime * 40.0) * 13.0);
        float bars = 0.6 + 0.4 * step(0.5, fract(vUV.y * 3.0 + uTime * 0.8));
        col = mix(col, vec3(st) * bars, clamp(uSignalLoss, 0.0, 1.0));
    }
    fragColor = vec4(col, 1.0);
}
