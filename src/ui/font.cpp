#include "ui/font.h"

#include "core/fs.h"
#include "core/log.h"
#include "stb_truetype.h"

namespace da {

namespace {
constexpr int kAtlas = 1024;
constexpr int kFirst = 32, kCount = 95;
}  // namespace

bool Font::load(const std::string& path) {
    auto ttf = fsReadBinary(path);
    if (!ttf) {
        LOGE("font missing: %s", path.c_str());
        return false;
    }
    std::vector<uint8_t> pixels((size_t)kAtlas * kAtlas, 0);
    stbtt_pack_context pc;
    // leave the bottom rows free for the white block used by flat rectangles
    if (!stbtt_PackBegin(&pc, pixels.data(), kAtlas, kAtlas - 8, kAtlas, 2, nullptr)) return false;
    stbtt_PackSetOversampling(&pc, 1, 1);
    std::vector<stbtt_packedchar> packed[kSizes];
    for (int s = 0; s < kSizes; ++s) {
        packed[s].resize(kCount);
        if (!stbtt_PackFontRange(&pc, ttf->data(), 0, sizes_[s], kFirst, kCount, packed[s].data())) {
            LOGE("font pack failed at size %.0f", sizes_[s]);
            stbtt_PackEnd(&pc);
            return false;
        }
    }
    stbtt_PackEnd(&pc);
    for (int y = kAtlas - 4; y < kAtlas; ++y)
        for (int x = kAtlas - 4; x < kAtlas; ++x) pixels[(size_t)y * kAtlas + x] = 255;
    whiteU_ = (kAtlas - 2.0f) / kAtlas;
    whiteV_ = (kAtlas - 2.0f) / kAtlas;

    for (int s = 0; s < kSizes; ++s) {
        glyphs_[s].resize(kCount);
        for (int i = 0; i < kCount; ++i) {
            const stbtt_packedchar& p = packed[s][i];
            Glyph& g = glyphs_[s][i];
            g.u0 = p.x0 / (float)kAtlas;
            g.v0 = p.y0 / (float)kAtlas;
            g.u1 = p.x1 / (float)kAtlas;
            g.v1 = p.y1 / (float)kAtlas;
            g.x0 = p.xoff;
            g.y0 = p.yoff;
            g.x1 = p.xoff2;
            g.y1 = p.yoff2;
            g.advance = p.xadvance;
        }
    }
    Image img(kAtlas, kAtlas);
    for (size_t i = 0; i < pixels.size(); ++i) {
        img.px[i * 4 + 0] = pixels[i];
        img.px[i * 4 + 1] = pixels[i];
        img.px[i * 4 + 2] = pixels[i];
        img.px[i * 4 + 3] = 255;
    }
    atlas_.create(img, false, true, false);
    LOGI("font baked: %s", path.c_str());
    return true;
}

const Glyph& Font::glyph(char c, float px, float& scale) const {
    int s = 0;
    while (s < kSizes - 1 && sizes_[s] < px * 0.95f) ++s;
    scale = px / sizes_[s];
    int idx = (unsigned char)c - kFirst;
    if (idx < 0 || idx >= kCount) idx = '?' - kFirst;
    return glyphs_[s][idx];
}

}  // namespace da
