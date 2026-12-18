#include "bots/navgraph.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <queue>

#include "core/log.h"

namespace da {

namespace {
constexpr float kSpacing = 64.0f;
constexpr float kLinkRadius = 100.0f;
}  // namespace

void NavGraph::neighbors(const Vec3& p, float radius, std::vector<int>& out) const {
    out.clear();
    int r = (int)std::ceil(radius / cell_);
    int cx = (int)std::floor(p.x / cell_), cz = (int)std::floor(p.z / cell_);
    for (int dz = -r; dz <= r; ++dz)
        for (int dx = -r; dx <= r; ++dx) {
            uint64_t k = key(cx + dx, cz + dz);
            auto it = std::lower_bound(hash_.begin(), hash_.end(), std::make_pair(k, -1));
            for (; it != hash_.end() && it->first == k; ++it) out.push_back(it->second);
        }
}

bool NavGraph::simulateLink(const MapData& map, const MoveParams& params, const Vec3& from, const Vec3& to,
                            bool jump) const {
    PlayerMove pm;
    pm.origin = from;
    pm.flags = PMF_ON_GROUND;
    UserCmd cmd;
    Vec3 d = to - from;
    cmd.yaw = std::atan2(d.z, d.x) * kRad2Deg;
    cmd.forward = 127;
    if (jump) cmd.buttons = BTN_JUMP;
    float horiz = std::sqrt(d.x * d.x + d.z * d.z);
    int maxTicks = 20 + (int)(horiz / 4.0f) + (d.y < 0 ? 40 : 0);
    for (int t = 0; t < maxTicks; ++t) {
        Vec3 rem = to - pm.origin;
        float rh = std::sqrt(rem.x * rem.x + rem.z * rem.z);
        cmd.yaw = std::atan2(rem.z, rem.x) * kRad2Deg;
        if (rh < 12.0f) cmd.forward = 0;  // stop pushing, let it land
        if (t > 3) cmd.buttons = 0;
        PmoveEvents ev = pmove(pm, cmd, map.collision, params);
        if (ev.padLaunched) {
            // stepping onto a jump pad counts as arriving if the pad is the destination
            for (const JumpPad& pad : map.pads)
                if (to.x >= pad.box.mins.x - 16 && to.x <= pad.box.maxs.x + 16 && to.z >= pad.box.mins.z - 16 &&
                    to.z <= pad.box.maxs.z + 16)
                    return true;
            return false;
        }
        if (rh < 20.0f && std::fabs(pm.origin.y - to.y) < 20.0f && (pm.flags & PMF_ON_GROUND)) return true;
        if (pm.origin.y < to.y - 64.0f && pm.origin.y < from.y - 64.0f) return false;  // fell somewhere else
    }
    return false;
}

void NavGraph::build(const MapData& map, const MoveParams& paramsIn) {
    auto t0 = std::chrono::steady_clock::now();
    MoveParams params = paramsIn;
    params.autoHop = false;
    nodes_.clear();
    const CollisionWorld& cw = map.collision;

    // 1) sample candidate nodes on walkable surfaces
    std::vector<Vec3> cand;
    for (size_t bi = 0; bi < cw.brushes().size(); ++bi) {
        const Brush& b = cw.brushes()[bi];
        if (!(b.contents & CONTENTS_SOLID)) continue;
        auto windings = brushWindings(b);
        for (size_t pi = 0; pi < b.planes.size(); ++pi) {
            const Plane& pl = b.planes[pi].plane;
            if (b.planes[pi].bevel || pl.normal.y < 0.7f || windings[pi].empty()) continue;
            AABB wb;
            for (const Vec3& v : windings[pi]) wb.add(v);
            float sx = wb.maxs.x - wb.mins.x, sz = wb.maxs.z - wb.mins.z;
            if (sx < 24.0f || sz < 24.0f) continue;  // railings etc.
            // evenly spaced samples inset from the face edges (at least one, centered)
            auto samples = [](float lo, float hi) {
                std::vector<float> out;
                float a = lo + 16.0f, b = hi - 16.0f;
                if (b <= a) { out.push_back((lo + hi) * 0.5f); return out; }
                int n = (int)std::floor((b - a) / kSpacing) + 1;
                float step = n > 1 ? (b - a) / (float)(n - 1) : 0.0f;
                if (n == 1) out.push_back((a + b) * 0.5f);
                else for (int i = 0; i < n; ++i) out.push_back(a + step * (float)i);
                return out;
            };
            for (float x : samples(wb.mins.x, wb.maxs.x))
                for (float z : samples(wb.mins.z, wb.maxs.z)) {
                    // height of plane at (x,z)
                    float y = (pl.dist - pl.normal.x * x - pl.normal.z * z) / pl.normal.y;
                    Vec3 top{x, y + 40.0f, z};
                    Vec3 bottom{x, y - 1.0f, z};
                    TraceResult tr = cw.trace(top, bottom, kPlayerMins, kPlayerMaxs, MASK_PLAYER);
                    if (tr.startSolid || tr.allSolid || !tr.hit() || tr.normal.y < 0.7f) continue;
                    // a box rests on a slope by its uphill edge, above the plane at its center
                    float slopeLift = 15.0f * (std::fabs(pl.normal.x) + std::fabs(pl.normal.z)) / pl.normal.y;
                    if (std::fabs(tr.endpos.y - y) > 4.0f + slopeLift) continue;  // covered by something
                    cand.push_back(tr.endpos);
                }
        }
    }
    // dedupe
    for (const Vec3& c : cand) {
        bool dup = false;
        for (const NavNode& n : nodes_)
            if (lengthSq(n.pos - c) < 24.0f * 24.0f) { dup = true; break; }
        if (dup) continue;
        NavNode n;
        n.pos = c;
        n.hazard = (cw.boxContents(c + kPlayerMins, c + Vec3{15, 20, 15}) & CONTENTS_SLUDGE) != 0;
        for (const MapHurt& h : map.hurts)
            if (h.box.contains(c + Vec3{0, 8, 0})) n.hazard = true;
        nodes_.push_back(n);
    }
    hash_.clear();
    for (int i = 0; i < (int)nodes_.size(); ++i)
        hash_.push_back({key((int)std::floor(nodes_[i].pos.x / cell_), (int)std::floor(nodes_[i].pos.z / cell_)), i});
    std::sort(hash_.begin(), hash_.end());

    // 2) walk / drop / jump links validated by simulation
    std::vector<int> nb;
    int links = 0;
    for (int i = 0; i < (int)nodes_.size(); ++i) {
        const Vec3& a = nodes_[i].pos;
        neighbors(a, kLinkRadius + 160.0f, nb);
        for (int j : nb) {
            if (j == i) continue;
            Vec3 d = nodes_[j].pos - a;
            float horiz = std::sqrt(d.x * d.x + d.z * d.z);
            bool drop = d.y < -24.0f;
            float maxH = drop ? kLinkRadius + 160.0f : kLinkRadius;
            if (horiz > maxH || d.y > 52.0f || d.y < -400.0f) continue;
            bool ok = false;
            LinkType type = LinkType::Walk;
            ok = simulateLink(map, params, a, nodes_[j].pos, false);  // walking handles steps and ramps
            if (!ok && d.y > 8.0f) {
                ok = simulateLink(map, params, a, nodes_[j].pos, true);
                type = LinkType::Jump;
            }
            if (ok) {
                float cost = length(d) + (type == LinkType::Jump ? 24.0f : 0.0f) + (nodes_[j].hazard ? 600.0f : 0.0f);
                nodes_[i].links.push_back({j, cost, type});
                ++links;
            }
        }
    }
    // 3) jump pad links: simulate the launch arc and link to the landing node
    for (const JumpPad& pad : map.pads) {
        Vec3 c = pad.box.center();
        int src = -1;
        float best = 1e9f;
        for (int i = 0; i < (int)nodes_.size(); ++i) {
            const Vec3& p = nodes_[i].pos;
            if (p.x >= pad.box.mins.x - 16 && p.x <= pad.box.maxs.x + 16 && p.z >= pad.box.mins.z - 16 &&
                p.z <= pad.box.maxs.z + 16 && std::fabs(p.y - pad.box.mins.y) < 40) {
                float d = lengthSq(p - c);
                if (d < best) { best = d; src = i; }
            }
        }
        if (src < 0) continue;
        PlayerMove pm;
        pm.origin = Vec3{c.x, nodes_[src].pos.y, c.z};
        UserCmd cmd;
        for (int t = 0; t < 400; ++t) {
            pmove(pm, cmd, map.collision, params);
            if (t > 10 && (pm.flags & PMF_ON_GROUND)) break;
        }
        int dst = nearestNode(pm.origin, 96.0f);
        if (dst >= 0 && dst != src) {
            nodes_[src].links.push_back({dst, length(pm.origin - c) * 0.5f, LinkType::Pad});
            ++links;
        }
    }
    // 4) keep only nodes reachable from spawn points (drops roof tops and sealed voids)
    {
        std::vector<uint8_t> keep(nodes_.size(), 0);
        std::vector<int> stack;
        for (const MapSpawn& sp : map.spawns) {
            int n = nearestNode(sp.pos, 96.0f);
            if (n >= 0 && !keep[n]) { keep[n] = 1; stack.push_back(n); }
        }
        while (!stack.empty()) {
            int c = stack.back();
            stack.pop_back();
            for (const NavLink& l : nodes_[c].links)
                if (!keep[l.to]) { keep[l.to] = 1; stack.push_back(l.to); }
        }
        std::vector<int> remap(nodes_.size(), -1);
        std::vector<NavNode> kept;
        for (size_t i = 0; i < nodes_.size(); ++i)
            if (keep[i]) { remap[i] = (int)kept.size(); kept.push_back(nodes_[i]); }
        links = 0;
        for (NavNode& n : kept) {
            std::vector<NavLink> ls;
            for (const NavLink& l : n.links)
                if (remap[l.to] >= 0) ls.push_back({remap[l.to], l.cost, l.type});
            n.links = ls;
            links += (int)ls.size();
        }
        nodes_.swap(kept);
        hash_.clear();
        for (int i = 0; i < (int)nodes_.size(); ++i)
            hash_.push_back({key((int)std::floor(nodes_[i].pos.x / cell_), (int)std::floor(nodes_[i].pos.z / cell_)), i});
        std::sort(hash_.begin(), hash_.end());
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    LOGI("navgraph: %zu nodes, %d links (%.0f ms)", nodes_.size(), links, ms);
}

int NavGraph::nearestNode(const Vec3& p, float maxDist) const {
    std::vector<int> nb;
    neighbors(p, maxDist, nb);
    int best = -1;
    float bestD = maxDist * maxDist;
    for (int i : nb) {
        Vec3 d = nodes_[i].pos - p;
        d.y *= 2.0f;  // prefer same floor
        float dd = lengthSq(d);
        if (dd < bestD) { bestD = dd; best = i; }
    }
    return best;
}

std::vector<int> NavGraph::findPath(int start, int goal) const {
    std::vector<int> path;
    if (start < 0 || goal < 0 || start >= (int)nodes_.size() || goal >= (int)nodes_.size()) return path;
    size_t n = nodes_.size();
    std::vector<float> g(n, 1e30f);
    std::vector<int> came(n, -1);
    std::vector<uint8_t> closed(n, 0);
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    g[start] = 0;
    open.push({length(nodes_[goal].pos - nodes_[start].pos), start});
    int expanded = 0;
    while (!open.empty()) {
        int cur = open.top().second;
        open.pop();
        if (closed[cur]) continue;
        closed[cur] = 1;
        if (cur == goal) break;
        if (++expanded > 6000) return path;
        for (const NavLink& l : nodes_[cur].links) {
            float ng = g[cur] + l.cost;
            if (ng < g[l.to]) {
                g[l.to] = ng;
                came[l.to] = cur;
                open.push({ng + length(nodes_[goal].pos - nodes_[l.to].pos), l.to});
            }
        }
    }
    if (came[goal] < 0 && goal != start) return path;
    for (int c = goal; c != -1; c = came[c]) path.push_back(c);
    std::reverse(path.begin(), path.end());
    return path;
}

}  // namespace da
