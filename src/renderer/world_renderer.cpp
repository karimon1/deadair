#include "renderer/world_renderer.h"

#include <chrono>
#include <cmath>
#include <map>

#include "core/log.h"
#include "gameplay/game_types.h"

namespace da {

namespace {
constexpr float kChunkSize = 512.0f;
constexpr float kLightScale = 1.6f;

using Poly = std::vector<Vec3>;

// Splits a convex polygon by the plane dot(axis,p) = d. Returns false if no split happened.
void splitPoly(const Poly& in, const Vec3& axis, float d, Poly& below, Poly& above) {
    below.clear();
    above.clear();
    size_t n = in.size();
    for (size_t i = 0; i < n; ++i) {
        const Vec3& a = in[i];
        const Vec3& b = in[(i + 1) % n];
        float da = dot(a, axis) - d, db = dot(b, axis) - d;
        if (da <= 0) below.push_back(a);
        if (da >= 0) above.push_back(a);
        if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
            Vec3 m = a + (b - a) * (da / (da - db));
            below.push_back(m);
            above.push_back(m);
        }
    }
    if (below.size() < 3) below.clear();
    if (above.size() < 3) above.clear();
}

void subdivide(const Poly& poly, const Vec3& axis, float spacing, std::vector<Poly>& out) {
    float lo = 1e30f, hi = -1e30f;
    for (const Vec3& v : poly) {
        lo = std::min(lo, dot(v, axis));
        hi = std::max(hi, dot(v, axis));
    }
    Poly rest = poly, below, above;
    for (float c = std::floor(lo / spacing + 1) * spacing; c < hi - 0.5f; c += spacing) {
        splitPoly(rest, axis, c, below, above);
        if (!below.empty()) out.push_back(below);
        if (above.empty()) return;
        rest = above;
    }
    if (rest.size() >= 3) out.push_back(rest);
}

int dominantAxis(const Vec3& n) {
    float ax = std::fabs(n.x), ay = std::fabs(n.y), az = std::fabs(n.z);
    return (ay >= ax && ay >= az) ? 1 : (ax >= az ? 0 : 2);
}

// Planar world-space texture projection (Quake style) with per-material oddities.
Vec2 texCoord(const Vec3& p, const Vec3& n, int mat, float scale) {
    float s = 1.0f / (128.0f * scale);
    Vec2 uv;
    switch (dominantAxis(n)) {
        case 1: uv = {p.x * s, p.z * s}; break;
        case 0: uv = {p.z * s, -p.y * s}; break;
        default: uv = {p.x * s, -p.y * s}; break;
    }
    if (mat == MAT_CARPET) {  // slightly rotated, never quite aligned with the room
        float a = 0.12f, c = std::cos(a), sn = std::sin(a);
        uv = {uv.x * c - uv.y * sn, uv.x * sn + uv.y * c};
    } else if (mat == MAT_POSTER || mat == MAT_CRTWALL) {
        uv = uv * 1.0f;
    } else if (mat == MAT_RUST) {
        uv = {uv.x * 1.3f + uv.y * 0.2f, uv.y * 0.9f};  // skewed
    }
    return uv;
}

uint64_t probeKey(const Vec3& p) {
    auto q = [](float v) { return (uint64_t)((int64_t)std::floor(v / 48.0f) + 0x8000) & 0xFFFF; };
    return (q(p.x) << 32) | (q(p.y) << 16) | q(p.z);
}
}  // namespace

void setFogUniforms(Shader& s, const MapData& map) {
    s.set("uFogColor", map.fogColor);
    s.set("uFogDensity", map.fogDensity);
}

void setDynamicLightUniforms(Shader& s, const std::vector<DynamicLight>& dyn) {
    int n = (int)std::min<size_t>(dyn.size(), 8);
    float pos[32] = {0}, col[32] = {0};
    for (int i = 0; i < n; ++i) {
        pos[i * 4 + 0] = dyn[i].pos.x;
        pos[i * 4 + 1] = dyn[i].pos.y;
        pos[i * 4 + 2] = dyn[i].pos.z;
        pos[i * 4 + 3] = dyn[i].radius;
        col[i * 4 + 0] = dyn[i].color.x;
        col[i * 4 + 1] = dyn[i].color.y;
        col[i * 4 + 2] = dyn[i].color.z;
    }
    glUniform4fv(s.loc("uDynPos"), 8, pos);
    glUniform4fv(s.loc("uDynColor"), 8, col);
    s.set("uDynCount", n);
}

