#include "physics/collision.h"

#include <algorithm>
#include <cmath>

namespace da {

namespace {
constexpr float kSurfaceEpsilon = 0.125f;

void addPlane(Brush& b, const Vec3& n, float d, bool bevel) {
    BrushPlane bp;
    bp.plane.normal = n;
    bp.plane.dist = d;
    bp.bevel = bevel;
    b.planes.push_back(bp);
}
}  // namespace

Brush CollisionWorld::makeBox(const Vec3& mins, const Vec3& maxs) {
    Brush b;
    addPlane(b, {1, 0, 0}, maxs.x, false);
    addPlane(b, {-1, 0, 0}, -mins.x, false);
    addPlane(b, {0, 1, 0}, maxs.y, false);
    addPlane(b, {0, -1, 0}, -mins.y, false);
    addPlane(b, {0, 0, 1}, maxs.z, false);
    addPlane(b, {0, 0, -1}, -mins.z, false);
    b.bounds.mins = mins;
    b.bounds.maxs = maxs;
    return b;
}

Brush CollisionWorld::makeWedge(const Vec3& mins, const Vec3& maxs, int rise) {
    Brush b;
    float h = maxs.y - mins.y;
    addPlane(b, {0, -1, 0}, -mins.y, false);  // floor
    // Each case: high wall (rendered), two sides (rendered), slope (rendered), plus bevels.
    auto slope = [&](float dx, float dz, float len, const Vec3& lowEdgePoint) {
        // Slope normal points up and back toward the low side.
        Vec3 n = normalize(Vec3{-dx * h, len, -dz * h});
        addPlane(b, n, dot(n, lowEdgePoint), false);
    };
    switch (rise) {
        case 0:  // rises toward +X
            addPlane(b, {1, 0, 0}, maxs.x, false);
            addPlane(b, {0, 0, 1}, maxs.z, false);
            addPlane(b, {0, 0, -1}, -mins.z, false);
            slope(1, 0, maxs.x - mins.x, {mins.x, mins.y, mins.z});
            addPlane(b, {-1, 0, 0}, -mins.x, true);
            break;
        case 1:  // rises toward -X
            addPlane(b, {-1, 0, 0}, -mins.x, false);
            addPlane(b, {0, 0, 1}, maxs.z, false);
            addPlane(b, {0, 0, -1}, -mins.z, false);
            slope(-1, 0, maxs.x - mins.x, {maxs.x, mins.y, mins.z});
            addPlane(b, {1, 0, 0}, maxs.x, true);
            break;
        case 2:  // rises toward +Z
            addPlane(b, {0, 0, 1}, maxs.z, false);
            addPlane(b, {1, 0, 0}, maxs.x, false);
            addPlane(b, {-1, 0, 0}, -mins.x, false);
            slope(0, 1, maxs.z - mins.z, {mins.x, mins.y, mins.z});
            addPlane(b, {0, 0, -1}, -mins.z, true);
            break;
        default:  // rises toward -Z
            addPlane(b, {0, 0, -1}, -mins.z, false);
            addPlane(b, {1, 0, 0}, maxs.x, false);
            addPlane(b, {-1, 0, 0}, -mins.x, false);
            slope(0, -1, maxs.z - mins.z, {mins.x, mins.y, maxs.z});
            addPlane(b, {0, 0, 1}, maxs.z, true);
            break;
    }
    addPlane(b, {0, 1, 0}, maxs.y, true);  // top bevel
    b.bounds.mins = mins;
    b.bounds.maxs = maxs;
    return b;
}

void CollisionWorld::clear() {
    brushes_.clear();
    grid_.clear();
    jumpPads.clear();
    bounds_ = AABB{};
}

int CollisionWorld::addBrush(Brush b) {
    bounds_.add(b.bounds.mins);
    bounds_.add(b.bounds.maxs);
    brushes_.push_back(std::move(b));
    return (int)brushes_.size() - 1;
}

void CollisionWorld::finalize() {
    if (!bounds_.valid()) return;
    gorigin_ = bounds_.mins - Vec3{1, 1, 1};
    gw_ = std::max(1, (int)std::ceil((bounds_.maxs.x - gorigin_.x + 1) / cell_));
    gh_ = std::max(1, (int)std::ceil((bounds_.maxs.z - gorigin_.z + 1) / cell_));
    grid_.assign((size_t)gw_ * gh_, {});
    for (int i = 0; i < (int)brushes_.size(); ++i) {
        const AABB& bb = brushes_[i].bounds;
        int x0 = std::clamp((int)((bb.mins.x - gorigin_.x) / cell_), 0, gw_ - 1);
        int x1 = std::clamp((int)((bb.maxs.x - gorigin_.x) / cell_), 0, gw_ - 1);
        int z0 = std::clamp((int)((bb.mins.z - gorigin_.z) / cell_), 0, gh_ - 1);
        int z1 = std::clamp((int)((bb.maxs.z - gorigin_.z) / cell_), 0, gh_ - 1);
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) grid_[(size_t)z * gw_ + x].push_back(i);
    }
    stamp_.assign(brushes_.size(), 0);
}

