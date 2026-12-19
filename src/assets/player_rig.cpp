#include "assets/player_rig.h"

namespace da {

namespace {
constexpr float kRunSpeed = 320.0f;
constexpr float kUnitsPerRadian = 15.0f;  // ground covered per radian of the walk cycle

struct Joint {
    Vec3 mid, end;
};

// Two-bone reach from `a` toward `target`, bending toward `pole`.
Joint reach(const Vec3& a, const Vec3& target, float l1, float l2, const Vec3& pole) {
    Vec3 d = target - a;
    float dist = clampf(length(d), std::fabs(l1 - l2) + 0.05f, l1 + l2 - 0.01f);
    Vec3 dir = normalize(d);
    float c = clampf((l1 * l1 + dist * dist - l2 * l2) / (2.0f * l1 * dist), -1.0f, 1.0f);
    Vec3 bend = normalize(pole - dir * dot(pole, dir));
    return {a + dir * (l1 * c) + bend * (l1 * std::sqrt(1.0f - c * c)), a + dir * dist};
}

// Bone meshes hang from their joint along -Y with their front on +X.
Mat4 bone(const Vec3& from, const Vec3& to, const Vec3& front) {
    Vec3 y = normalize(from - to);
    Vec3 x = normalize(front - y * dot(front, y));
    Vec3 z = cross(x, y);
    Mat4 m;
    m.at(0, 0) = x.x; m.at(0, 1) = x.y; m.at(0, 2) = x.z;
    m.at(1, 0) = y.x; m.at(1, 1) = y.y; m.at(1, 2) = y.z;
    m.at(2, 0) = z.x; m.at(2, 1) = z.y; m.at(2, 2) = z.z;
    m.at(3, 0) = from.x; m.at(3, 1) = from.y; m.at(3, 2) = from.z;
    return m;
}
}  // namespace

void RigAnim::update(float dt, const Vec3& v, float yaw, bool onGround, bool crouched) {
    float speed = std::sqrt(v.x * v.x + v.z * v.z);
    phase = std::fmod(phase + dt * speed / kUnitsPerRadian, 2.0f * kPi);
    float inv = 1.0f / std::max(kRunSpeed, speed);
    float k = 1.0f - std::exp(-dt * 12.0f);
    fwd += (dot(v, anglesToForward(yaw, 0)) * inv - fwd) * k;
    side += (dot(v, yawToRight(yaw)) * inv - side) * k;
    crouch += ((crouched ? 1.0f : 0.0f) - crouch) * k;
    air += ((onGround ? 0.0f : 1.0f) - air) * k;
}

RigPose poseRig(const RigAnim& a, float pitch, float time, float seed) {
    using namespace rig;
    RigPose p;
    float move = std::min(1.0f, std::sqrt(a.fwd * a.fwd + a.side * a.side));
    float still = (1.0f - move) * (1.0f - a.air);
    // idle: slow breathing and a drift of weight from one foot to the other
    float breath = std::sin(time * 1.7f + seed * 9.0f) * still;
    float shift = std::sin(time * 0.63f + seed * 5.0f) * still;

    float lean = 7.0f * a.fwd * (1.0f - a.crouch) + 24.0f * a.crouch;
    float spine = kNeckY - kHipY;
    float neckY = lerpf(kNeckY, 29.5f, a.crouch) - move * (1.0f - a.crouch) * (0.6f + 0.9f * std::fabs(std::cos(a.phase)));
    // The hips move back as the body leans so that the head stays over the head hit volume.
    Vec3 hips{-spine * std::sin(lean * kDeg2Rad), neckY - spine * std::cos(lean * kDeg2Rad) - 0.15f + breath * 0.12f, shift * 0.9f};
    const float twist = 24.0f;  // bladed stance: left shoulder leads, toward the handguard
    p.torso = Mat4::translate(hips) * Mat4::rotateZ(-lean) * Mat4::rotateX(-shift * 1.6f + a.side * 4.0f) *
              Mat4::rotateY(twist + breath * 0.8f + a.fwd * std::cos(a.phase) * 5.0f) * Mat4::translate({0, -kHipY, 0});
    Vec3 neck = p.torso.transformPoint({0, kNeckY, 0});
    p.head = Mat4::translate(neck) * Mat4::rotateY(shift * 2.5f) * Mat4::rotateZ(pitch * 0.55f + breath * 0.7f) *
             Mat4::translate({0, -kNeckY, 0});

    for (int i = 0; i < 2; ++i) {
        float s = i ? 1.0f : -1.0f;
        float th = a.phase + (i ? kPi : 0.0f);
        Vec3 hip = hips + Vec3{0, 0, s * kHipZ};
        float stride = std::cos(th) * 14.0f * (1.0f - 0.35f * a.crouch);
        float lift = std::max(0.0f, -std::sin(th)) * 7.5f * move;
        // neutral stance: feet a little apart, the left one forward
        Vec3 foot{-s * 2.2f * (1.0f - move) + s * -2.5f * a.crouch + a.fwd * stride, kAnkle + lift, s * (kHipZ + 1.0f) + a.side * stride};
        Vec3 tucked{i ? -7.0f : 6.0f, kAnkle + (i ? 6.0f : 9.0f), s * (kHipZ + 0.8f)};
        foot = lerp(foot, tucked, a.air);
        // toes turn into sideways steps
        Vec3 toes = normalize(Vec3{1, 0, 0.5f * a.side * clampf(a.fwd * 4.0f + 1.0f, -1.0f, 1.0f) + s * 0.12f});
        Joint j = reach(hip, foot, kThigh, kShin, toes);
        p.thigh[i] = bone(hip, j.mid, toes);
        p.shin[i] = bone(j.mid, j.end, toes);
    }

    // the weapon follows the view pitch; both hands stay on it
    Mat4 aim = Mat4::translate({neck.x, neck.y - 5.5f + breath * 0.25f, 4.6f}) * Mat4::rotateZ(pitch);
    p.weapon = aim * Mat4::translate({10.5f, 0.2f, 0});
    const Vec3 grip[2] = {p.weapon.transformPoint({8.0f, -1.8f, -0.6f}), p.weapon.transformPoint({-0.5f, -4.0f, 0.3f})};
    for (int i = 0; i < 2; ++i) {
        float s = i ? 1.0f : -1.0f;
        Vec3 shoulder = p.torso.transformPoint({0, kShoulderY, s * kShoulderZ});
        Vec3 pole = normalize(Vec3{-0.25f, -1.0f, s * 0.7f});
        Joint j = reach(shoulder, grip[i], kUpperArm, kForeArm, pole);
        p.upperArm[i] = bone(shoulder, j.mid, {1, 0.2f, 0});
        p.foreArm[i] = bone(j.mid, j.end, {0.2f, 1, 0});
    }
    return p;
}

}  // namespace da
