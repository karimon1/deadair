// DEAD AIR - render targets for the scene and the post-processing chain.
#pragma once

#include "renderer/gl.h"

namespace da {

class Framebuffer {
public:
    ~Framebuffer() { destroy(); }
    // Creates an RGBA8 color target (optionally with a depth renderbuffer).
    bool create(int w, int h, bool depth, bool nearest);
    void destroy();
    void bind() const;
    static void bindDefault(int w, int h);
    void bindTexture(int unit) const;
    GLuint fbo() const { return fbo_; }
    int width() const { return w_; }
    int height() const { return h_; }
    bool valid() const { return fbo_ != 0; }

private:
    GLuint fbo_ = 0, tex_ = 0, depth_ = 0;
    int w_ = 0, h_ = 0;
};

}  // namespace da
