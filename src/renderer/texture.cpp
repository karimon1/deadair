#include "renderer/texture.h"

#include <algorithm>
#include <cmath>

#include "core/math.h"
#include "core/rng.h"
#include "gameplay/game_types.h"

namespace da {

// ---------------------------------------------------------------- Image
void Image::set(int x, int y, float r, float g, float b, float a) {
    x = ((x % w) + w) % w;
    y = ((y % h) + h) % h;
    uint8_t* p = &px[((size_t)y * w + x) * 4];
    p[0] = (uint8_t)(saturate(r) * 255.0f + 0.5f);
    p[1] = (uint8_t)(saturate(g) * 255.0f + 0.5f);
    p[2] = (uint8_t)(saturate(b) * 255.0f + 0.5f);
    p[3] = (uint8_t)(saturate(a) * 255.0f + 0.5f);
}

void Image::get(int x, int y, float& r, float& g, float& b) const {
    x = ((x % w) + w) % w;
    y = ((y % h) + h) % h;
    const uint8_t* p = &px[((size_t)y * w + x) * 4];
    r = p[0] / 255.0f;
    g = p[1] / 255.0f;
    b = p[2] / 255.0f;
}

// ---------------------------------------------------------------- GL wrappers
void Texture2D::create(const Image& img, bool nearest, bool mipmaps, bool repeat) {
    destroy();
    w_ = img.w;
    h_ = img.h;
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.w, img.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.px.data());
    GLint minf = mipmaps ? (nearest ? GL_NEAREST_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_LINEAR) : (nearest ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minf);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    GLint wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    if (mipmaps) glGenerateMipmap(GL_TEXTURE_2D);
}

void Texture2D::createEmpty(int w, int h, GLenum internalFmt, GLenum fmt, GLenum type, bool nearest) {
    destroy();
    w_ = w;
    h_ = h;
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)internalFmt, w, h, 0, fmt, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void Texture2D::destroy() {
    if (id_) glDeleteTextures(1, &id_);
    id_ = 0;
}

void Texture2D::bind(int unit) const {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, id_);
}

void TextureArray::create(const std::vector<Image>& layers, bool nearest) {
    destroy();
    if (layers.empty()) return;
    int w = layers[0].w, h = layers[0].h;
    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, id_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, w, h, (GLsizei)layers.size(), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    for (size_t i = 0; i < layers.size(); ++i)
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, (GLint)i, w, h, 1, GL_RGBA, GL_UNSIGNED_BYTE, layers[i].px.data());
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    setFilter(nearest);
}

void TextureArray::setFilter(bool nearest) {
    if (!id_) return;
    glBindTexture(GL_TEXTURE_2D_ARRAY, id_);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, nearest ? GL_NEAREST_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
}

void TextureArray::destroy() {
    if (id_) glDeleteTextures(1, &id_);
    id_ = 0;
}

void TextureArray::bind(int unit) const {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, id_);
}

