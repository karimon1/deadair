// DEAD AIR - core math library.
// Coordinate system: right-handed, +Y is up. Units are "game units" (~1 inch).
// Matrices are column-major (OpenGL convention).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace da {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDeg2Rad = kPi / 180.0f;
constexpr float kRad2Deg = 180.0f / kPi;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float saturate(float v) { return clampf(v, 0.0f, 1.0f); }

struct Vec2 {
    float x = 0, y = 0;
    Vec2() = default;
    constexpr Vec2(float x_, float y_) : x(x_), y(y_) {}
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3 operator*(const Vec3& o) const { return {x * o.x, y * o.y, z * o.z}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    float operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
    float& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
    bool operator==(const Vec3& o) const { return x == o.x && y == o.y && z == o.z; }
};

inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline float lengthSq(const Vec3& v) { return dot(v, v); }
inline Vec3 normalize(const Vec3& v) {
    float l = length(v);
    return l > 1e-8f ? v / l : Vec3{0, 0, 0};
}
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline Vec3 vmin(const Vec3& a, const Vec3& b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline Vec3 vmax(const Vec3& a, const Vec3& b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline bool isFinite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

struct Vec4 {
    float x = 0, y = 0, z = 0, w = 0;
    Vec4() = default;
    constexpr Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
    Vec4(const Vec3& v, float w_) : x(v.x), y(v.y), z(v.z), w(w_) {}
    Vec3 xyz() const { return {x, y, z}; }
};

struct AABB {
    Vec3 mins{1e30f, 1e30f, 1e30f};
    Vec3 maxs{-1e30f, -1e30f, -1e30f};
    void add(const Vec3& p) { mins = vmin(mins, p); maxs = vmax(maxs, p); }
    bool valid() const { return mins.x <= maxs.x; }
    Vec3 center() const { return (mins + maxs) * 0.5f; }
    bool overlaps(const AABB& o) const {
        return mins.x <= o.maxs.x && maxs.x >= o.mins.x && mins.y <= o.maxs.y && maxs.y >= o.mins.y &&
               mins.z <= o.maxs.z && maxs.z >= o.mins.z;
    }
    bool contains(const Vec3& p) const {
        return p.x >= mins.x && p.x <= maxs.x && p.y >= mins.y && p.y <= maxs.y && p.z >= mins.z && p.z <= maxs.z;
    }
};

// Plane: dot(normal, p) = dist
struct Plane {
    Vec3 normal;
    float dist = 0;
};

// Direction vectors from view angles (degrees). Yaw 0 looks down +X, yaw 90 looks down +Z.
inline Vec3 anglesToForward(float yawDeg, float pitchDeg) {
    float y = yawDeg * kDeg2Rad, p = pitchDeg * kDeg2Rad;
    return {std::cos(p) * std::cos(y), std::sin(p), std::cos(p) * std::sin(y)};
}
inline Vec3 yawToRight(float yawDeg) {
    float y = yawDeg * kDeg2Rad;
    return {-std::sin(y), 0.0f, std::cos(y)};
}
inline float angleNormalize180(float a) {
    a = std::fmod(a + 180.0f, 360.0f);
    if (a < 0) a += 360.0f;
    return a - 180.0f;
}

struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    static Mat4 identity() { return Mat4{}; }
    float& at(int col, int row) { return m[col * 4 + row]; }
    float at(int col, int row) const { return m[col * 4 + row]; }

    Mat4 operator*(const Mat4& b) const {
        Mat4 r;
        for (int c = 0; c < 4; ++c)
            for (int rr = 0; rr < 4; ++rr) {
                float s = 0;
                for (int k = 0; k < 4; ++k) s += at(k, rr) * b.at(c, k);
                r.at(c, rr) = s;
            }
        return r;
    }
    Vec4 operator*(const Vec4& v) const {
        return {at(0, 0) * v.x + at(1, 0) * v.y + at(2, 0) * v.z + at(3, 0) * v.w,
                at(0, 1) * v.x + at(1, 1) * v.y + at(2, 1) * v.z + at(3, 1) * v.w,
                at(0, 2) * v.x + at(1, 2) * v.y + at(2, 2) * v.z + at(3, 2) * v.w,
                at(0, 3) * v.x + at(1, 3) * v.y + at(2, 3) * v.z + at(3, 3) * v.w};
    }
    Vec3 transformPoint(const Vec3& p) const { return (*this * Vec4(p, 1.0f)).xyz(); }

    static Mat4 translate(const Vec3& t) {
        Mat4 r;
        r.at(3, 0) = t.x; r.at(3, 1) = t.y; r.at(3, 2) = t.z;
        return r;
    }
    static Mat4 scale(const Vec3& s) {
        Mat4 r;
        r.at(0, 0) = s.x; r.at(1, 1) = s.y; r.at(2, 2) = s.z;
        return r;
    }
    // Rotation around +Y. Positive angle turns +X toward +Z, matching yaw convention.
    static Mat4 rotateY(float deg) {
        float a = deg * kDeg2Rad, c = std::cos(a), s = std::sin(a);
        Mat4 r;
        r.at(0, 0) = c;  r.at(2, 0) = -s;
        r.at(0, 2) = s;  r.at(2, 2) = c;
        return r;
    }
    static Mat4 rotateX(float deg) {
        float a = deg * kDeg2Rad, c = std::cos(a), s = std::sin(a);
        Mat4 r;
        r.at(1, 1) = c; r.at(2, 1) = -s;
        r.at(1, 2) = s; r.at(2, 2) = c;
        return r;
    }
    // Rotation around +Z. Positive angle turns +X toward +Y (used for pitch of yaw-0 models).
    static Mat4 rotateZ(float deg) {
        float a = deg * kDeg2Rad, c = std::cos(a), s = std::sin(a);
        Mat4 r;
        r.at(0, 0) = c; r.at(1, 0) = -s;
        r.at(0, 1) = s; r.at(1, 1) = c;
        return r;
    }
    static Mat4 perspective(float fovyDeg, float aspect, float zn, float zf) {
        float f = 1.0f / std::tan(fovyDeg * kDeg2Rad * 0.5f);
        Mat4 r;
        for (float& v : r.m) v = 0;
        r.at(0, 0) = f / aspect;
        r.at(1, 1) = f;
        r.at(2, 2) = (zf + zn) / (zn - zf);
        r.at(2, 3) = -1.0f;
        r.at(3, 2) = 2.0f * zf * zn / (zn - zf);
        return r;
    }
    static Mat4 ortho(float l, float r_, float b, float t, float n, float f) {
        Mat4 r;
        r.at(0, 0) = 2.0f / (r_ - l);
        r.at(1, 1) = 2.0f / (t - b);
        r.at(2, 2) = -2.0f / (f - n);
        r.at(3, 0) = -(r_ + l) / (r_ - l);
        r.at(3, 1) = -(t + b) / (t - b);
        r.at(3, 2) = -(f + n) / (f - n);
        return r;
    }
    static Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up) {
        Vec3 f = normalize(target - eye);
        Vec3 s = normalize(cross(f, up));
        Vec3 u = cross(s, f);
        Mat4 r;
        r.at(0, 0) = s.x; r.at(1, 0) = s.y; r.at(2, 0) = s.z;
        r.at(0, 1) = u.x; r.at(1, 1) = u.y; r.at(2, 1) = u.z;
        r.at(0, 2) = -f.x; r.at(1, 2) = -f.y; r.at(2, 2) = -f.z;
        r.at(3, 0) = -dot(s, eye);
        r.at(3, 1) = -dot(u, eye);
        r.at(3, 2) = dot(f, eye);
        return r;
    }
};

}  // namespace da
