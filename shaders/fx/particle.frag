#version 330 core
// DEAD AIR - particle shapes. uv.x carries the shape id: [0,1) soft dot, [2,3) hard pixel,
// [4,5) ring, [6,7] beam ribbon.
in vec2 vUV;
in vec4 vColor;
out vec4 fragColor;
void main() {
    float shape = floor(vUV.x * 0.5);
    vec2 p = vec2(vUV.x - shape * 2.0, vUV.y) * 2.0 - 1.0;
    float a;
    if (shape < 0.5) {
        a = smoothstep(1.0, 0.2, length(p));
    } else if (shape < 1.5) {
        a = 1.0;
    } else if (shape < 2.5) {
        float r = length(p);
        a = smoothstep(0.2, 0.0, abs(r - 0.8)) * step(r, 1.0);
    } else {
        a = exp(-p.y * p.y * 4.0);
    }
    if (a < 0.01) discard;
    fragColor = vec4(vColor.rgb, vColor.a * a);
}