// ---------------------------------------------------------------- procedural generation
namespace proc {
namespace {
constexpr int N = kMaterialSize;

// Tileable value noise with the given lattice period.
float vnoise(float x, float y, int period, uint32_t seed) {
    int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    float fx = x - x0, fy = y - y0;
    auto h = [&](int ix, int iy) {
        ix = ((ix % period) + period) % period;
        iy = ((iy % period) + period) % period;
        return hash01((uint32_t)(ix * 73856093) ^ (uint32_t)(iy * 19349663) ^ seed);
    };
    float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    float a = lerpf(h(x0, y0), h(x0 + 1, y0), sx);
    float b = lerpf(h(x0, y0 + 1), h(x0 + 1, y0 + 1), sx);
    return lerpf(a, b, sy);
}

// Fractal noise over the texture, tileable. Returns ~[0,1].
float fbm(int x, int y, int baseCells, int octaves, uint32_t seed) {
    float sum = 0, amp = 0.5f, norm = 0;
    int cells = baseCells;
    for (int o = 0; o < octaves; ++o) {
        float fx = (float)x / N * cells, fy = (float)y / N * cells;
        sum += vnoise(fx, fy, cells, seed + (uint32_t)o * 101u) * amp;
        norm += amp;
        amp *= 0.5f;
        cells *= 2;
    }
    return sum / norm;
}

float px01(int x, int y, uint32_t seed) { return hash01(((uint32_t)x * 92837111u) ^ ((uint32_t)y * 689287499u) ^ seed); }

Image concrete(uint32_t seed, Vec3 tint) {
    Image im(N, N);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float n = fbm(x, y, 4, 4, seed);
            float g = 0.35f + n * 0.35f + (px01(x, y, seed) - 0.5f) * 0.08f;
            // vertical stains running down from form-tie holes
            float stain = fbm(x, y / 8, 8, 2, seed + 7) > 0.62f ? 0.82f : 1.0f;
            g *= stain;
            bool tie = (x % 32 == 7 || x % 32 == 8) && (y % 32 == 9 || y % 32 == 10);
            if (tie) g *= 0.3f;
            if (y % 32 == 0) g *= 0.75f;  // pour line
            im.set(x, y, g * tint.x, g * tint.y, g * tint.z);
        }
    return im;
}

Image tiles(int tile, Vec3 base, Vec3 grout, uint32_t seed, float variation) {
    Image im(N, N);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            int tx = x / tile, ty = y / tile;
            bool g = (x % tile == 0) || (y % tile == 0);
            float v = 1.0f + (hash01((uint32_t)(tx * 31 + ty * 17) ^ seed) - 0.5f) * variation;
            float grime = 0.75f + fbm(x, y, 4, 3, seed + 3) * 0.4f;
            Vec3 c = g ? grout : base * v;
            c = c * grime;
            // occasional cracked / missing tile
            if (!g && hash01((uint32_t)(tx * 7 + ty * 13) ^ (seed * 3)) > 0.93f) c = c * 0.55f;
            im.set(x, y, c.x, c.y, c.z);
        }
    return im;
}
}  // namespace

