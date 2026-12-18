// DEAD AIR - custom collision system.
// The world is a set of convex brushes, each described by bounding planes. Swept axis-aligned
// boxes are traced against the brushes using plane expansion (Minkowski sum), with axial bevel
// planes added so box/wedge brushes collide exactly. A uniform 2D grid accelerates queries.
#pragma once

#include <cstdint>
#include <vector>

#include "core/math.h"

namespace da {

enum Contents : uint32_t {
    CONTENTS_SOLID = 1u << 0,       // blocks players, projectiles and sight
    CONTENTS_PLAYERCLIP = 1u << 1,  // invisible, blocks only players
    CONTENTS_SLUDGE = 1u << 2,      // non-solid liquid volume (rendered, hurts)
};
constexpr uint32_t MASK_PLAYER = CONTENTS_SOLID | CONTENTS_PLAYERCLIP;
constexpr uint32_t MASK_SHOT = CONTENTS_SOLID;

struct BrushPlane {
    Plane plane;
    bool bevel = false;  // collision-only plane (no rendered face)
};

struct Brush {
    std::vector<BrushPlane> planes;
    AABB bounds;
    uint32_t contents = CONTENTS_SOLID;
    int material = 0;
    bool visible = true;
};

struct TraceResult {
    float fraction = 1.0f;  // 1 = no hit
    Vec3 endpos;
    Vec3 normal;
    bool startSolid = false;
    bool allSolid = false;
    int brush = -1;
    bool hit() const { return fraction < 1.0f; }
};

// Jump pads are part of the movement world so clients can predict them exactly.
struct JumpPad {
    AABB box;
    Vec3 launch;  // velocity applied on touch
};

class CollisionWorld {
public:
    void clear();
    int addBrush(Brush b);
    void finalize();  // build broadphase; call after all brushes are added

    TraceResult trace(const Vec3& start, const Vec3& end, const Vec3& mins, const Vec3& maxs,
                      uint32_t mask) const;
    TraceResult traceRay(const Vec3& start, const Vec3& end, uint32_t mask) const {
        return trace(start, end, Vec3{}, Vec3{}, mask);
    }
    uint32_t pointContents(const Vec3& p) const;
    uint32_t boxContents(const Vec3& mins, const Vec3& maxs) const;

    const std::vector<Brush>& brushes() const { return brushes_; }
    const AABB& bounds() const { return bounds_; }

    std::vector<JumpPad> jumpPads;

    // Builds axial box / wedge brushes. Wedge: solid ramp whose top surface rises toward `rise`
    // (one of +X,-X,+Z,-Z encoded 0..3).
    static Brush makeBox(const Vec3& mins, const Vec3& maxs);
    static Brush makeWedge(const Vec3& mins, const Vec3& maxs, int rise);

private:
    void gather(const AABB& box, std::vector<int>& out) const;

    std::vector<Brush> brushes_;
    AABB bounds_;
    // broadphase grid over X/Z
    float cell_ = 256.0f;
    int gw_ = 0, gh_ = 0;
    Vec3 gorigin_;
    std::vector<std::vector<int>> grid_;
    mutable std::vector<uint32_t> stamp_;
    mutable uint32_t stampCounter_ = 0;
};

// Returns a convex polygon (winding) for each non-bevel plane of the brush, in plane order.
// Empty windings are returned for degenerate faces.
std::vector<std::vector<Vec3>> brushWindings(const Brush& b);

}  // namespace da
