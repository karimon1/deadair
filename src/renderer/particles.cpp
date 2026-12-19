#include "renderer/particles.h"

#include <algorithm>

namespace da {

void ParticleSystem::init() {
    vb_.create(sizeof(PVertex), {{0, 3, offsetof(PVertex, pos)}, {2, 2, offsetof(PVertex, uv)}, {3, 4, offsetof(PVertex, color)}},
               true);
}

void ParticleSystem::destroy() {
    vb_.destroy();
    clear();
}

void ParticleSystem::emit(const Particle& p) {
    if (parts_.size() >= maxParticles_) return;
    parts_.push_back(p);
}

void ParticleSystem::tracer(const Vec3& a, const Vec3& b, const Vec4& color, float width, float life) {
    tracers_.push_back({a, b, color, width, life, life});
}

void ParticleSystem::update(float dt) {
    for (size_t i = 0; i < parts_.size();) {
        Particle& p = parts_[i];
        p.life -= dt;
        if (p.life <= 0) {
            p = parts_.back();
            parts_.pop_back();
            continue;
        }
        p.vel.y -= p.gravity * dt;
        p.vel *= std::max(0.0f, 1.0f - p.drag * dt);
        p.pos += p.vel * dt;
        ++i;
    }
    for (size_t i = 0; i < tracers_.size();) {
        tracers_[i].life -= dt;
        if (tracers_[i].life <= 0) {
            tracers_[i] = tracers_.back();
            tracers_.pop_back();
            continue;
        }
        ++i;
    }
}

void ParticleSystem::draw(ShaderManager& sm, const Camera& cam, float time) {
    Shader* s = sm.get("fx/particle");
    if (!s || (parts_.empty() && tracers_.empty())) return;
    Mat4 view = cam.view();
    Vec3 right{view.at(0, 0), view.at(1, 0), view.at(2, 0)};
    Vec3 up{view.at(0, 1), view.at(1, 1), view.at(2, 1)};

    s->use();
    s->set("uViewProj", cam.viewProj());
    s->set("uTime", time);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    for (int pass = 0; pass < 2; ++pass) {
        bool additive = pass == 1;
        verts_.clear();
        for (const Particle& p : parts_) {
            if (p.additive != additive) continue;
            float t = 1.0f - p.life / p.maxLife;
            float sz = lerpf(p.size, p.sizeEnd, t);
            Vec4 c{lerpf(p.color.x, p.colorEnd.x, t), lerpf(p.color.y, p.colorEnd.y, t), lerpf(p.color.z, p.colorEnd.z, t),
                   lerpf(p.color.w, p.colorEnd.w, t)};
            Vec3 r = right * sz, u = up * sz;
            float shape = (float)p.shape;  // encoded in uv offset: u in [shape*2, shape*2+1]
            PVertex v0{p.pos - r - u, {shape * 2.0f + 0, 0}, c}, v1{p.pos + r - u, {shape * 2.0f + 1, 0}, c},
                v2{p.pos + r + u, {shape * 2.0f + 1, 1}, c}, v3{p.pos - r + u, {shape * 2.0f + 0, 1}, c};
            verts_.insert(verts_.end(), {v0, v1, v2, v0, v2, v3});
        }
        if (additive) {
            // tracers: camera-facing ribbons
            for (const Tracer& b : tracers_) {
                float f = b.life / b.maxLife;
                Vec4 c = b.color;
                c.w *= f;
                Vec3 side = normalize(cross(normalize(b.b - b.a), cam.pos - b.a)) * (b.width * (0.4f + 0.6f * f));
                PVertex v0{b.a - side, {6, 0}, c}, v1{b.a + side, {6, 1}, c}, v2{b.b + side, {7, 1}, c}, v3{b.b - side, {7, 0}, c};
                verts_.insert(verts_.end(), {v0, v1, v2, v0, v2, v3});
            }
        }
        if (verts_.empty()) continue;
        glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        vb_.upload(verts_.data(), verts_.size() * sizeof(PVertex));
        vb_.draw(GL_TRIANGLES, 0, (GLsizei)verts_.size());
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

// ---------------------------------------------------------------- presets
namespace {
Vec3 randDir(Rng& r) {
    Vec3 d{r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)};
    return lengthSq(d) < 1e-4f ? Vec3{0, 1, 0} : normalize(d);
}
}  // namespace

void ParticleSystem::impact(const Vec3& pos, const Vec3& normal, const Vec3& color, int n) {
    n = std::max(1, (int)(n * density_));
    for (int i = 0; i < n; ++i) {
        Particle p;
        p.pos = pos + normal * 2.0f;
        p.vel = normalize(normal + randDir(rng_) * 0.8f) * rng_.range(80, 260);
        p.color = Vec4(color, 1.0f);
        p.colorEnd = Vec4(color * 0.3f, 0.0f);
        p.size = rng_.range(0.8f, 2.0f);
        p.sizeEnd = 0.3f;
        p.life = p.maxLife = rng_.range(0.15f, 0.45f);
        p.gravity = 600;
        p.shape = PShape::Pixel;
        emit(p);
    }
    Particle puff;
    puff.pos = pos + normal * 3.0f;
    puff.vel = normal * 20.0f;
    puff.color = {0.5f, 0.5f, 0.45f, 0.5f};
    puff.colorEnd = {0.3f, 0.3f, 0.3f, 0.0f};
    puff.size = 3;
    puff.sizeEnd = 10;
    puff.life = puff.maxLife = 0.5f;
    puff.additive = false;
    emit(puff);
}

void ParticleSystem::bulletImpact(const Vec3& pos, const Vec3& normal, int n) {
    impact(pos, normal, {1.0f, 0.82f, 0.45f}, n);
    for (int i = 0; i < std::max(1, (int)(n * 0.5f * density_)); ++i) {  // chips of the surface
        Particle p;
        p.pos = pos + normal * 1.5f;
        p.vel = normalize(normal + randDir(rng_) * 0.7f) * rng_.range(40, 130);
        p.color = {0.5f, 0.48f, 0.42f, 1.0f};
        p.colorEnd = {0.25f, 0.25f, 0.22f, 0.0f};
        p.size = rng_.range(0.7f, 1.6f);
        p.sizeEnd = 0.5f;
        p.life = p.maxLife = rng_.range(0.3f, 0.6f);
        p.gravity = 500;
        p.additive = false;
        p.shape = PShape::Pixel;
        emit(p);
    }
}

void ParticleSystem::explosion(const Vec3& pos) {
    int n = (int)(40 * density_);
    for (int i = 0; i < n; ++i) {
        Particle p;
        p.pos = pos;
        p.vel = randDir(rng_) * rng_.range(100, 420);
        p.color = {1.0f, rng_.range(0.6f, 0.95f), 0.3f, 1.0f};
        p.colorEnd = {0.8f, 0.1f, 0.4f, 0.0f};
        p.size = rng_.range(3, 7);
        p.sizeEnd = rng_.range(10, 22);
        p.life = p.maxLife = rng_.range(0.25f, 0.6f);
        p.drag = 3.0f;
        emit(p);
    }
    for (int i = 0; i < (int)(18 * density_); ++i) {
        Particle s;
        s.pos = pos + randDir(rng_) * 10.0f;
        s.vel = randDir(rng_) * 50.0f + Vec3{0, 40, 0};
        s.color = {0.18f, 0.2f, 0.16f, 0.7f};
        s.colorEnd = {0.1f, 0.1f, 0.1f, 0.0f};
        s.size = 10;
        s.sizeEnd = 34;
        s.life = s.maxLife = rng_.range(0.9f, 1.6f);
        s.drag = 1.5f;
        s.additive = false;
        emit(s);
    }
    for (int i = 0; i < (int)(30 * density_); ++i) {
        Particle d;
        d.pos = pos;
        d.vel = randDir(rng_) * rng_.range(150, 500);
        d.color = {0.4f, 1.0f, 0.7f, 1.0f};
        d.colorEnd = {0.2f, 0.3f, 1.0f, 0.0f};
        d.size = 1.2f;
        d.sizeEnd = 0.5f;
        d.life = d.maxLife = rng_.range(0.3f, 0.8f);
        d.gravity = 500;
        d.shape = PShape::Pixel;
        emit(d);
    }
    Particle ring;
    ring.pos = pos;
    ring.color = {1.0f, 0.9f, 0.6f, 0.9f};
    ring.colorEnd = {1.0f, 0.3f, 0.6f, 0.0f};
    ring.size = 8;
    ring.sizeEnd = 140;
    ring.life = ring.maxLife = 0.3f;
    ring.shape = PShape::Ring;
    emit(ring);
}

void ParticleSystem::muzzle(const Vec3& pos, const Vec3& dir, const Vec3& color) {
    for (int i = 0; i < (int)(6 * density_) + 1; ++i) {
        Particle p;
        p.pos = pos;
        p.vel = (dir + randDir(rng_) * 0.3f) * rng_.range(60, 200);
        p.color = Vec4(color, 1.0f);
        p.colorEnd = Vec4(color * 0.5f, 0.0f);
        p.size = rng_.range(2, 4);
        p.sizeEnd = 0.5f;
        p.life = p.maxLife = 0.08f;
        emit(p);
    }
}

void ParticleSystem::rocketTrail(const Vec3& pos) {
    Particle p;
    p.pos = pos + randDir(rng_) * 1.5f;
    p.vel = randDir(rng_) * 10.0f + Vec3{0, 12, 0};
    p.color = {0.55f, 0.58f, 0.5f, 0.55f};
    p.colorEnd = {0.2f, 0.22f, 0.2f, 0.0f};
    p.size = 3;
    p.sizeEnd = 14;
    p.life = p.maxLife = 0.9f;
    p.additive = false;
    emit(p);
    Particle f = p;
    f.color = {1.0f, 0.6f, 0.2f, 1.0f};
    f.colorEnd = {1.0f, 0.1f, 0.1f, 0.0f};
    f.size = 4;
    f.sizeEnd = 1;
    f.life = f.maxLife = 0.12f;
    f.additive = true;
    emit(f);
}

void ParticleSystem::deathGlitch(const Vec3& pos, const Vec3& color) {
    // the body dissolves into square pixels of broadcast static
    for (int i = 0; i < (int)(70 * density_); ++i) {
        Particle p;
        p.pos = pos + Vec3{rng_.range(-14, 14), rng_.range(0, 60), rng_.range(-14, 14)};
        p.vel = Vec3{rng_.range(-40, 40), rng_.range(20, 160), rng_.range(-40, 40)};
        float g = rng_.uniform();
        p.color = g < 0.5f ? Vec4(color, 1.0f) : Vec4{g, g, g, 1.0f};
        p.colorEnd = {0.1f, 0.9f, 0.4f, 0.0f};
        p.size = rng_.range(1.0f, 3.0f);
        p.sizeEnd = 0.2f;
        p.life = p.maxLife = rng_.range(0.4f, 1.4f);
        p.drag = 2.0f;
        p.gravity = -60;
        p.shape = PShape::Pixel;
        emit(p);
    }
}

void ParticleSystem::respawn(const Vec3& pos) {
    for (int i = 0; i < (int)(30 * density_); ++i) {
        Particle p;
        float a = rng_.range(0, 2 * kPi);
        p.pos = pos + Vec3{std::cos(a) * 16, rng_.range(0, 8), std::sin(a) * 16};
        p.vel = {0, rng_.range(60, 180), 0};
        p.color = {0.5f, 1.0f, 0.7f, 1.0f};
        p.colorEnd = {0.3f, 0.4f, 1.0f, 0.0f};
        p.size = 1.5f;
        p.sizeEnd = 0.5f;
        p.life = p.maxLife = rng_.range(0.4f, 0.8f);
        p.shape = PShape::Pixel;
        emit(p);
    }
}

void ParticleSystem::pickup(const Vec3& pos, const Vec3& color) {
    for (int i = 0; i < (int)(16 * density_); ++i) {
        Particle p;
        p.pos = pos + Vec3{0, 10, 0};
        p.vel = randDir(rng_) * rng_.range(40, 120);
        p.color = Vec4(color, 1.0f);
        p.colorEnd = Vec4(color, 0.0f);
        p.size = 1.5f;
        p.sizeEnd = 0.3f;
        p.life = p.maxLife = 0.5f;
        p.shape = PShape::Pixel;
        emit(p);
    }
}

void ParticleSystem::padLaunch(const Vec3& pos) {
    for (int i = 0; i < (int)(20 * density_); ++i) {
        Particle p;
        p.pos = pos + Vec3{rng_.range(-24, 24), 2, rng_.range(-24, 24)};
        p.vel = {0, rng_.range(200, 400), 0};
        p.color = {0.2f, 1.0f, 0.9f, 1.0f};
        p.colorEnd = {1.0f, 0.2f, 0.8f, 0.0f};
        p.size = 1.5f;
        p.sizeEnd = 0.5f;
        p.life = p.maxLife = 0.6f;
        p.drag = 1.0f;
        p.shape = PShape::Pixel;
        emit(p);
    }
}

void ParticleSystem::bubble(const Vec3& pos) {
    Particle p;
    p.pos = pos;
    p.vel = {rng_.range(-5, 5), rng_.range(10, 30), rng_.range(-5, 5)};
    p.color = {0.5f, 1.0f, 0.2f, 0.9f};
    p.colorEnd = {0.8f, 1.0f, 0.4f, 0.0f};
    p.size = rng_.range(1.5f, 4.0f);
    p.sizeEnd = p.size * 1.5f;
    p.life = p.maxLife = rng_.range(0.5f, 1.2f);
    p.shape = PShape::Ring;
    emit(p);
}

void ParticleSystem::blood(const Vec3& pos, const Vec3& dir) {
    for (int i = 0; i < (int)(10 * density_) + 2; ++i) {
        Particle p;
        p.pos = pos;
        p.vel = normalize(dir + randDir(rng_)) * rng_.range(60, 200);
        float g = rng_.uniform();
        p.color = {g * 0.5f + 0.5f, g, g * 0.6f, 1.0f};
        p.colorEnd = {0.9f, 0.1f, 0.3f, 0.0f};
        p.size = rng_.range(1.0f, 2.2f);
        p.sizeEnd = 0.3f;
        p.life = p.maxLife = rng_.range(0.2f, 0.5f);
        p.gravity = 400;
        p.shape = PShape::Pixel;
        emit(p);
    }
}

}  // namespace da