Image materialTexture(int m) {
    Rng rng(1000 + (uint64_t)m);
    switch (m) {
        case MAT_CONCRETE: return concrete(11, {1.0f, 1.0f, 0.93f});
        case MAT_TILE_GREEN: return tiles(8, {0.42f, 0.55f, 0.32f}, {0.16f, 0.18f, 0.12f}, 21, 0.25f);
        case MAT_TILE_BLUE: return tiles(8, {0.35f, 0.45f, 0.58f}, {0.12f, 0.13f, 0.16f}, 23, 0.2f);
        case MAT_CEILING: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    bool bar = x % 32 == 0 || y % 32 == 0;
                    float speck = px01(x, y, 5) > 0.88f ? 0.78f : 1.0f;
                    float stain = fbm(x, y, 2, 3, 77) > 0.66f ? 0.8f : 1.0f;
                    float v = 0.72f * speck * stain;
                    if (bar) im.set(x, y, 0.42f, 0.42f, 0.38f);
                    else im.set(x, y, v, v * 0.98f, v * 0.86f);
                }
            return im;
        }
        case MAT_CARPET: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    float n = fbm(x, y, 8, 3, 31) * 0.5f + px01(x, y, 32) * 0.5f;
                    int dx = std::abs((x % 16) - 8), dy = std::abs((y % 16) - 8);
                    bool diamond = dx + dy == 6;
                    Vec3 c = Vec3{0.22f, 0.24f, 0.33f} * (0.7f + n * 0.5f);
                    if (diamond) c = c * 1.35f + Vec3{0.05f, 0.03f, 0.0f};
                    im.set(x, y, c.x, c.y, c.z);
                }
            return im;
        }
        case MAT_GRATE: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    int u = (x + y) % 8, v = (x - y + 64) % 8;
                    bool hole = u > 1 && v > 1;
                    float n = 0.8f + fbm(x, y, 4, 2, 41) * 0.4f;
                    Vec3 c = hole ? Vec3{0.04f, 0.045f, 0.04f} : Vec3{0.4f, 0.41f, 0.38f} * n;
                    im.set(x, y, c.x, c.y, c.z);
                }
            return im;
        }
        case MAT_HAZARD: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    bool stripe = ((x + y) / 8) % 2 == 0;
                    float chip = fbm(x, y, 8, 3, 51);
                    Vec3 c = stripe ? Vec3{0.85f, 0.7f, 0.1f} : Vec3{0.06f, 0.06f, 0.05f};
                    if (chip > 0.68f) c = Vec3{0.35f, 0.33f, 0.3f};
                    c = c * (0.75f + fbm(x, y, 4, 2, 52) * 0.35f);
                    im.set(x, y, c.x, c.y, c.z);
                }
            return im;
        }
        case MAT_WOODPANEL: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    float grain = std::sin((x + fbm(x, y, 2, 3, 61) * 12.0f) * 1.3f) * 0.5f + 0.5f;
                    Vec3 c = Vec3{0.38f, 0.24f, 0.13f} * (0.75f + grain * 0.35f);
                    if (x % 16 == 0) c = c * 0.35f;
                    im.set(x, y, c.x, c.y, c.z);
                }
            return im;
        }
        case MAT_RUST: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    float n = fbm(x, y, 4, 4, 71);
                    Vec3 c = lerp(Vec3{0.22f, 0.12f, 0.07f}, Vec3{0.55f, 0.3f, 0.12f}, n);
                    if (px01(x, y, 72) > 0.95f) c = c * 0.4f;
                    im.set(x, y, c.x, c.y, c.z);
                }
            return im;
        }
        case MAT_CRTWALL: {
            // wall of small monitors; screen pixels are emissive (alpha) and show crude glyphs
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    int cx = x % 16, cy = y % 16, id = (x / 16) + (y / 16) * 4;
                    bool screen = cx >= 2 && cx <= 13 && cy >= 3 && cy <= 12;
                    if (!screen) {
                        float b = (cx == 0 || cy == 0) ? 0.08f : 0.28f;
                        im.set(x, y, b, b * 0.97f, b * 0.9f);
                        continue;
                    }
                    Vec3 tint = (id % 3 == 0) ? Vec3{0.4f, 1.0f, 0.5f} : (id % 3 == 1 ? Vec3{0.45f, 0.6f, 1.0f} : Vec3{1.0f, 0.4f, 0.7f});
                    // glyph: hashed blocky pattern, plus an "eye" on some screens
                    int gx = (cx - 2) / 2, gy = (cy - 3) / 2;
                    bool on = hash01((uint32_t)(gx * 7 + gy * 31 + id * 131)) > 0.55f;
                    if (id % 5 == 2) {
                        float ex = cx - 7.5f, ey = cy - 7.5f;
                        float r = std::sqrt(ex * ex * 0.6f + ey * ey);
                        on = r < 4.0f && r > 1.5f;
                    }
                    float scan = (cy % 2) ? 0.8f : 1.0f;
                    Vec3 c = tint * (on ? 0.95f : 0.18f) * scan;
                    im.set(x, y, c.x, c.y, c.z, 1.0f);
                }
            return im;
        }
        case MAT_LIGHTPANEL: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    bool frame = x % 32 < 2 || y % 32 < 2;
                    bool tube = (y % 32) % 10 < 4;
                    Vec3 c = frame ? Vec3{0.3f, 0.3f, 0.28f} : (tube ? Vec3{0.95f, 1.0f, 0.85f} : Vec3{0.75f, 0.85f, 0.7f});
                    im.set(x, y, c.x, c.y, c.z, frame ? 0.0f : 1.0f);
                }
            return im;
        }
        case MAT_SLUDGE: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    float n = fbm(x, y, 4, 4, 91);
                    float bubble = px01(x / 2, y / 2, 92) > 0.94f ? 0.4f : 0.0f;
                    Vec3 c = Vec3{0.25f, 0.55f, 0.08f} * (0.5f + n) + Vec3{bubble, bubble, 0.1f};
                    im.set(x, y, c.x, c.y, c.z, 0.6f);
                }
            return im;
        }
        case MAT_SKY: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) im.set(x, y, 0.5f, 0.6f, 0.3f, 1.0f);
            return im;
        }
        case MAT_BLOCK: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    int row = y / 16;
                    int xo = (x + (row % 2) * 16) % 32;
                    bool mortar = (y % 16) < 2 || xo < 2;
                    float n = fbm(x, y, 8, 3, 101) * 0.3f + px01(x, y, 102) * 0.15f;
                    float bv = 0.85f + hash01((uint32_t)(row * 13 + (x + (row % 2) * 16) / 32)) * 0.2f;
                    Vec3 c = mortar ? Vec3{0.25f, 0.25f, 0.22f} : Vec3{0.5f, 0.49f, 0.43f} * (bv * (0.8f + n));
                    im.set(x, y, c.x, c.y, c.z);
                }
            return im;
        }
        case MAT_POSTER: {
            // a faded institutional poster: header bar, an eye, lines of illegible text
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    float paper = 0.78f + fbm(x, y, 4, 3, 111) * 0.15f;
                    Vec3 c{paper, paper * 0.95f, paper * 0.78f};
                    if (y >= 52 && y < 60) c = Vec3{0.6f, 0.1f, 0.12f};
                    float ex = (x - 32) * 0.7f, ey = y - 34.0f;
                    float r = std::sqrt(ex * ex + ey * ey);
                    if (r < 12 && r > 9) c = Vec3{0.1f, 0.1f, 0.1f};
                    if (r < 4) c = Vec3{0.05f, 0.25f, 0.3f};
                    if (y < 18 && y > 4 && y % 4 < 2 && x > 6 && x < 58 && hash01((uint32_t)(x / 3 + y * 9)) > 0.35f)
                        c = Vec3{0.15f, 0.15f, 0.18f};
                    if (x < 2 || x > 61 || y < 2 || y > 61) c = c * 0.5f;
                    im.set(x, y, c.x, c.y, c.z);
                }
            return im;
        }
        case MAT_PADMAT: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    int cy = (y + 64) % 16;
                    int d = std::abs(x % 32 - 16);
                    bool chevron = std::abs(cy - (16 - d / 2)) < 2 || std::abs(cy - (8 - d / 2 + 16) % 16) < 1;
                    Vec3 c = chevron ? Vec3{0.2f, 1.0f, 0.9f} : Vec3{0.08f, 0.09f, 0.12f};
                    im.set(x, y, c.x, c.y, c.z, chevron ? 1.0f : 0.0f);
                }
            return im;
        }
        case MAT_CHECKER: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    bool w = ((x / 16) + (y / 16)) % 2 == 0;
                    float dirt = 0.7f + fbm(x, y, 4, 3, 131) * 0.35f;
                    Vec3 c = w ? Vec3{0.78f, 0.75f, 0.6f} : Vec3{0.08f, 0.08f, 0.09f};
                    im.set(x, y, c.x * dirt, c.y * dirt, c.z * dirt);
                }
            return im;
        }
        case MAT_DRYWALL:
        default: {
            Image im(N, N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    float n = 0.62f + fbm(x, y, 4, 4, 141) * 0.12f + (px01(x, y, 142) - 0.5f) * 0.04f;
                    float stain = fbm(x, y, 2, 3, 143);
                    Vec3 c{n, n * 0.96f, n * 0.78f};
                    if (stain > 0.64f) c = c * Vec3{0.85f, 0.8f, 0.6f};
                    im.set(x, y, c.x, c.y, c.z);
                }
            return im;
        }
    }
}

Image grimeTexture() {
    Image im(N, N);
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            float n = 0.75f + fbm(x, y, 4, 4, 151) * 0.3f + (px01(x, y, 152) - 0.5f) * 0.1f;
            im.set(x, y, n, n, n);
        }
    return im;
}

Image staticNoise(int size) {
    Image im(size, size);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            float a = hash01((uint32_t)(x * 7919 + y * 104729)), b = hash01((uint32_t)(x * 31 + y * 131071 + 7)),
                  c = hash01((uint32_t)(x * 613 + y * 2153 + 99)), d = hash01((uint32_t)(x * 5 + y * 9973 + 3));
            im.set(x, y, a, b, c, d);
        }
    return im;
}
}  // namespace proc

}  // namespace da
