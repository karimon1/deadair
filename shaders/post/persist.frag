#version 330 core
// DEAD AIR - post pass 4: frame persistence. Bright parts of previous frames linger like a
// slow phosphor or a cheap frame-buffer effect; dark areas recover immediately.
in vec2 vUV;
uniform sampler2D uSrc;
uniform sampler2D uHistory;
uniform float uAmount;
out vec4 fragColor;
void main() {
    vec3 cur = texture(uSrc, vUV).rgb;
    vec3 hist = texture(uHistory, vUV).rgb;
    vec3 ghost = max(cur, hist * 0.9);
    fragColor = vec4(mix(cur, ghost, clamp(uAmount, 0.0, 0.95)), 1.0);
}