void CollisionWorld::gather(const AABB& box, std::vector<int>& out) const {
    out.clear();
    if (grid_.empty()) {
        for (int i = 0; i < (int)brushes_.size(); ++i)
            if (brushes_[i].bounds.overlaps(box)) out.push_back(i);
        return;
    }
    if (++stampCounter_ == 0) {
        std::fill(stamp_.begin(), stamp_.end(), 0);
        stampCounter_ = 1;
    }
    int x0 = std::clamp((int)std::floor((box.mins.x - gorigin_.x) / cell_), 0, gw_ - 1);
    int x1 = std::clamp((int)std::floor((box.maxs.x - gorigin_.x) / cell_), 0, gw_ - 1);
    int z0 = std::clamp((int)std::floor((box.mins.z - gorigin_.z) / cell_), 0, gh_ - 1);
    int z1 = std::clamp((int)std::floor((box.maxs.z - gorigin_.z) / cell_), 0, gh_ - 1);
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
            for (int idx : grid_[(size_t)z * gw_ + x]) {
                if (stamp_[idx] == stampCounter_) continue;
                stamp_[idx] = stampCounter_;
                if (brushes_[idx].bounds.overlaps(box)) out.push_back(idx);
            }
}

TraceResult CollisionWorld::trace(const Vec3& start, const Vec3& end, const Vec3& mins, const Vec3& maxs,
                                  uint32_t mask) const {
    TraceResult tr;
    tr.endpos = end;
    if (!isFinite(start) || !isFinite(end)) {
        tr.fraction = 0;
        tr.endpos = isFinite(start) ? start : Vec3{};
        tr.startSolid = tr.allSolid = true;
        return tr;
    }

    AABB swept;
    swept.add(start + mins);
    swept.add(start + maxs);
    swept.add(end + mins);
    swept.add(end + maxs);
    swept.mins -= Vec3{1, 1, 1};
    swept.maxs += Vec3{1, 1, 1};

    thread_local std::vector<int> candidates;
    gather(swept, candidates);

    for (int bi : candidates) {
        const Brush& b = brushes_[bi];
        if (!(b.contents & mask)) continue;

        float enterFrac = -1.0f, leaveFrac = 1.0f;
        const Plane* clip = nullptr;
        bool getOut = false, startOut = false;
        bool skip = false;
        for (const BrushPlane& bp : b.planes) {
            const Plane& p = bp.plane;
            // Offset plane by the box corner that is deepest along -normal.
            Vec3 ofs{p.normal.x < 0 ? maxs.x : mins.x, p.normal.y < 0 ? maxs.y : mins.y,
                     p.normal.z < 0 ? maxs.z : mins.z};
            float dist = p.dist - dot(ofs, p.normal);
            float d1 = dot(start, p.normal) - dist;
            float d2 = dot(end, p.normal) - dist;
            if (d2 > 0) getOut = true;
            if (d1 > 0) startOut = true;
            if (d1 > 0 && (d2 >= kSurfaceEpsilon || d2 >= d1)) { skip = true; break; }
            if (d1 <= 0 && d2 <= 0) continue;
            if (d1 > d2) {
                float f = (d1 - kSurfaceEpsilon) / (d1 - d2);
                if (f < 0) f = 0;
                if (f > enterFrac) { enterFrac = f; clip = &p; }
            } else {
                float f = (d1 + kSurfaceEpsilon) / (d1 - d2);
                if (f > 1) f = 1;
                if (f < leaveFrac) leaveFrac = f;
            }
        }
        if (skip) continue;
        if (!startOut) {
            tr.startSolid = true;
            tr.brush = bi;
            if (!getOut) {
                tr.allSolid = true;
                tr.fraction = 0;
            }
            continue;
        }
        if (enterFrac < leaveFrac && enterFrac > -1.0f && enterFrac < tr.fraction && clip) {
            tr.fraction = std::max(enterFrac, 0.0f);
            tr.normal = clip->normal;
            tr.brush = bi;
        }
    }
    if (tr.allSolid) tr.fraction = 0;
    tr.endpos = tr.fraction == 1.0f ? end : start + (end - start) * tr.fraction;
    return tr;
}

