// DEAD AIR - dynamic point lights (muzzle flashes, explosions, projectiles). Up to 8 per draw.
uniform vec4 uDynPos[8];    // xyz position, w radius
uniform vec4 uDynColor[8];  // rgb color
uniform int uDynCount;
vec3 dynamicLight(vec3 p, vec3 n) {
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 8; ++i) {
        if (i >= uDynCount) break;
        vec3 d = uDynPos[i].xyz - p;
        float dist = length(d);
        float att = max(0.0, 1.0 - dist / uDynPos[i].w);
        float ndl = dot(n, n) > 0.5 ? max(dot(n, d / max(dist, 0.001)) * 0.75 + 0.25, 0.0) : 1.0;
        sum += uDynColor[i].rgb * att * att * ndl;
    }
    return sum;
}
