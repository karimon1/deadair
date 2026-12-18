#version 330 core
// DEAD AIR - final pass when the CRT stage is disabled: plain copy to the window.
in vec2 vUV;
uniform sampler2D uSrc;
out vec4 fragColor;
void main() { fragColor = vec4(texture(uSrc, vUV).rgb, 1.0); }
