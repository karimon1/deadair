#include "gameplay/hitbox.h"

namespace da {

namespace {
constexpr float kBodyHalf = 15.0f, kHeadHalf = 6.5f;
constexpr float kHeadHeight = 13.5f;
constexpr float kNeckStand = 46.0f, kNeckCrouch = 29.0f;
// The body volume is wider than the shoulders, so a rising shot at the face clips its upper edge
// first. Entries this close to the neck line count as the head when the ray goes on to hit it.
constexpr float kShoulderBand = 8.0f;
}  // namespace

PlayerHitboxes playerHitboxes(const Vec3& o, bool crouched) {
    float neck = crouched ? kNeckCrouch : kNeckStand;
    PlayerHitboxes h;
    h.body = {o + Vec3{-kBodyHalf, 0, -kBodyHalf}, o + Vec3{kBodyHalf, neck, kBodyHalf}};
    h.head = {o + Vec3{-kHeadHalf, neck, -kHeadHalf}, o + Vec3{kHeadHalf, neck + kHeadHeight, kHeadHalf}};
    return h;
}

float segmentBox(const Vec3& start, const Vec3& delta, const Vec3& bmin, const Vec3& bmax) {
    float tmin = 0.0f, tmax = 1.0f;
    for (int i = 0; i < 3; ++i) {
        float s = start[i], d = delta[i];
        if (std::fabs(d) < 1e-7f) {
            if (s < bmin[i] || s > bmax[i]) return -1.0f;
        } else {
            float t1 = (bmin[i] - s) / d, t2 = (bmax[i] - s) / d;
            if (t1 > t2) std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return -1.0f;
        }
    }
    return tmin;
}

HitZone tracePlayerHit(const Vec3& start, const Vec3& delta, const Vec3& origin, bool crouched, float& t) {
    PlayerHitboxes h = playerHitboxes(origin, crouched);
    float head = segmentBox(start, delta, h.head.mins, h.head.maxs);
    float body = segmentBox(start, delta, h.body.mins, h.body.maxs);
    if (head >= 0) {
        bool viaShoulder = body >= 0 && start.y + delta.y * body > h.body.maxs.y - kShoulderBand;
        if (body < 0 || head <= body || viaShoulder) {
            t = head;
            return HitZone::Head;
        }
    }
    if (body < 0) return HitZone::None;
    t = body;
    return HitZone::Body;
}

}  // namespace da
