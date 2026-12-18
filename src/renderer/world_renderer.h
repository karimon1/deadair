// DEAD AIR - world geometry renderer.
// Brushes become subdivided polygons with baked per-vertex lighting (shadows traced through the
// collision world). Light "styles" (flicker / buzz / pulse) are stored per vertex so fluorescent
// fixtures can misbehave at runtime without re-baking. Geometry is grouped into spatial chunks
// for frustum culling; sludge and sky surfaces are separate meshes with their own shaders.
#pragma once

#include <memory>
#include <unordered_map>
#include <vector>

#include "gameplay/map.h"
#include "renderer/camera.h"
#include "renderer/mesh.h"
#include "renderer/shader.h"
#include "renderer/texture.h"

namespace da {

struct WorldVertex {
    Vec3 pos;
    Vec3 normal;
    Vec2 uv;
    Vec3 light;       // steady baked light
    Vec3 styled;      // contribution per style channel (flicker, buzz, pulse)
    Vec3 styleColor;  // average color of styled lights
    float layer;      // texture array layer (material)
};

struct DynamicLight {
    Vec3 pos;
    float radius;
    Vec3 color;
};

struct WorldRenderStats {
    int chunksDrawn = 0, chunksTotal = 0;
    int triangles = 0;
};

class WorldRenderer {
public:
    // subdivision: vertex-lighting grid size in units (smaller = better lighting, more vertices)
    bool build(std::shared_ptr<MapData> map, float subdivision);
    void destroy();
    bool ready() const { return map_ != nullptr; }

    void draw(ShaderManager& sm, const Camera& cam, const Frustum& fr, float time, const Vec3& styles,
              const std::vector<DynamicLight>& dyn, const TextureArray& textures, const Texture2D& noise,
              bool affine, float vertexSnap);
    void drawSky(ShaderManager& sm, const Camera& cam, float time);
    void drawSludge(ShaderManager& sm, const Camera& cam, float time, const TextureArray& textures);

    // Light probe for dynamic objects: color at a point (cached on a grid).
    Vec3 lightAt(const Vec3& p, const Vec3& styles);
    const MapData* map() const { return map_.get(); }
    const WorldRenderStats& stats() const { return stats_; }
    size_t vertexCount() const { return vertexCount_; }

private:
    struct Chunk {
        AABB bounds;
        GLsizei first = 0, count = 0;
    };
    struct ProbeCache {
        Vec3 steady, styled, styleColor;
    };
    void computeLight(const Vec3& p, const Vec3& n, Vec3& steady, Vec3& styled, Vec3& styleColor) const;

    std::shared_ptr<MapData> map_;
    VertexBuffer worldVb_, sludgeVb_, skyVb_;
    std::vector<Chunk> chunks_;
    GLsizei sludgeCount_ = 0, skyCount_ = 0;
    size_t vertexCount_ = 0;
    WorldRenderStats stats_;
    std::unordered_map<uint64_t, ProbeCache> probes_;
};

void setFogUniforms(Shader& s, const MapData& map);
void setDynamicLightUniforms(Shader& s, const std::vector<DynamicLight>& dyn);

}  // namespace da
