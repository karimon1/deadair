#version 330 core
// DEAD AIR - post pass 1: color grading. Crushed blacks, sickly split-toning (cold green-blue
// shadows, jaundiced highlights), reduced saturation, blown highlights and transient flashes.
// Also performs the upscale from the internal render resolution.
in vec2 vUV;
uniform sampler2D uSrc;
uniform float uEnabled;   // 0 = passthrough, 1 = full grade
uniform float uExposure;
uniform float uFlash;     // overexposure flash
uniform float uDamage;    // red signal on damage
out vec4 fragColor;

void main() {
    vec3 c = texture(uSrc, vUV).rgb;
    vec3 g = c * uExposure;
    g = max(g - 0.025, 0.0) * 1.08;            // lift: crush the blacks
    g = pow(g, vec3(1.1, 1.05, 1.18));         // per-channel gamma skews the hue
    float l = dot(g, vec3(0.299, 0.587, 0.114));
    vec3 shadowTint = vec3(0.78, 0.97, 1.06);
    vec3 highTint = vec3(1.1, 1.07, 0.8);
    g *= mix(shadowTint, highTint, smoothstep(0.08, 0.75, l));
    g = mix(vec3(l), g, 0.82);                 // drain saturation
    // highlights clip hard, like a cheap camera pointed at a light
    g += max(g - 0.85, 0.0) * 0.9;
    g += uFlash * (0.5 + g);
    g = mix(g, vec3(l * 1.5, l * 0.15, l * 0.2), clamp(uDamage, 0.0, 1.0) * 0.55);
    fragColor = vec4(mix(c, g, uEnabled), 1.0);
}
