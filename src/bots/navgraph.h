// DEAD AIR - automatic navigation graph for bots.
// Nodes are sampled on walkable brush tops; edges are validated by simulating the real player
// movement code between nodes (walk, drop, jump and jump-pad links), so bots can only plan moves
// the physics actually allows.
#pragma once

#include <cstdint>
#include <vector>

#include "core/math.h"
#include "gameplay/map.h"
#include "physics/pmove.h"

namespace da {

enum class LinkType : uint8_t { Walk = 0, Jump, Pad };

struct NavLink {
    int to;
    float cost;
    LinkType type;
};

struct NavNode {
    Vec3 pos;  // feet position
    bool hazard = false;
    std::vector<NavLink> links;
};

class NavGraph {
public:
    void build(const MapData& map, const MoveParams& params);
    int nearestNode(const Vec3& p, float maxDist = 256.0f) const;
    // A* path; returns node indices from start to goal (inclusive) or empty.
    std::vector<int> findPath(int start, int goal) const;
    const std::vector<NavNode>& nodes() const { return nodes_; }
    bool empty() const { return nodes_.empty(); }
    int randomNode(uint32_t r) const { return nodes_.empty() ? -1 : (int)(r % nodes_.size()); }

private:
    bool simulateLink(const MapData& map, const MoveParams& params, const Vec3& from, const Vec3& to,
                      bool jump) const;

    std::vector<NavNode> nodes_;
    // spatial hash (x,z cells)
    float cell_ = 128.0f;
    std::vector<std::pair<uint64_t, int>> hash_;  // sorted (key, node)
    uint64_t key(int cx, int cz) const { return ((uint64_t)(uint32_t)cx << 32) | (uint32_t)cz; }
    void neighbors(const Vec3& p, float radius, std::vector<int>& out) const;
};

}  // namespace da
