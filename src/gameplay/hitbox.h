// DEAD AIR - player hit volumes. Used by the authoritative hitscan test only; the movement hull in
// physics/pmove.h is separate. The volumes follow the visible character (assets/player_rig.h).
#pragma once

#include "core/math.h"

namespace da {

enum class HitZone : uint8_t { None = 0, Body = 1, Head = 2 };

struct PlayerHitboxes {
    AABB body, head;
};

PlayerHitboxes playerHitboxes(const Vec3& origin, bool crouched);

// Segment start + delta*t (t in [0,1]) against a box: entry t, or -1 when it misses.
float segmentBox(const Vec3& start, const Vec3& delta, const Vec3& bmin, const Vec3& bmax);

// Segment against a player. Sets `t` to the entry point of the returned zone.
HitZone tracePlayerHit(const Vec3& start, const Vec3& delta, const Vec3& origin, bool crouched, float& t);

}  // namespace da
