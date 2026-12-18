// DEAD AIR - textures: GL wrappers and the procedural texture generator.
// All world materials are generated at load time into one 64x64 texture array (one layer per
// material). Alpha encodes an emissive mask (1 = self-illuminated pixel: screens, light panels).
#pragma once

#include <cstdint>
#include <vector>

#include "renderer/gl.h"

namespace da {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> px;  // RGBA8
    Image() = default;
    Image(int w_, int h_) : w(w_), h(h_), px((size_t)w_ * h_ * 4, 0) {}
    void set(int x, int y, float r, float g, float b, float a = 0.0f);
    void get(int x, int y, float& r, float& g, float& b) const;
};

class Texture2D {
public:
    ~Texture2D() { destroy(); }
    void create(const Image& img, bool nearest, bool mipmaps, bool repeat);
    void createEmpty(int w, int h, GLenum internalFmt, GLenum fmt, GLenum type, bool nearest);
    void destroy();
    void bind(int unit) const;
    GLuint id() const { return id_; }
    int width() const { return w_; }
    int height() const { return h_; }

private:
    GLuint id_ = 0;
    int w_ = 0, h_ = 0;
};

class TextureArray {
public:
    ~TextureArray() { destroy(); }
    void create(const std::vector<Image>& layers, bool nearest);
    void destroy();
    void bind(int unit) const;
    void setFilter(bool nearest);

private:
    GLuint id_ = 0;
};

namespace proc {
constexpr int kMaterialSize = 64;
Image materialTexture(int material);
Image grimeTexture();
Image staticNoise(int size);
}  // namespace proc

}  // namespace da
