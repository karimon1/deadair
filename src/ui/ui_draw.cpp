#include "ui/ui_draw.h"

namespace da {

bool UIDraw::init(const std::string& fontPath) {
    if (!font_.load(fontPath)) return false;
    vb_.create(sizeof(V), {{0, 3, offsetof(V, pos)}, {2, 2, offsetof(V, uv)}, {3, 4, offsetof(V, c)}}, true);
    return true;
}

void UIDraw::destroy() {
    vb_.destroy();
    font_.destroy();
}

void UIDraw::begin(int w, int h) {
    w_ = w;
    h_ = h;
    verts_.clear();
}

void UIDraw::quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const Vec4& c, float skew) {
    // skew shifts the top edge right (italic)
    float s = (y1 - y0) * skew;
    V a{{x0 + s, y0, 0}, {u0, v0}, c}, b{{x1 + s, y0, 0}, {u1, v0}, c}, cc{{x1, y1, 0}, {u1, v1}, c}, d{{x0, y1, 0}, {u0, v1}, c};
    verts_.insert(verts_.end(), {a, b, cc, a, cc, d});
}

void UIDraw::rect(float x, float y, float w, float h, const Vec4& c) {
    float u = font_.whiteU(), v = font_.whiteV();
    quad(x, y, x + w, y + h, u, v, u, v, c, 0);
}

void UIDraw::rectOutline(float x, float y, float w, float h, float t, const Vec4& c) {
    rect(x, y, w, t, c);
    rect(x, y + h - t, w, t, c);
    rect(x, y, t, h, c);
    rect(x + w - t, y, t, h, c);
}

float UIDraw::textWidth(const std::string& s, float px, float stretchX) const {
    float w = 0, scale;
    for (char ch : s) w += font_.glyph(ch, px, scale).advance * scale * stretchX;
    return w;
}

float UIDraw::rawText(float x, float y, const std::string& s, float px, const Vec4& c, float stretchX, float skew) {
    // y is the top of the text line; baseline sits at ~0.8 * px
    float base = y + px * 0.8f, pen = x, scale;
    for (char ch : s) {
        const Glyph& g = font_.glyph(ch, px, scale);
        if (ch != ' ')
            quad(pen + g.x0 * scale * stretchX, base + g.y0 * scale, pen + g.x1 * scale * stretchX, base + g.y1 * scale, g.u0,
                 g.v0, g.u1, g.v1, c, skew);
        pen += g.advance * scale * stretchX;
    }
    return pen - x;
}

float UIDraw::text(float x, float y, const std::string& s, float px, const Vec4& c, uint32_t flags, float stretchX) {
    float w = textWidth(s, px, stretchX);
    if (flags & TXT_CENTER) x -= w * 0.5f;
    else if (flags & TXT_RIGHT) x -= w;
    x = std::floor(x);
    y = std::floor(y);
    float skew = (flags & TXT_ITALIC) ? -0.18f : 0.0f;
    if (flags & TXT_SHADOW) rawText(x + std::max(1.0f, px / 16), y + std::max(1.0f, px / 16), s, px, {0, 0, 0, c.w * 0.8f}, stretchX, skew);
    if (flags & TXT_CHROMA) {
        float o = std::max(1.0f, px / 22.0f);
        rawText(x - o, y, s, px, {1.0f, 0.1f, 0.2f, c.w * 0.7f}, stretchX, skew);
        rawText(x + o, y, s, px, {0.1f, 0.9f, 1.0f, c.w * 0.7f}, stretchX, skew);
    }
    rawText(x, y, s, px, c, stretchX, skew);
    return w;
}

void UIDraw::flush(ShaderManager& sm) {
    if (verts_.empty()) return;
    Shader* s = sm.get("ui/ui");
    if (!s) return;
    s->use();
    s->set("uProj", Mat4::ortho(0, (float)w_, (float)h_, 0, -1, 1));
    s->set("uAtlas", 0);
    font_.atlas().bind(0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    vb_.upload(verts_.data(), verts_.size() * sizeof(V));
    vb_.draw(GL_TRIANGLES, 0, (GLsizei)verts_.size());
    glDisable(GL_BLEND);
    verts_.clear();
}

}  // namespace da
