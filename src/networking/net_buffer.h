// DEAD AIR - bounds-checked binary serialization (little endian).
// Readers never throw or read past the end: any malformed access sets fail() and returns zeros,
// so decoders can validate once at the end of a message.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "core/math.h"

namespace da {

class ByteWriter {
public:
    void u8(uint8_t v) { buf_.push_back(v); }
    void i8(int8_t v) { u8((uint8_t)v); }
    void u16(uint16_t v) { u8(v & 0xff); u8(v >> 8); }
    void i16(int16_t v) { u16((uint16_t)v); }
    void u32(uint32_t v) { u16(v & 0xffff); u16(v >> 16); }
    void i32(int32_t v) { u32((uint32_t)v); }
    void u64(uint64_t v) { u32((uint32_t)v); u32((uint32_t)(v >> 32)); }
    void f32(float v) {
        uint32_t u;
        std::memcpy(&u, &v, 4);
        u32(u);
    }
    void vec3(const Vec3& v) { f32(v.x); f32(v.y); f32(v.z); }
    // Quantized vector, 1/8 unit precision within +-4095 units/s
    void vec3q(const Vec3& v, float scale) {
        auto q = [&](float f) {
            float s = std::round(f * scale);
            return (int16_t)std::max(-32767.0f, std::min(32767.0f, std::isfinite(s) ? s : 0.0f));
        };
        i16(q(v.x)); i16(q(v.y)); i16(q(v.z));
    }
    void angle16(float deg) {
        float a = std::fmod(deg, 360.0f);
        if (a < 0) a += 360.0f;
        u16((uint16_t)((int)std::lround(a * 65536.0f / 360.0f) & 0xffff));
    }
    void str(const std::string& s, size_t maxLen = 255) {
        size_t n = std::min(s.size(), std::min<size_t>(maxLen, 255));
        u8((uint8_t)n);
        buf_.insert(buf_.end(), s.begin(), s.begin() + (long)n);
    }
    void bytes(const void* p, size_t n) {
        const uint8_t* b = (const uint8_t*)p;
        buf_.insert(buf_.end(), b, b + n);
    }
    const std::vector<uint8_t>& data() const { return buf_; }
    size_t size() const { return buf_.size(); }
    void clear() { buf_.clear(); }

private:
    std::vector<uint8_t> buf_;
};

class ByteReader {
public:
    ByteReader(const uint8_t* data, size_t size) : d_(data), n_(size) {}
    bool fail() const { return fail_; }
    bool ok() const { return !fail_; }
    size_t remaining() const { return fail_ ? 0 : n_ - pos_; }
    bool atEnd() const { return pos_ == n_; }

    uint8_t u8() {
        if (pos_ + 1 > n_) { fail_ = true; return 0; }
        return d_[pos_++];
    }
    int8_t i8() { return (int8_t)u8(); }
    uint16_t u16() { uint16_t a = u8(); uint16_t b = u8(); return (uint16_t)(a | (b << 8)); }
    int16_t i16() { return (int16_t)u16(); }
    uint32_t u32() { uint32_t a = u16(); uint32_t b = u16(); return a | (b << 16); }
    int32_t i32() { return (int32_t)u32(); }
    uint64_t u64() { uint64_t a = u32(); uint64_t b = u32(); return a | (b << 32); }
    float f32() {
        uint32_t u = u32();
        float f;
        std::memcpy(&f, &u, 4);
        if (!std::isfinite(f)) { fail_ = true; return 0.0f; }  // reject NaN/Inf from the wire
        return f;
    }
    Vec3 vec3() { float x = f32(), y = f32(), z = f32(); return {x, y, z}; }
    Vec3 vec3q(float scale) {
        float x = i16() / scale, y = i16() / scale, z = i16() / scale;
        return {x, y, z};
    }
    float angle16() { return u16() * 360.0f / 65536.0f; }
    std::string str(size_t maxLen = 255) {
        size_t n = u8();
        if (n > maxLen || pos_ + n > n_) { fail_ = true; return {}; }
        std::string s((const char*)d_ + pos_, n);
        pos_ += n;
        return s;
    }

private:
    const uint8_t* d_;
    size_t n_;
    size_t pos_ = 0;
    bool fail_ = false;
};

}  // namespace da