void WorldRenderer::computeLight(const Vec3& p, const Vec3& n, Vec3& steady, Vec3& styled, Vec3& styleColor) const {
    steady = map_->ambient;
    styled = Vec3{};
    styleColor = Vec3{};
    float styledLum = 0;
    bool probe = lengthSq(n) < 0.5f;  // probes have no normal: omnidirectional
    for (const MapLight& l : map_->lights) {
        Vec3 d = l.pos - p;
        float dist = length(d);
        if (dist >= l.radius || dist < 1e-3f) continue;
        float ndl = probe ? 0.75f : (dot(n, d / dist) + 0.1f) / 1.1f;
        if (ndl <= 0) continue;
        // smooth window falloff: bright pools under fixtures, hard dark edges between them
        float x = dist / l.radius;
        float att = 1.0f - x * x;
        att = att * att;
        Vec3 start = probe ? p : p + n * 1.5f;
        if (map_->collision.traceRay(start, l.pos, MASK_SHOT).fraction < 0.97f) continue;  // shadowed
        Vec3 c = l.color * (ndl * att * kLightScale);
        if (l.style == LightStyle::Steady) {
            steady += c;
        } else {
            float lum = c.x * 0.3f + c.y * 0.59f + c.z * 0.11f;
            int ch = (int)l.style - 1;
            styled[ch] += lum;
            styleColor += c;
            styledLum += lum;
        }
    }
    if (styledLum > 0) styleColor = styleColor / styledLum;
}

