#include "renderer/postfx.h"

#include <algorithm>
#include <cmath>

#include "core/log.h"

namespace da {

void PostFX::init() { glGenVertexArrays(1, &emptyVao_); }

void PostFX::destroy() {
    scene_.destroy();
    a_.destroy();
    b_.destroy();
    history_.destroy();
    if (emptyVao_) glDeleteVertexArrays(1, &emptyVao_);
    emptyVao_ = 0;
}

void PostFX::resize(int w, int h, float renderScale) {
    renderScale = clampf(renderScale, 0.2f, 1.0f);
    if (w == winW_ && h == winH_ && renderScale == scale_ && scene_.valid()) return;
    winW_ = w;
    winH_ = h;
    scale_ = renderScale;
    int sw = std::max(64, (int)std::lround(w * renderScale)), sh = std::max(48, (int)std::lround(h * renderScale));
    scene_.create(sw, sh, true, pixelUpscale_);
    a_.create(w, h, false, false);
    b_.create(w, h, false, false);
    history_.create(w, h, false, false);
    historyValid_ = false;
    LOGI("render targets: scene %dx%d, output %dx%d", sw, sh, w, h);
}

void PostFX::beginScene() { scene_.bind(); }

void PostFX::pass(Shader* sh, const Framebuffer& src, const Framebuffer& dst) {
    dst.bind();
    src.bindTexture(0);
    sh->set("uSrc", 0);
    sh->set("uResolution", Vec2{(float)dst.width(), (float)dst.height()});
    sh->set("uSrcResolution", Vec2{(float)src.width(), (float)src.height()});
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void PostFX::process(ShaderManager& sm, const PostSettings& s, const PostFrameFx& fx, float time,
                     const Texture2D& noise) {
    ++frame_;
    if (s.pixelUpscale != pixelUpscale_) {
        pixelUpscale_ = s.pixelUpscale;
        int w = winW_, h = winH_;
        winW_ = 0;
        resize(w, h, scale_);
    }
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    noise.bind(1);

    auto common = [&](Shader* sh) {
        sh->use();
        sh->set("uNoise", 1);
        sh->set("uTime", time);
        sh->set("uFrame", (float)(frame_ % 4096));
        sh->set("uSignalLoss", fx.signalLoss);
        sh->set("uGlitch", fx.glitch);
    };

    // 1. grade (always runs: also performs the upscale from render resolution)
    Shader* grade = sm.get("post/grade");
    const Framebuffer* src = &scene_;
    Framebuffer* dst = &a_;
    auto next = [&] { src = dst; dst = (src == &a_) ? &b_ : &a_; };
    if (grade) {
        common(grade);
        grade->set("uEnabled", s.grade ? s.gradeStrength : 0.0f);
        grade->set("uExposure", s.exposure);
        grade->set("uFlash", fx.flash);
        grade->set("uDamage", fx.damage);
        pass(grade, *src, *dst);
        next();
    }
    // 2. chromatic aberration / channel misalignment
    Shader* chroma = sm.get("post/chroma");
    if (chroma && s.chroma && s.chromaAmount > 0.001f) {
        common(chroma);
        chroma->set("uAmount", s.chromaAmount + fx.damage * 0.8f + fx.glitch);
        pass(chroma, *src, *dst);
        next();
    }
    // 3. VHS tape: bleed, noise, distortion
    Shader* vhs = sm.get("post/vhs");
    bool vhsOn = (s.vhs || s.noise || s.distortion || fx.signalLoss > 0) && vhs;
    if (vhsOn) {
        common(vhs);
        vhs->set("uBleed", s.vhs ? s.vhsAmount : 0.0f);
        vhs->set("uNoiseAmt", (s.noise ? s.noiseAmount : 0.0f));
        vhs->set("uDistort", (s.distortion ? s.distortionAmount : 0.0f));
        pass(vhs, *src, *dst);
        next();
    }
    // 4. persistence (ghosting) against the history buffer
    Shader* persist = sm.get("post/persist");
    if (persist && s.persistence && s.persistenceAmount > 0.001f) {
        common(persist);
        history_.bindTexture(2);
        persist->set("uHistory", 2);
        persist->set("uAmount", historyValid_ ? s.persistenceAmount : 0.0f);
        pass(persist, *src, *dst);
        next();
        // keep this frame as history
        glBindFramebuffer(GL_READ_FRAMEBUFFER, src->fbo());
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, history_.fbo());
        glBlitFramebuffer(0, 0, src->width(), src->height(), 0, 0, history_.width(), history_.height(),
                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
        historyValid_ = true;
    } else {
        historyValid_ = false;
    }
    cur_ = src;
    cur_->bind();  // UI may now draw into the broadcast image
}

void PostFX::present(ShaderManager& sm, const PostSettings& s, const PostFrameFx& fx, float time,
                     const Texture2D& noise) {
    Framebuffer::bindDefault(winW_, winH_);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    Shader* sh = s.crt ? sm.get("post/crt") : sm.get("post/copy");
    if (!sh || !cur_) return;
    sh->use();
    noise.bind(1);
    sh->set("uNoise", 1);
    sh->set("uTime", time);
    sh->set("uFrame", (float)(frame_ % 4096));
    sh->set("uScanlines", s.scanlines);
    sh->set("uCurvature", s.curvature ? 1.0f : 0.0f);
    sh->set("uInterlace", s.interlace ? 1.0f : 0.0f);
    sh->set("uVignette", s.vignette);
    sh->set("uSignalLoss", fx.signalLoss);
    cur_->bindTexture(0);
    sh->set("uSrc", 0);
    sh->set("uResolution", Vec2{(float)winW_, (float)winH_});
    sh->set("uSrcResolution", Vec2{(float)cur_->width(), (float)cur_->height()});
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

}  // namespace da
