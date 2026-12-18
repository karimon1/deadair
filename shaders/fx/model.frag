#version 330 core
// DEAD AIR - model shading: light probe + dynamic lights, glowing parts, and animated
// television screens. Player heads show a crude face; prop screens show test patterns, static
// or the eye.
#include "common/noise.glsl"
#include "common/fog.glsl"
#include "common/lighting.glsl"
#include "common/retro.glsl"

in vec3 vWorld;
in vec3 vNormal;
in vec2 vUV;
in vec4 vColor;

uniform sampler2D uTex;    // grime
uniform vec3 uLight;       // light probe color at the model
uniform vec3 uTint;        // per-instance tint (player color, ammo type)
uniform float uFlash;      // hit flash
uniform float uTime;
uniform float uSeed;
uniform float uFaceMode;   // 1 = screens show a face (players)
uniform float uFullbright; // first-person weapon gets a lift
uniform vec3 uCamPos;
uniform float uAlpha;

out vec4 fragColor;

vec3 screenFace(vec2 uv) {
    // eyes and a talking slot of a mouth, drawn in phosphor
    float talk = 0.5 + 0.5 * sin(uTime * 9.0 + uSeed * 10.0) * vnoise(vec2(uTime * 3.0, uSeed));
    float eyeY = 0.62;
    float blink = step(0.06, fract(uTime * 0.31 + uSeed));
    float eyes = (step(abs(uv.x - 0.3), 0.08) + step(abs(uv.x - 0.7), 0.08)) * step(abs(uv.y - eyeY), 0.07 * blink);
    float mouth = step(abs(uv.x - 0.5), 0.22) * step(abs(uv.y - 0.27), 0.03 + talk * 0.06);
    float face = clamp(eyes + mouth, 0.0, 1.0);
    float scan = 0.75 + 0.25 * step(0.5, fract(uv.y * 24.0 - uTime * 2.0));
    vec3 bg = uTint * 0.18;
    return mix(bg, uTint * 1.3, face) * scan;
}

vec3 screenProgram(vec2 uv) {
    float prog = floor(hash11(uSeed * 7.13 + floor(uTime * 0.12 + uSeed)) * 4.0);
    if (prog < 1.0) {  // color bars
        float bar = floor(uv.x * 7.0);
        vec3 bars[7] = vec3[7](vec3(0.75), vec3(0.75, 0.75, 0.0), vec3(0.0, 0.75, 0.75), vec3(0.0, 0.75, 0.0),
                               vec3(0.75, 0.0, 0.75), vec3(0.75, 0.0, 0.0), vec3(0.0, 0.0, 0.75));
        return uv.y < 0.25 ? vec3(0.05) : bars[int(clamp(bar, 0.0, 6.0))];
    } else if (prog < 2.0) {  // static
        return vec3(hash12(floor(uv * vec2(48.0, 36.0)) + floor(uTime * 24.0)));
    } else if (prog < 3.0) {  // the eye
        vec2 p = (uv - 0.5) * vec2(1.4, 1.0);
        float r = length(p);
        float iris = smoothstep(0.22, 0.2, r) - smoothstep(0.09, 0.07, r);
        return vec3(0.2, 0.9, 0.5) * (iris + 0.1);
    }
    // scrolling text lines
    float line = step(0.5, hash12(vec2(floor(uv.x * 20.0), floor(uv.y * 10.0 + uTime * 2.0))));
    return vec3(0.3, 1.0, 0.4) * line * step(0.3, fract(uv.y * 10.0 + uTime * 2.0));
}

void main() {
    vec3 base = vColor.rgb;
    float em = vColor.a;
    vec3 col;
    if (em > 0.9) {
        col = uFaceMode > 0.5 ? screenFace(vUV) : screenProgram(vUV);
        col *= 0.85 + 0.15 * hash12(gl_FragCoord.xy + uTime);
    } else if (em > 0.4) {
        // glowing parts use their own color unless the instance supplies a tint (ammo bands)
        col = (uTint.r + uTint.g + uTint.b > 2.99 ? base : uTint) * 1.25;
    } else {
        vec3 n = normalize(vNormal);
        vec3 light = uLight * (0.75 + 0.25 * n.y) + dynamicLight(vWorld, n);
        light = max(light, vec3(uFullbright));
        col = base * texture(uTex, vUV).rgb * light * 1.1;
    }
    col = mix(col, vec3(1.0, 0.25, 0.2), uFlash);
    col = applyFog(col, length(vWorld - uCamPos));
    fragColor = vec4(ditherQuantize(col, gl_FragCoord.xy, 48.0), uAlpha);
}