bool WorldRenderer::build(std::shared_ptr<MapData> map, float subdivision) {
    auto t0 = std::chrono::steady_clock::now();
    destroy();
    map_ = std::move(map);
    const CollisionWorld& cw = map_->collision;
    subdivision = std::max(16.0f, subdivision);

    std::map<int, std::vector<WorldVertex>> chunkVerts;
    std::vector<Vec3> sludgeVerts, skyVerts;
    std::unordered_map<uint64_t, std::pair<Vec3, std::pair<Vec3, Vec3>>> lightCache;
    int faces = 0, culled = 0;

    for (size_t bi = 0; bi < map_->brushDefs.size(); ++bi) {
        const MapBrushDef& def = map_->brushDefs[bi];
        if (!def.visible) continue;
        const Brush& brush = cw.brushes()[bi];
        auto windings = brushWindings(brush);
        for (size_t pi = 0; pi < brush.planes.size(); ++pi) {
            const Poly& w = windings[pi];
            if (w.empty()) continue;
            const Vec3 n = brush.planes[pi].plane.normal;
            int mat = n.y > 0.7f ? def.matTop : (n.y < -0.7f ? def.matBottom : def.matSide);
            // cull faces (and below, face pieces) buried inside another solid visible brush. A polygon
            // is buried only when ALL its corners sit inside one convex brush, which by convexity
            // means the whole polygon does: testing just the centre wrongly hid entire floors whose
            // middle happened to be under a pillar or crate.
            auto buriedPoly = [&](const Poly& poly) {
                AABB pb;
                for (const Vec3& v : poly) pb.add(v + n * 1.0f);
                for (size_t oj = 0; oj < cw.brushes().size(); ++oj) {
                    if (oj == bi) continue;
                    const Brush& o = cw.brushes()[oj];
                    if (!(o.contents & CONTENTS_SOLID) || !map_->brushDefs[oj].visible) continue;
                    if (!o.bounds.contains(pb.mins) || !o.bounds.contains(pb.maxs)) continue;
                    bool inside = true;
                    for (const Vec3& v : poly) {
                        Vec3 pp = v + n * 1.0f;
                        for (const BrushPlane& op : o.planes)
                            if (dot(op.plane.normal, pp) - op.plane.dist > 0.01f) { inside = false; break; }
                        if (!inside) break;
                    }
                    if (inside) return true;
                }
                return false;
            };
            bool buried = buriedPoly(w);
            if (buried) { ++culled; continue; }
            ++faces;

            if (mat == MAT_SKY) {
                for (size_t i = 1; i + 1 < w.size(); ++i) skyVerts.insert(skyVerts.end(), {w[0], w[i], w[i + 1]});
                continue;
            }
            if (mat == MAT_SLUDGE) {
                for (size_t i = 1; i + 1 < w.size(); ++i) sludgeVerts.insert(sludgeVerts.end(), {w[0], w[i], w[i + 1]});
                continue;
            }
            // subdivide along two in-plane axes for vertex lighting resolution
            int ax = dominantAxis(n);
            Vec3 a1 = ax == 0 ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
            Vec3 a2 = ax == 1 ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
            std::vector<Poly> strips, pieces;
            subdivide(w, a1, subdivision, strips);
            for (const Poly& s : strips) subdivide(s, a2, subdivision, pieces);
            for (const Poly& piece : pieces) {
                if (buriedPoly(piece)) continue;
                Vec3 pc{};
                for (const Vec3& v : piece) pc += v;
                pc = pc / (float)piece.size();
                int key = ((int)std::floor(pc.x / kChunkSize) + 512) * 4096 + ((int)std::floor(pc.z / kChunkSize) + 512);
                auto& out = chunkVerts[key];
                std::vector<WorldVertex> pv;
                for (const Vec3& p : piece) {
                    WorldVertex v;
                    v.pos = p;
                    v.normal = n;
                    v.uv = texCoord(p, n, mat, def.texScale);
                    v.layer = (float)mat;
                    auto q = [](float f) { return (uint64_t)((int64_t)std::lround(f * 4.0f) & 0xFFFFF); };
                    uint64_t lk = (q(p.x) << 40) ^ (q(p.y) << 20) ^ q(p.z) ^ ((uint64_t)(n.x * 7 + n.y * 13 + n.z * 29 + 64) << 58);
                    auto it = lightCache.find(lk);
                    if (it == lightCache.end()) {
                        Vec3 s, st, sc;
                        computeLight(p, n, s, st, sc);
                        it = lightCache.emplace(lk, std::make_pair(s, std::make_pair(st, sc))).first;
                    }
                    v.light = it->second.first;
                    v.styled = it->second.second.first;
                    v.styleColor = it->second.second.second;
                    pv.push_back(v);
                }
                for (size_t i = 1; i + 1 < pv.size(); ++i) out.insert(out.end(), {pv[0], pv[i], pv[i + 1]});
            }
        }
    }

    // pack chunks into one VBO
    std::vector<WorldVertex> all;
    for (auto& [key, verts] : chunkVerts) {
        Chunk ch;
        ch.first = (GLsizei)all.size();
        ch.count = (GLsizei)verts.size();
        for (const WorldVertex& v : verts) ch.bounds.add(v.pos);
        all.insert(all.end(), verts.begin(), verts.end());
        chunks_.push_back(ch);
    }
    vertexCount_ = all.size();
    worldVb_.create(sizeof(WorldVertex),
                    {{0, 3, offsetof(WorldVertex, pos)},
                     {1, 3, offsetof(WorldVertex, normal)},
                     {2, 2, offsetof(WorldVertex, uv)},
                     {4, 3, offsetof(WorldVertex, light)},
                     {5, 3, offsetof(WorldVertex, styled)},
                     {6, 3, offsetof(WorldVertex, styleColor)},
                     {7, 1, offsetof(WorldVertex, layer)}},
                    false);
    worldVb_.upload(all.data(), all.size() * sizeof(WorldVertex));
    sludgeVb_.create(sizeof(Vec3), {{0, 3, 0}}, false);
    sludgeVb_.upload(sludgeVerts.data(), sludgeVerts.size() * sizeof(Vec3));
    sludgeCount_ = (GLsizei)sludgeVerts.size();
    skyVb_.create(sizeof(Vec3), {{0, 3, 0}}, false);
    skyVb_.upload(skyVerts.data(), skyVerts.size() * sizeof(Vec3));
    skyCount_ = (GLsizei)skyVerts.size();
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    LOGI("world mesh: %d faces (%d buried culled), %zu vertices, %zu chunks, %zu light samples (%.0f ms)", faces,
         culled, all.size(), chunks_.size(), lightCache.size(), ms);
    return true;
}

