// DEAD AIR - monospaced bitmap font baked from a TTF with stb_truetype (three sizes in one atlas).
#pragma once

#include <string>
#include <vector>

#include "renderer/texture.h"


namespace da {

struct Glyph {
    float u0, v0, u1, v1;  // atlas coords
    float x0, y0, x1, y1;  // quad offsets at the baked size (pixels, y down)
    float advance;
};

class Font {
public:
    bool load(const std::string& ttfPath);
    void destroy() { atlas_.destroy(); }
    const Texture2D& atlas() const { return atlas_; }
    // Picks the best baked size for a requested pixel height; returns scale to apply.
    const Glyph& glyph(char c, float pixelHeight, float& scale) const;
    float lineHeight(float px) const { return px * 1.15f; }
    float whiteU() const { return whiteU_; }
    float whiteV() const { return whiteV_; }

private:
    static constexpr int kSizes = 3;
    float sizes_[kSizes] = {16.0f, 30.0f, 72.0f};
    std::vector<Glyph> glyphs_[kSizes];  // ASCII 32..126
    Texture2D atlas_;
    float whiteU_ = 0, whiteV_ = 0;
};

}  // namespace da
