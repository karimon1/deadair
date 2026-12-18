// DEAD AIR - late-90s rendering artifacts.
// Vertex snapping: quantize clip-space positions to a coarse virtual grid (wobbly geometry).
vec4 snapVertex(vec4 clip, float gridRes) {
    if (gridRes <= 0.0) return clip;
    vec2 ndc = clip.xy / clip.w;
    ndc = floor(ndc * gridRes + 0.5) / gridRes;
    return vec4(ndc * clip.w, clip.zw);
}
// 4x4 ordered dither toward a 5-6-5 style palette.
vec3 ditherQuantize(vec3 c, vec2 fragCoord, float levels) {
    const float bayer[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    ivec2 ip = ivec2(mod(fragCoord, 4.0));
    float t = bayer[ip.y * 4 + ip.x] / 16.0 - 0.5;
    return floor(c * levels + t + 0.5) / levels;
}
