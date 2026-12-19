// DEAD AIR - procedural sound synthesis. Every sound in the game is generated at startup:
// filtered noise, FM zaps, test tones and hum, at a deliberately lo-fi 22 kHz.
#pragma once

#include <cstdint>
#include <vector>

namespace da {

enum SoundId {
    SND_STEP1 = 0, SND_STEP2, SND_STEP3, SND_STEP4,
    SND_JUMP, SND_LAND, SND_PAD,
    SND_FIRE_NOISE, SND_FIRE_MORTAR, SND_FIRE_SNIPER, SND_FIRE_STATIC, SND_FIRE_SHORTWAVE,
    SND_EXPLOSION, SND_IMPACT, SND_FLESH, SND_HIT, SND_HEADSHOT, SND_KILL, SND_PAIN, SND_DEATH,
    SND_PICKUP_HEALTH, SND_PICKUP_WEAPON, SND_PICKUP_ARMOR, SND_RESPAWN,
    SND_UI_MOVE, SND_UI_SELECT, SND_UI_BACK, SND_COUNTDOWN, SND_MATCH_START, SND_MATCH_END,
    SND_LOOP_HUM, SND_LOOP_DRONE, SND_LOOP_STATIC, SND_LOOP_ROCKET,
    SND_COUNT
};

namespace synth {
constexpr int kRate = 22050;
std::vector<int16_t> generate(SoundId id);
bool isLoop(SoundId id);
}  // namespace synth

}  // namespace da
