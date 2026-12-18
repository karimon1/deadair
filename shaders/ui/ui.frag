#version 330 core
// DEAD AIR - interface fragment shader. The atlas stores font coverage in the red channel and a
// solid white block for flat rectangles. aPos.z (unused) keeps the vertex layout shared.
in vec2 vUV;
in vec4 vColor;
uniform sampler2D uAtlas;
out vec4 fragColor;
void main() {
    float cov = texture(uAtlas, vUV).r;
    fragColor = vec4(vColor.rgb, vColor.a * cov);
}
