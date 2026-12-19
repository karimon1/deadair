// DEAD AIR - CPU particle system rendered as camera-facing quads in two batches (alpha, additive).
// Also draws bullet tracers.
#pragma once

#include <vector>

#include "core/math.h"
#include "core/rng.h"
#include "renderer/camera.h"
#include "renderer/mesh.h"
#include "renderer/shader.h"

namespace da {

enum class PShape : uint8_t { Soft = 0, Pixel = 1, Ring = 2 };

struct Particle {
    Vec3 pos, vel;
    Vec4 color, colorEnd;
    float size, sizeEnd;
    float life, maxLife;
    float gravity = 0, drag = 0;
    bool additive = true;
    PShape shape = PShape::Soft;
};

struct Tracer {
    Vec3 a, b;
    Vec4 color;
    float width, life, maxLife;
};

class ParticleSystem {
public:
    void init();
    void destroy();
    void update(float dt);
    void draw(ShaderManager& sm, const Camera& cam, float time);
    void clear() { parts_.clear(); tracers_.clear(); }
    void setDensity(float d) { density_ = d; }
    size_t count() const { return parts_.size(); }

    void emit(const Particle& p);
    void tracer(const Vec3& a, const Vec3& b, const Vec4& color, float width, float life);
    // effect presets
    void bulletImpact(const Vec3& pos, const Vec3& normal, int n);  // sparks, dust and chips on a surface
    void impact(const Vec3& pos, const Vec3& normal, const Vec3& color, int n);
    void explosion(const Vec3& pos);
    void muzzle(const Vec3& pos, const Vec3& dir, const Vec3& color);
    void rocketTrail(const Vec3& pos);
    void deathGlitch(const Vec3& pos, const Vec3& color);
    void respawn(const Vec3& pos);
    void pickup(const Vec3& pos, const Vec3& color);
    void padLaunch(const Vec3& pos);
    void bubble(const Vec3& pos);
    void blood(const Vec3& pos, const Vec3& dir);  // sparks + signal fragments, not gore

private:
    struct PVertex {
        Vec3 pos;
        Vec2 uv;
        Vec4 color;
    };
    std::vector<Particle> parts_;
    std::vector<Tracer> tracers_;
    std::vector<PVertex> verts_;
    VertexBuffer vb_;
    Rng rng_{4242};
    float density_ = 1.0f;
    size_t maxParticles_ = 4000;
};

}  // namespace da
