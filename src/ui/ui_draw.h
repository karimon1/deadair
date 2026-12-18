// DEAD AIR - immediate-mode 2D batch renderer for menus and HUD (pixel coordinates, y down).
#pragma once

#include <string>
#include <vector>

#include "core/math.h"
#include "renderer/mesh.h"
#include "renderer/shader.h"
#include "ui/font.h"

namespace da {

enum TextFlags : uint32_t {
    TXT_LEFT = 0,
    TXT_CENTER = 1 << 0,
    TXT_RIGHT = 1 << 1,
    TXT_SHADOW = 1 << 2,
    TXT_CHROMA = 1 << 3,   // red/cyan misregistered copies: aggressive broadcast type
    TXT_ITALIC = 1 << 4,
};

class UIDraw {
public:
    bool init(const std::string& fontPath);
    void destroy();
    void begin(int w, int h);
    void flush(ShaderManager& sm);

    void rect(float x, float y, float w, float h, const Vec4& c);
    void rectOutline(float x, float y, float w, float h, float t, const Vec4& c);
    // Returns the advance width.
    float text(float x, float y, const std::string& s, float px, const Vec4& c, uint32_t flags = 0, float stretchX = 1.0f);
    float textWidth(const std::string& s, float px, float stretchX = 1.0f) const;
    int width() const { return w_; }
    int height() const { return h_; }
    float time = 0;

private:
    struct V {
        Vec3 pos;
        Vec2 uv;
        Vec4 c;
    };
    void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const Vec4& c, float skew);
    float rawText(float x, float y, const std::string& s, float px, const Vec4& c, float stretchX, float skew);
    Font font_;
    std::vector<V> verts_;
    VertexBuffer vb_;
    int w_ = 1, h_ = 1;
};

}  // namespace da
