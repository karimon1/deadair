// DEAD AIR - CPU-side mesh construction (no GL). Used by the asset generator (OBJ export) and
// at runtime for procedural player/weapon/item models.
#pragma once

#include <string>
#include <vector>

#include "core/math.h"

namespace da {

struct MVertex {
    Vec3 p;
    Vec3 n;
    Vec2 uv;
    Vec4 c;  // rgb color, a = emissive class (0 = lit, 0.5 = glow, 1 = animated screen)
};

class MeshBuilder {
public:
    std::vector<MVertex> verts;
    std::vector<uint32_t> indices;

    void setTransform(const Mat4& m) { xf_ = m; }
    const Mat4& transform() const { return xf_; }
    void setColor(const Vec3& c, float emissive = 0.0f) { color_ = Vec4(c, emissive); }

    void tri(const Vec3& a, const Vec3& b, const Vec3& c, const Vec2& ta = {0, 0}, const Vec2& tb = {1, 0},
             const Vec2& tc = {1, 1});
    void quad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d);  // CCW from the front
    void box(const Vec3& mn, const Vec3& mx);
    void cylinder(const Vec3& base, float radius, float height, int segments, bool caps = true, float topRadius = -1);
    void sphere(const Vec3& center, float radius, int rings, int segments);
    // Cylinder along +X (for barrels/lenses).
    void cylinderX(const Vec3& base, float radius, float length, int segments, float endRadius = -1);
    void append(const MeshBuilder& other);
    AABB bounds() const;

    bool writeObj(const std::string& path, const std::string& comment) const;

private:
    uint32_t addVertex(const Vec3& p, const Vec3& n, const Vec2& uv);
    Mat4 xf_;
    Vec4 color_{0.7f, 0.7f, 0.7f, 0.0f};
};

// Parses an OBJ file (with the "v x y z r g b" color extension and usemtl glow/screen) into
// a MeshBuilder. Returns false on error.
bool loadObj(const std::string& text, MeshBuilder& out, std::string& error);

// Procedural prop library (desk, crt, chair, cabinet, cooler, plant, head, camera, speaker, totem).
bool buildProp(const std::string& name, MeshBuilder& mb);
const std::vector<std::string>& propNames();

}  // namespace da
