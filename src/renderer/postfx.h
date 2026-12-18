// DEAD AIR - modular post-processing pipeline ("the broadcast chain").
//
//   scene (render-scale FBO)
//     -> grade        color grading, sickly tint, crushed blacks, overexposure, upscale
//     -> chroma       chromatic aberration + color-channel misalignment
//     -> vhs          tape bleed, analog noise, tracking bands, horizontal signal distortion
//     -> persistence  frame persistence / ghosting (history buffer)
//     -> [UI composited here when ui_through_crt is on]
//     -> crt          scanlines, shadow mask, curvature, interlacing, vignette -> screen
//
// Every stage is a separate GLSL program and can be toggled and scaled independently.
#pragma once

#include "renderer/framebuffer.h"
#include "renderer/shader.h"
#include "renderer/texture.h"

namespace da {

struct PostSettings {
    float renderScale = 1.0f;
    bool pixelUpscale = true;  // nearest-neighbour upscale of low render resolutions
    bool grade = true;
    float gradeStrength = 1.0f;
    float exposure = 1.0f;
    bool chroma = true;
    float chromaAmount = 0.5f;
    bool vhs = true;
    float vhsAmount = 0.5f;
    bool noise = true;
    float noiseAmount = 0.4f;
    bool distortion = true;
    float distortionAmount = 0.4f;
    bool persistence = true;
    float persistenceAmount = 0.3f;
    bool crt = true;
    float scanlines = 0.45f;
    bool curvature = true;
    bool interlace = true;
    float vignette = 0.5f;
};

// Per-frame transient effects driven by gameplay.
struct PostFrameFx {
    float damage = 0;      // red signal flash
    float flash = 0;       // overexposure
    float signalLoss = 0;  // 0..1 heavy static (connection lost / death)
    float glitch = 0;      // momentary sync glitch
};

class PostFX {
public:
    void init();
    void destroy();
    void resize(int winW, int winH, float renderScale);
    void beginScene();
    // Runs grade..persistence. Leaves the result bound as the current target for UI drawing.
    void process(ShaderManager& sm, const PostSettings& s, const PostFrameFx& fx, float time, const Texture2D& noise);
    // Final CRT (or copy) pass to the window.
    void present(ShaderManager& sm, const PostSettings& s, const PostFrameFx& fx, float time, const Texture2D& noise);
    int sceneWidth() const { return scene_.width(); }
    int sceneHeight() const { return scene_.height(); }
    int windowWidth() const { return winW_; }
    int windowHeight() const { return winH_; }

private:
    void pass(Shader* sh, const Framebuffer& src, const Framebuffer& dst);
    Framebuffer scene_, a_, b_, history_;
    const Framebuffer* cur_ = nullptr;
    GLuint emptyVao_ = 0;
    int winW_ = 0, winH_ = 0;
    float scale_ = 1.0f;
    bool pixelUpscale_ = true;
    unsigned frame_ = 0;
    bool historyValid_ = false;
};

}  // namespace da