uint32_t CollisionWorld::boxContents(const Vec3& mins, const Vec3& maxs) const {
    AABB box{mins, maxs};
    thread_local std::vector<int> candidates;
    gather(box, candidates);
    uint32_t c = 0;
    for (int bi : candidates) {
        const Brush& b = brushes_[bi];
        bool inside = true;
        for (const BrushPlane& bp : b.planes) {
            const Plane& p = bp.plane;
            Vec3 corner{p.normal.x < 0 ? maxs.x : mins.x, p.normal.y < 0 ? maxs.y : mins.y,
                        p.normal.z < 0 ? maxs.z : mins.z};
            if (dot(corner, p.normal) - p.dist > 0) { inside = false; break; }
        }
        if (inside) c |= b.contents;
    }
    return c;
}

uint32_t CollisionWorld::pointContents(const Vec3& p) const { return boxContents(p, p); }

std::vector<std::vector<Vec3>> brushWindings(const Brush& b) {
    std::vector<std::vector<Vec3>> out;
    for (size_t i = 0; i < b.planes.size(); ++i) {
        const Plane& p = b.planes[i].plane;
        if (b.planes[i].bevel) { out.emplace_back(); continue; }
        // Big quad on the plane
        Vec3 n = p.normal;
        Vec3 up = std::fabs(n.y) > 0.9f ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
        Vec3 r = normalize(cross(up, n));
        Vec3 u = cross(n, r);
        Vec3 c = n * p.dist;
        const float big = 65536.0f;
        std::vector<Vec3> w = {c - r * big - u * big, c + r * big - u * big, c + r * big + u * big,
                               c - r * big + u * big};
        // ensure CCW winding when viewed from the front (normal side)
        if (dot(cross(w[1] - w[0], w[2] - w[0]), n) < 0) std::reverse(w.begin(), w.end());
        for (size_t j = 0; j < b.planes.size() && !w.empty(); ++j) {
            if (j == i) continue;
            const Plane& cp = b.planes[j].plane;
            std::vector<Vec3> nw;
            for (size_t k = 0; k < w.size(); ++k) {
                const Vec3& a = w[k];
                const Vec3& bb = w[(k + 1) % w.size()];
                float da = dot(a, cp.normal) - cp.dist;
                float db = dot(bb, cp.normal) - cp.dist;
                if (da <= 0.01f) nw.push_back(a);
                if ((da > 0.01f && db < -0.01f) || (da < -0.01f && db > 0.01f)) {
                    float t = da / (da - db);
                    nw.push_back(a + (bb - a) * t);
                }
            }
            w.swap(nw);
        }
        if (w.size() < 3) w.clear();
        out.push_back(std::move(w));
    }
    return out;
}

}  // namespace da