void WorldRenderer::destroy() {
    worldVb_.destroy();
    sludgeVb_.destroy();
    skyVb_.destroy();
    chunks_.clear();
    probes_.clear();
    map_.reset();
}

Vec3 WorldRenderer::lightAt(const Vec3& p, const Vec3& styles) {
    if (!map_) return {1, 1, 1};
    uint64_t k = probeKey(p);
    auto it = probes_.find(k);
    if (it == probes_.end()) {
        ProbeCache pc;
        Vec3 cell{(std::floor(p.x / 48.0f) + 0.5f) * 48.0f, (std::floor(p.y / 48.0f) + 0.5f) * 48.0f,
                  (std::floor(p.z / 48.0f) + 0.5f) * 48.0f};
        // keep the probe out of solids: fall back to the actual point
        if (map_->collision.pointContents(cell) & CONTENTS_SOLID) cell = p;
        computeLight(cell, Vec3{}, pc.steady, pc.styled, pc.styleColor);
        it = probes_.emplace(k, pc).first;
    }
    const ProbeCache& pc = it->second;
    return pc.steady + pc.styleColor * dot(pc.styled, styles);
}

void WorldRenderer::draw(ShaderManager& sm, const Camera& cam, const Frustum& fr, float time, const Vec3& styles,
                         const std::vector<DynamicLight>& dyn, const TextureArray& textures, const Texture2D& noise,
                         bool affine, float vertexSnap) {
    Shader* s = sm.get("world/world");
    if (!s || !map_) return;
    s->use();
    s->set("uViewProj", cam.viewProj());
    s->set("uCamPos", cam.pos);
    s->set("uTime", time);
    s->set("uStyle", styles);
    s->set("uAffine", affine ? 1.0f : 0.0f);
    s->set("uSnap", vertexSnap);
    s->set("uTex", 0);
    s->set("uNoise", 1);
    setFogUniforms(*s, *map_);
    setDynamicLightUniforms(*s, dyn);
    textures.bind(0);
    noise.bind(1);
    stats_ = WorldRenderStats{};
    stats_.chunksTotal = (int)chunks_.size();
    for (const Chunk& ch : chunks_) {
        if (!fr.visible(ch.bounds)) continue;
        worldVb_.draw(GL_TRIANGLES, ch.first, ch.count);
        stats_.chunksDrawn++;
        stats_.triangles += ch.count / 3;
    }
}

void WorldRenderer::drawSky(ShaderManager& sm, const Camera& cam, float time) {
    if (!skyCount_ || !map_) return;
    Shader* s = sm.get("world/sky");
    if (!s) return;
    s->use();
    s->set("uViewProj", cam.viewProj());
    s->set("uCamPos", cam.pos);
    s->set("uTime", time);
    s->set("uSkyTint", map_->skyTint);
    skyVb_.draw(GL_TRIANGLES, 0, skyCount_);
}

void WorldRenderer::drawSludge(ShaderManager& sm, const Camera& cam, float time, const TextureArray& textures) {
    if (!sludgeCount_ || !map_) return;
    Shader* s = sm.get("world/sludge");
    if (!s) return;
    s->use();
    s->set("uViewProj", cam.viewProj());
    s->set("uCamPos", cam.pos);
    s->set("uTime", time);
    s->set("uSkyTint", map_->skyTint);
    s->set("uTex", 0);
    s->set("uLayer", (float)MAT_SLUDGE);
    setFogUniforms(*s, *map_);
    textures.bind(0);
    sludgeVb_.draw(GL_TRIANGLES, 0, sludgeCount_);
}

}  // namespace da
