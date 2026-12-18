// DEAD AIR - exponential distance fog (thick institutional haze).
uniform vec3 uFogColor;
uniform float uFogDensity;
vec3 applyFog(vec3 color, float dist) {
    float f = 1.0 - exp(-dist * uFogDensity);
    return mix(color, uFogColor, clamp(f, 0.0, 1.0));
}
