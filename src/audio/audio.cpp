#include "audio/audio.h"

#include <AL/al.h>
#include <AL/alc.h>

#include "core/log.h"

namespace da {

bool Audio::init() {
    ALCdevice* dev = alcOpenDevice(nullptr);
    if (!dev) {
        LOGW("audio: no OpenAL device; running silent");
        return false;
    }
    ALCcontext* ctx = alcCreateContext(dev, nullptr);
    if (!ctx || !alcMakeContextCurrent(ctx)) {
        LOGW("audio: context creation failed; running silent");
        if (ctx) alcDestroyContext(ctx);
        alcCloseDevice(dev);
        return false;
    }
    device_ = dev;
    ctx_ = ctx;
    alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);
    alGenBuffers(SND_COUNT, buffers_);
    for (int i = 0; i < SND_COUNT; ++i) {
        auto pcm = synth::generate((SoundId)i);
        alBufferData(buffers_[i], AL_FORMAT_MONO16, pcm.data(), (ALsizei)(pcm.size() * 2), synth::kRate);
    }
    voices_.resize(40);
    for (auto& v : voices_) alGenSources(1, &v.src);
    LOGI("audio: OpenAL '%s', %d procedural sounds", alcGetString(dev, ALC_DEVICE_SPECIFIER), SND_COUNT);
    return alGetError() == AL_NO_ERROR;
}

void Audio::shutdown() {
    if (!ctx_) return;
    stopAllLoops();
    for (auto& v : voices_) alDeleteSources(1, &v.src);
    for (auto& l : loops_)
        if (l.src) alDeleteSources(1, &l.src);
    voices_.clear();
    loops_.clear();
    alDeleteBuffers(SND_COUNT, buffers_);
    alcMakeContextCurrent(nullptr);
    alcDestroyContext((ALCcontext*)ctx_);
    alcCloseDevice((ALCdevice*)device_);
    ctx_ = device_ = nullptr;
}

void Audio::setListener(const Vec3& pos, const Vec3& fwd, const Vec3& vel) {
    if (!ctx_) return;
    alListener3f(AL_POSITION, pos.x, pos.y, pos.z);
    alListener3f(AL_VELOCITY, vel.x * 0.3f, vel.y * 0.3f, vel.z * 0.3f);
    float ori[6] = {fwd.x, fwd.y, fwd.z, 0, 1, 0};
    alListenerfv(AL_ORIENTATION, ori);
    alListenerf(AL_GAIN, master);
}

unsigned Audio::grabVoice() {
    for (auto& v : voices_) {
        ALint st;
        alGetSourcei(v.src, AL_SOURCE_STATE, &st);
        if (st != AL_PLAYING) return (unsigned)(&v - voices_.data());
    }
    return 0;  // steal the oldest slot
}

void Audio::play(SoundId id, const Vec3& pos, float gain, float pitch) {
    if (!ctx_) return;
    unsigned vi = grabVoice();
    Voice& v = voices_[vi];
    alSourceStop(v.src);
    alSourcei(v.src, AL_BUFFER, (ALint)buffers_[id]);
    alSourcei(v.src, AL_SOURCE_RELATIVE, AL_FALSE);
    alSource3f(v.src, AL_POSITION, pos.x, pos.y, pos.z);
    alSourcef(v.src, AL_REFERENCE_DISTANCE, 160.0f);
    alSourcef(v.src, AL_MAX_DISTANCE, 4000.0f);
    alSourcef(v.src, AL_ROLLOFF_FACTOR, 1.0f);
    alSourcef(v.src, AL_PITCH, pitch);
    alSourcei(v.src, AL_LOOPING, AL_FALSE);
    v.gain = gain;
    v.bus = AudioBus::Sfx;
    alSourcef(v.src, AL_GAIN, gain * bus[(int)v.bus]);
    alSourcePlay(v.src);
}

void Audio::play2D(SoundId id, float gain, float pitch, AudioBus b) {
    if (!ctx_) return;
    unsigned vi = grabVoice();
    Voice& v = voices_[vi];
    alSourceStop(v.src);
    alSourcei(v.src, AL_BUFFER, (ALint)buffers_[id]);
    alSourcei(v.src, AL_SOURCE_RELATIVE, AL_TRUE);
    alSource3f(v.src, AL_POSITION, 0, 0, 0);
    alSourcef(v.src, AL_PITCH, pitch);
    alSourcei(v.src, AL_LOOPING, AL_FALSE);
    v.gain = gain;
    v.bus = b;
    alSourcef(v.src, AL_GAIN, gain * bus[(int)b]);
    alSourcePlay(v.src);
}

int Audio::startLoop(SoundId id, const Vec3& pos, float gain, bool relative, AudioBus b, float refDist) {
    if (!ctx_) return -1;
    int h = -1;
    for (size_t i = 0; i < loops_.size(); ++i)
        if (!loops_[i].active) h = (int)i;
    if (h < 0) {
        loops_.push_back({});
        h = (int)loops_.size() - 1;
    }
    Loop& l = loops_[(size_t)h];
    if (!l.src) alGenSources(1, &l.src);
    l.active = true;
    l.gain = gain;
    l.bus = b;
    alSourcei(l.src, AL_BUFFER, (ALint)buffers_[id]);
    alSourcei(l.src, AL_LOOPING, AL_TRUE);
    alSourcei(l.src, AL_SOURCE_RELATIVE, relative ? AL_TRUE : AL_FALSE);
    alSource3f(l.src, AL_POSITION, pos.x, pos.y, pos.z);
    alSourcef(l.src, AL_REFERENCE_DISTANCE, refDist);
    alSourcef(l.src, AL_MAX_DISTANCE, 2000.0f);
    alSourcef(l.src, AL_ROLLOFF_FACTOR, 1.4f);
    alSourcef(l.src, AL_GAIN, gain * bus[(int)b]);
    // desynchronize identical loops
    alSourcef(l.src, AL_SEC_OFFSET, (float)(h % 7) * 0.13f);
    alSourcePlay(l.src);
    return h;
}

void Audio::setLoop(int h, const Vec3& pos, float gain) {
    if (!ctx_ || h < 0 || h >= (int)loops_.size() || !loops_[(size_t)h].active) return;
    Loop& l = loops_[(size_t)h];
    l.gain = gain;
    alSource3f(l.src, AL_POSITION, pos.x, pos.y, pos.z);
    alSourcef(l.src, AL_GAIN, gain * bus[(int)l.bus]);
}

void Audio::stopLoop(int h) {
    if (!ctx_ || h < 0 || h >= (int)loops_.size()) return;
    alSourceStop(loops_[(size_t)h].src);
    loops_[(size_t)h].active = false;
}

void Audio::stopAllLoops() {
    for (size_t i = 0; i < loops_.size(); ++i) stopLoop((int)i);
}

void Audio::update() {
    if (!ctx_) return;
    alListenerf(AL_GAIN, master);
    for (auto& l : loops_)
        if (l.active) alSourcef(l.src, AL_GAIN, l.gain * bus[(int)l.bus]);
}

}  // namespace da
