// DEAD AIR - camera and view-frustum culling.
#pragma once

#include "core/math.h"

namespace da {

struct Camera {
    Vec3 pos;
    float yaw = 0, pitch = 0, roll = 0;
    float fovY = 74.0f;
    float aspect = 16.0f / 9.0f;
    float zNear = 4.0f, zFar = 8192.0f;

    Mat4 view() const {
        Vec3 f = anglesToForward(yaw, pitch);
        Vec3 up{0, 1, 0};
        if (roll != 0.0f) {
            Vec3 r = normalize(cross(f, up));
            float a = roll * kDeg2Rad;
            up = up * std::cos(a) + r * std::sin(a);
        }
        return Mat4::lookAt(pos, pos + f, up);
    }
    Mat4 proj() const { return Mat4::perspective(fovY, aspect, zNear, zFar); }
    Mat4 viewProj() const { return proj() * view(); }
    Vec3 forward() const { return anglesToForward(yaw, pitch); }
    // Converts a horizontal FOV (Quake-style, at 4:3) to vertical.
    static float vfovFromHfov43(float hfovDeg) {
        return 2.0f * std::atan(std::tan(hfovDeg * kDeg2Rad * 0.5f) * 0.75f) * kRad2Deg;
    }
};

struct Frustum {
    Vec4 planes[6];  // ax+by+cz+d >= 0 inside
    void extract(const Mat4& vp) {
        auto row = [&](int r) { return Vec4{vp.at(0, r), vp.at(1, r), vp.at(2, r), vp.at(3, r)}; };
        Vec4 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
        auto add = [](const Vec4& a, const Vec4& b, float s) { return Vec4{a.x + b.x * s, a.y + b.y * s, a.z + b.z * s, a.w + b.w * s}; };
        planes[0] = add(r3, r0, 1);
        planes[1] = add(r3, r0, -1);
        planes[2] = add(r3, r1, 1);
        planes[3] = add(r3, r1, -1);
        planes[4] = add(r3, r2, 1);
        planes[5] = add(r3, r2, -1);
    }
    bool visible(const AABB& b) const {
        for (const Vec4& p : planes) {
            Vec3 v{p.x >= 0 ? b.maxs.x : b.mins.x, p.y >= 0 ? b.maxs.y : b.mins.y, p.z >= 0 ? b.maxs.z : b.mins.z};
            if (p.x * v.x + p.y * v.y + p.z * v.z + p.w < 0) return false;
        }
        return true;
    }
    bool sphereVisible(const Vec3& c, float r) const {
        for (const Vec4& p : planes) {
            float len = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
            if ((p.x * c.x + p.y * c.y + p.z * c.z + p.w) / len < -r) return false;
        }
        return true;
    }
};

}  // namespace da
