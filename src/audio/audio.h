// DEAD AIR - OpenAL Soft audio: 3D positional sound effects, looping ambience emitters
// (fluorescent hum at buzzing fixtures, facility drone), UI sounds and volume categories.
// If no audio device is available the game keeps running silently.
#pragma once

#include <cstdint>
#include <vector>

#include "audio/synth.h"
#include "core/math.h"

namespace da {

enum class AudioBus { Sfx = 0, Ambience, Ui, Count };

class Audio {
public:
    bool init();
    void shutdown();
    bool available() const { return ctx_ != nullptr; }
    void setListener(const Vec3& pos, const Vec3& forward, const Vec3& vel);
    void play(SoundId id, const Vec3& pos, float gain = 1.0f, float pitch = 1.0f);
    void play2D(SoundId id, float gain = 1.0f, float pitch = 1.0f, AudioBus bus = AudioBus::Sfx);
    // Looping emitters; returns a handle (-1 on failure).
    int startLoop(SoundId id, const Vec3& pos, float gain, bool relative, AudioBus bus, float refDist = 96.0f);
    void setLoop(int handle, const Vec3& pos, float gain);
    void stopLoop(int handle);
    void stopAllLoops();
    void update();  // re-applies volumes, reclaims finished one-shots

    float master = 0.8f;
    float bus[(int)AudioBus::Count] = {1.0f, 0.7f, 0.8f};

private:
    struct Loop {
        unsigned src = 0;
        float gain = 1;
        AudioBus bus = AudioBus::Ambience;
        bool active = false;
    };
    struct Voice {
        unsigned src = 0;
        float gain = 1;
        AudioBus bus = AudioBus::Sfx;
    };
    unsigned grabVoice();
    void* device_ = nullptr;
    void* ctx_ = nullptr;
    unsigned buffers_[SND_COUNT] = {};
    std::vector<Voice> voices_;
    std::vector<Loop> loops_;
};

}  // namespace da
