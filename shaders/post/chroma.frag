#version 330 core
// DEAD AIR - post pass 2: chromatic aberration (radial) plus a constant horizontal
// color-channel misregistration, like a badly aligned tube camera.
in vec2 vUV;
uniform sampler2D uSrc;
uniform vec2 uResolution;
uniform float uAmount;
out vec4 fragColor;

void main() {
    vec2 center = vUV - 0.5;
    vec2 radial = center * dot(center, center) * 0.05 * uAmount;
    vec2 misreg = vec2(1.5 * uAmount / uResolution.x * 1.5, 0.0);
    float r = texture(uSrc, vUV + radial + misreg).r;
    float g = texture(uSrc, vUV).g;
    float b = texture(uSrc, vUV - radial - misreg).b;
    fragColor = vec4(r, g, b, 1.0);
}
