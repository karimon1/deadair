#include "audio/synth.h"

#include <algorithm>
#include <cmath>

#include "core/rng.h"

namespace da::synth {

namespace {
constexpr float kTau = 6.28318530718f;
using Buf = std::vector<float>;

Buf make(float seconds) { return Buf((size_t)(seconds * kRate), 0.0f); }
float tsec(size_t i) { return (float)i / kRate; }
float env(float t, float attack, float decay) {
    if (t < attack) return t / attack;
    return std::exp(-(t - attack) / decay);
}

struct OnePole {  // simple low-pass
    float z = 0;
    float process(float x, float cutoffHz) {
        float a = 1.0f - std::exp(-kTau * cutoffHz / kRate);
        z += a * (x - z);
        return z;
    }
};

float square(float ph) { return std::fmod(ph, 1.0f) < 0.5f ? 1.0f : -1.0f; }
float saw(float ph) { return 2.0f * std::fmod(ph, 1.0f) - 1.0f; }

void bitcrush(Buf& b, int bits, int hold) {
    float q = (float)(1 << (bits - 1));
    float last = 0;
    for (size_t i = 0; i < b.size(); ++i) {
        if (i % (size_t)hold == 0) last = std::round(b[i] * q) / q;
        b[i] = last;
    }
}

void normalize(Buf& b, float peak) {
    float m = 1e-6f;
    for (float v : b) m = std::max(m, std::fabs(v));
    for (float& v : b) v = v / m * peak;
}

void addTone(Buf& b, float start, float dur, float f0, float f1, float amp, int wave, float decay) {
    size_t s = (size_t)(start * kRate), n = (size_t)(dur * kRate);
    float ph = 0;
    for (size_t i = 0; i < n && s + i < b.size(); ++i) {
        float t = tsec(i), k = t / dur;
        float f = f0 * std::pow(f1 / f0, k);
        ph += f / kRate;
        float w = wave == 0 ? std::sin(ph * kTau) : (wave == 1 ? square(ph) * 0.5f : saw(ph) * 0.5f);
        float e = std::min(1.0f, t / 0.004f) * (decay > 0 ? std::exp(-t / decay) : 1.0f) * std::min(1.0f, (dur - t) / 0.01f);
        b[s + i] += w * amp * e;
    }
}

Buf step(uint32_t seed) {
    Buf b = make(0.12f);
    Rng r(seed);
    OnePole lp;
    for (size_t i = 0; i < b.size(); ++i) {
        float t = tsec(i);
        float n = lp.process(r.range(-1, 1), 900.0f + seed % 4 * 150.0f);
        b[i] = n * env(t, 0.002f, 0.025f) * 2.5f + std::sin(kTau * 75 * t) * env(t, 0.001f, 0.03f) * 0.6f;
    }
    normalize(b, 0.5f);
    return b;
}

Buf noiseBurst(float dur, float cutoff, float decay, uint32_t seed) {
    Buf b = make(dur);
    Rng r(seed);
    OnePole lp;
    for (size_t i = 0; i < b.size(); ++i) {
        float t = tsec(i);
        b[i] = lp.process(r.range(-1, 1), cutoff) * env(t, 0.003f, decay);
    }
    return b;
}
}  // namespace

bool isLoop(SoundId id) { return id >= SND_LOOP_HUM; }

std::vector<int16_t> generate(SoundId id) {
    Buf b;
    Rng rng(9000 + (uint64_t)id);
    switch (id) {
        case SND_STEP1: case SND_STEP2: case SND_STEP3: case SND_STEP4:
            b = step(100 + (uint32_t)id);
            break;
        case SND_JUMP:
            b = make(0.16f);
            addTone(b, 0, 0.14f, 170, 260, 0.5f, 1, 0.08f);
            addTone(b, 0, 0.14f, 340, 520, 0.2f, 0, 0.06f);
            normalize(b, 0.45f);
            break;
        case SND_LAND: {
            b = noiseBurst(0.2f, 400, 0.05f, 7);
            addTone(b, 0, 0.18f, 70, 45, 0.8f, 0, 0.06f);
            normalize(b, 0.6f);
            break;
        }
        case SND_PAD: {
            b = make(0.55f);
            addTone(b, 0, 0.5f, 110, 900, 0.5f, 1, 0.3f);
            addTone(b, 0.01f, 0.5f, 113, 930, 0.4f, 2, 0.3f);
            Buf w = noiseBurst(0.55f, 2500, 0.25f, 3);
            for (size_t i = 0; i < b.size(); ++i) b[i] += w[i] * 0.5f;
            normalize(b, 0.6f);
            break;
        }
        case SND_FIRE_NOISE: {
            b = noiseBurst(0.12f, 5000, 0.03f, 11);
            addTone(b, 0, 0.06f, 1400, 600, 0.6f, 1, 0.02f);
            addTone(b, 0, 0.1f, 120, 60, 0.6f, 0, 0.03f);
            bitcrush(b, 6, 2);
            normalize(b, 0.55f);
            break;
        }
        case SND_FIRE_MORTAR: {
            b = noiseBurst(0.45f, 1200, 0.15f, 13);
            addTone(b, 0, 0.3f, 90, 40, 1.0f, 0, 0.1f);
            addTone(b, 0.02f, 0.35f, 500, 150, 0.25f, 2, 0.12f);
            normalize(b, 0.7f);
            break;
        }
        case SND_FIRE_RIFLE: {
            // FM zap with a metallic tail and a crude echo
            b = make(0.9f);
            float pc = 0, pm = 0;
            for (size_t i = 0; i < b.size(); ++i) {
                float t = tsec(i);
                float fc = 1500.0f * std::exp(-t * 6.0f) + 90.0f;
                pm += fc * 2.37f / kRate;
                float idx = 6.0f * std::exp(-t * 4.0f);
                pc += fc / kRate;
                b[i] = std::sin(kTau * pc + idx * std::sin(kTau * pm)) * env(t, 0.002f, 0.18f);
            }
            Buf echo = b;
            size_t d = (size_t)(0.11f * kRate);
            for (size_t i = d; i < b.size(); ++i) b[i] += echo[i - d] * 0.35f;
            bitcrush(b, 7, 1);
            normalize(b, 0.6f);
            break;
        }
        case SND_FIRE_STATIC:
        case SND_FIRE_SHORTWAVE: {
            const bool shorty = id == SND_FIRE_SHORTWAVE;
            b = noiseBurst(shorty ? 0.19f : 0.24f, shorty ? 3900.0f : 3000.0f, 0.055f, shorty ? 31 : 29);
            addTone(b, 0, 0.16f, shorty ? 155.0f : 115.0f, 52.0f, 0.95f, 0, 0.055f); // low report
            addTone(b, 0.006f, 0.11f, shorty ? 2100.0f : 1450.0f, 380.0f, 0.48f, 1, 0.024f); // hard crack
            addTone(b, 0.025f, 0.075f, 720.0f, 260.0f, 0.3f, 2, 0.04f); // bolt and spring
            normalize(b, 0.62f);
            break;
        }
        case SND_EXPLOSION: {
            b = make(1.6f);
            OnePole lp;
            for (size_t i = 0; i < b.size(); ++i) {
                float t = tsec(i);
                float cutoff = 4000.0f * std::exp(-t * 3.0f) + 120.0f;
                b[i] = lp.process(rng.range(-1, 1), cutoff) * env(t, 0.003f, 0.45f) * 1.6f +
                       std::sin(kTau * (48.0f - t * 12.0f) * t) * env(t, 0.005f, 0.35f) * 0.8f;
            }
            bitcrush(b, 8, 2);
            normalize(b, 0.85f);
            break;
        }
        case SND_IMPACT:
            b = noiseBurst(0.08f, 3500, 0.015f, 17);
            normalize(b, 0.35f);
            break;
        case SND_HIT:
            b = make(0.07f);
            addTone(b, 0, 0.06f, 1900, 1900, 0.6f, 0, 0.03f);
            normalize(b, 0.4f);
            break;
        case SND_KILL:
            b = make(0.3f);
            addTone(b, 0, 0.1f, 880, 880, 0.5f, 1, 0.05f);
            addTone(b, 0.1f, 0.18f, 1320, 1320, 0.5f, 1, 0.08f);
            normalize(b, 0.4f);
            break;
        case SND_PAIN: {
            b = make(0.22f);
            float ph = 0;
            for (size_t i = 0; i < b.size(); ++i) {
                float t = tsec(i);
                ph += (260.0f + std::sin(t * 90.0f) * 60.0f) / kRate;
                b[i] = std::tanh(saw(ph) * 4.0f) * env(t, 0.005f, 0.07f) + rng.range(-0.2f, 0.2f) * env(t, 0.0f, 0.05f);
            }
            normalize(b, 0.45f);
            break;
        }
        case SND_DEATH: {
            // tape stop: the voice of the set winding down, then static
            b = make(1.2f);
            float ph1 = 0, ph2 = 0;
            for (size_t i = 0; i < b.size(); ++i) {
                float t = tsec(i);
                float k = std::max(0.0f, 1.0f - t / 0.8f);
                ph1 += 420.0f * k * k / kRate;
                ph2 += 630.0f * k * k / kRate;
                float tone = (saw(ph1) + saw(ph2) * 0.6f) * (t < 0.8f ? 1.0f : 0.0f) * 0.4f;
                float stat = rng.range(-1, 1) * std::max(0.0f, t - 0.6f) * std::exp(-(t - 0.6f) * 3.0f);
                b[i] = tone + stat * 0.9f;
            }
            bitcrush(b, 6, 3);
            normalize(b, 0.55f);
            break;
        }
        case SND_PICKUP_HEALTH:
            b = make(0.35f);
            addTone(b, 0.0f, 0.1f, 660, 660, 0.5f, 0, 0.06f);
            addTone(b, 0.08f, 0.1f, 880, 880, 0.5f, 0, 0.06f);
            addTone(b, 0.16f, 0.16f, 1320, 1320, 0.5f, 0, 0.08f);
            normalize(b, 0.4f);
            break;
        case SND_PICKUP_WEAPON: {
            b = noiseBurst(0.4f, 6000, 0.02f, 19);
            addTone(b, 0.03f, 0.35f, 220, 220, 0.4f, 1, 0.15f);
            addTone(b, 0.03f, 0.35f, 277, 277, 0.3f, 1, 0.15f);
            addTone(b, 0.03f, 0.35f, 330, 330, 0.3f, 1, 0.15f);
            normalize(b, 0.5f);
            break;
        }
        case SND_PICKUP_ARMOR:
            b = make(0.4f);
            addTone(b, 0, 0.38f, 110, 165, 0.6f, 2, 0.15f);
            addTone(b, 0, 0.38f, 220, 330, 0.3f, 1, 0.12f);
            normalize(b, 0.5f);
            break;
        case SND_RESPAWN: {
            b = make(0.7f);
            OnePole lp;
            for (size_t i = 0; i < b.size(); ++i) {
                float t = tsec(i), k = t / 0.7f;
                b[i] = lp.process(rng.range(-1, 1), 300 + k * 4000) * k * (1.0f - std::pow(k, 8.0f));
            }
            addTone(b, 0.45f, 0.25f, 1000, 1000, 0.3f, 0, 0.1f);
            normalize(b, 0.45f);
            break;
        }
        case SND_UI_MOVE:
            b = make(0.03f);
            addTone(b, 0, 0.025f, 2200, 2200, 0.5f, 1, 0.01f);
            normalize(b, 0.25f);
            break;
        case SND_UI_SELECT:
            b = make(0.2f);
            addTone(b, 0, 0.08f, 1000, 1000, 0.5f, 0, 0);
            addTone(b, 0.08f, 0.1f, 1500, 1500, 0.5f, 0, 0.05f);
            normalize(b, 0.35f);
            break;
        case SND_UI_BACK:
            b = make(0.12f);
            addTone(b, 0, 0.1f, 700, 450, 0.5f, 1, 0.05f);
            normalize(b, 0.3f);
            break;
        case SND_COUNTDOWN:
            b = make(0.25f);
            addTone(b, 0, 0.22f, 1000, 1000, 0.6f, 0, 0);
            normalize(b, 0.4f);
            break;
        case SND_MATCH_START: {
            // station ident: a rising chord of square waves over a test tone
            b = make(1.6f);
            float notes[] = {261.6f, 329.6f, 392.0f, 493.9f};
            for (int i = 0; i < 4; ++i) addTone(b, i * 0.15f, 1.4f - i * 0.15f, notes[i], notes[i], 0.25f, 1, 0.6f);
            addTone(b, 0, 1.5f, 1000, 1000, 0.08f, 0, 0);
            normalize(b, 0.55f);
            break;
        }
        case SND_MATCH_END: {
            b = make(2.6f);
            float notes[] = {523.3f, 440.0f, 349.2f, 261.6f};
            for (int i = 0; i < 4; ++i) addTone(b, i * 0.25f, 0.4f, notes[i], notes[i], 0.35f, 1, 0.2f);
            addTone(b, 1.05f, 1.5f, 1000, 1000, 0.35f, 0, 0.6f);
            normalize(b, 0.55f);
            break;
        }
        case SND_LOOP_HUM: {
            // 1 s of mains hum + ballast buzz: exactly 60 cycles so it loops seamlessly
            b = make(1.0f);
            for (size_t i = 0; i < b.size(); ++i) {
                float t = tsec(i);
                b[i] = std::sin(kTau * 60 * t) * 0.5f + std::sin(kTau * 120 * t) * 0.35f + square(180 * t) * 0.08f +
                       std::sin(kTau * 240 * t) * 0.12f;
            }
            normalize(b, 0.35f);
            break;
        }
        case SND_LOOP_DRONE: {
            // 4 s facility drone: integer cycle counts for seamless looping
            b = make(4.0f);
            OnePole lp;
            Buf noise(b.size());
            for (size_t i = 0; i < b.size(); ++i) noise[i] = lp.process(rng.range(-1, 1), 180.0f);
            for (size_t i = 0; i < b.size(); ++i) {
                float t = tsec(i);
                float lfo = 0.6f + 0.4f * std::sin(kTau * 0.25f * t);
                // crossfade the noise ends so the loop point is inaudible
                float x = (float)i / (float)b.size();
                float n = noise[i] * (1 - x) + noise[(i + b.size() / 2) % b.size()] * x;
                b[i] = (std::sin(kTau * 55 * t) * 0.5f + std::sin(kTau * 82.5f * t) * 0.3f + std::sin(kTau * 110.25f * t) * 0.15f) *
                           lfo + n * 2.0f;
            }
            normalize(b, 0.5f);
            break;
        }
        case SND_LOOP_STATIC:
            b = make(1.0f);
            for (float& v : b) v = rng.range(-1, 1);
            bitcrush(b, 5, 2);
            normalize(b, 0.4f);
            break;
        case SND_LOOP_ROCKET: {
            b = make(0.5f);
            OnePole lp;
            for (size_t i = 0; i < b.size(); ++i) {
                float t = tsec(i);
                b[i] = lp.process(rng.range(-1, 1), 900) * 2.0f + square(90 * t) * 0.15f;
            }
            normalize(b, 0.4f);
            break;
        }
        default:
            b = make(0.05f);
            break;
    }
    std::vector<int16_t> out(b.size());
    for (size_t i = 0; i < b.size(); ++i) out[i] = (int16_t)std::lround(std::clamp(b[i], -1.0f, 1.0f) * 32000.0f);
    return out;
}

}  // namespace da::synth
