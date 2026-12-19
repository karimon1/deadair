// DEAD AIR - player skeleton: turns movement into joint transforms (no GL). The feet are driven by
// a walk cycle and the knees and elbows are solved from them, so legs bend instead of sliding.
// Everything is a function of elapsed time, never of the frame count.
#pragma once

#include "core/math.h"

namespace da {

namespace rig {
constexpr float kHipY = 27.0f, kNeckY = 46.0f, kHipZ = 4.2f, kShoulderY = 43.5f, kShoulderZ = 9.0f;
constexpr float kThigh = 12.8f, kShin = 12.2f, kAnkle = 2.4f;
constexpr float kUpperArm = 10.5f, kForeArm = 10.5f;
}  // namespace rig

// Smoothed animation state of one player.
struct RigAnim {
    float phase = 0;          // walk cycle, radians
    float fwd = 0, side = 0;  // body-space stride, -1..1
    float crouch = 0, air = 0;
    void update(float dt, const Vec3& velocity, float yaw, bool onGround, bool crouched);
};

struct RigPose {
    Mat4 torso, head, weapon;
    Mat4 thigh[2], shin[2], upperArm[2], foreArm[2];  // 0 = left (-Z), 1 = right (+Z)
};

// Model space: feet at the origin, facing +X. `seed` keeps players from swaying in unison.
RigPose poseRig(const RigAnim& a, float pitch, float time, float seed);

}  // namespace da
