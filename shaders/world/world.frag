#version 330 core
// DEAD AIR - world surface shading. Low-res nearest textures, vertex lighting, emissive masks
// (alpha) for screens and fluorescent panels, dynamic lights and haze.
#include "common/noise.glsl"
#include "common/fog.glsl"
#include "common/lighting.glsl"
#include "common/retro.glsl"

in vec3 vWorld;
in vec3 vNormal;
in vec3 vLight;
in vec2 vUV;
noperspective in vec2 vUVAffine;
flat in float vLayer;

uniform sampler2DArray uTex;
uniform sampler2D uNoise;
uniform float uTime;
uniform vec3 uCamPos;
uniform float uAffine;

out vec4 fragColor;

const float MAT_CRTWALL = 8.0;
const float MAT_LIGHTPANEL = 9.0;
const float MAT_PADMAT = 15.0;

void main() {
    vec2 uv = mix(vUV, vUVAffine, uAffine);
    vec4 tex = texture(uTex, vec3(uv, vLayer));

    vec3 light = vLight + dynamicLight(vWorld, vNormal);
    // crush the shadows, let highlights blow out a little
    light = pow(max(light, vec3(0.0)), vec3(1.15)) * 1.1;
    vec3 col = tex.rgb * light;

    // emissive pixels (alpha mask)
    float boost = 1.0;
    if (abs(vLayer - MAT_LIGHTPANEL) < 0.5) {
        boost = 1.5;
    } else if (abs(vLayer - MAT_CRTWALL) < 0.5) {
        // each little monitor rolls and flickers on its own schedule
        vec2 cell = floor(uv * 4.0);
        float id = hash12(cell);
        float roll = fract(uv.y * 4.0 - uTime * (0.2 + id * 0.6));
        boost = 0.7 + 0.5 * step(0.15, roll) * (0.6 + 0.4 * vnoise(vec2(id * 50.0, uTime * 12.0)));
        boost *= step(0.08, fract(uTime * 0.13 + id)) ;  // occasional dead screen
        tex.rgb *= 0.85 + 0.3 * hash12(floor(vec2(uv.x * 64.0, uv.y * 64.0 + uTime * 30.0)));
    } else if (abs(vLayer - MAT_PADMAT) < 0.5) {
        boost = 0.9 + 0.6 * fract(-uv.y * 2.0 + uTime * 1.5);
    }
    col = mix(col, tex.rgb * boost, tex.a);

    float dist = length(vWorld - uCamPos);
    col = applyFog(col, dist);
    fragColor = vec4(ditherQuantize(col, gl_FragCoord.xy, 48.0), 1.0);
}
