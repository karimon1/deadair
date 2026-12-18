// DEAD AIR - small deterministic PRNG (xorshift64*).
#pragma once
#include <cstdint>

namespace da {
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed = 0x9E3779B97F4A7C15ull) : s(seed ? seed : 1) {}
    uint64_t next() {
        s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
        return s * 2685821657736338717ull;
    }
    uint32_t nextU32() { return (uint32_t)(next() >> 32); }
    float uniform() { return (float)(nextU32() >> 8) * (1.0f / 16777216.0f); }   // [0,1)
    float range(float a, float b) { return a + (b - a) * uniform(); }
    int rangeInt(int a, int b) { return a + (int)(nextU32() % (uint32_t)(b - a + 1)); }  // inclusive
};
// Stateless hash noise helpers for procedural content.
inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16;
    return x;
}
inline float hash01(uint32_t x) { return (hash32(x) >> 8) * (1.0f / 16777216.0f); }
}  // namespace da
