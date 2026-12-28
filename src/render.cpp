#include "render.h"

#include "gl_util.h"
#include "shaders.h"

#include <algorithm>
#include <cmath>

void Viewport::clampCamera() {
    camX = std::max(0.0f, std::min(worldW, camX));
    camY = std::max(0.0f, std::min(worldH, camY));
}

void Viewport::fit(float drawableW, float drawableH, float ml) {
    marginL = std::min(ml, drawableW * 0.5f);
    winW = drawableW;
    winH = drawableH;
    const float availW = std::max(1.0f, drawableW - marginL);
    const float base = std::min(availW / worldW, drawableH / worldH);
    scale = base * std::max(zoom, 0.05f);
    // Put the camera's world point in the middle of the free area.
    offsetX = marginL + availW * 0.5f - camX * scale;
    offsetY = drawableH * 0.5f - camY * scale;
}

bool Viewport::screenToWorld(float sx, float sy, float& wx, float& wy) const {
    wx = (sx - offsetX) / scale;
    wy = (sy - offsetY) / scale;
    return wx >= 0.0f && wx < worldW && wy >= 0.0f && wy < worldH;
}

bool Viewport::worldToScreen(float wx, float wy, float& sx, float& sy) const {
    sx = wx * scale + offsetX;
    sy = wy * scale + offsetY;
    return true;
}

void Viewport::zoomAt(float sx, float sy, float factor) {
    const float wx = (sx - offsetX) / scale;
    const float wy = (sy - offsetY) / scale;
    zoom = std::max(0.10f, std::min(10.0f, zoom * factor));

    const float availW = std::max(1.0f, winW - marginL);
    const float base = std::min(availW / worldW, winH / worldH);
    const float newScale = base * zoom;
    const float cx = marginL + availW * 0.5f;
    const float cy = winH * 0.5f;
    camX = wx - (sx - cx) / newScale;
    camY = wy - (sy - cy) / newScale;
    clampCamera();
}

void Viewport::panScreen(float dx, float dy) {
    camX -= dx / scale;
    camY -= dy / scale;
    clampCamera();
}

void Viewport::contentRect(int& x, int& y, int& w, int& h) const {
    // World rectangle in screen space, clipped to the drawable and to the
    // area right of the control panel (GL origin is bottom-left).
    const int x0 = static_cast<int>(std::lround(offsetX));
    const int y0 = static_cast<int>(std::lround(offsetY));
    const int x1 = static_cast<int>(std::lround(offsetX + worldW * scale));
    const int y1 = static_cast<int>(std::lround(offsetY + worldH * scale));

    const int cx0 = std::max(x0, static_cast<int>(std::lround(marginL)));
    const int cy0 = std::max(y0, 0);
    const int cx1 = std::min(x1, static_cast<int>(std::lround(winW)));
    const int cy1 = std::min(y1, static_cast<int>(std::lround(winH)));

    w = std::max(0, cx1 - cx0);
    h = std::max(0, cy1 - cy0);
    x = std::max(0, cx0);
    y = std::max(0, static_cast<int>(std::lround(winH)) - cy1);
}

bool Renderer::init(std::string& err) {
    progFade_ = glMakeProgram(shaders::kTriVert, shaders::kFadeFrag, err);
    if (!progFade_) return false;
    progPresent_ = glMakeProgram(shaders::kTriVert, shaders::kPresentFrag, err);
    if (!progPresent_) return false;
    progPoints_ = glMakeProgram(shaders::kPointVert, shaders::kPointFrag, err);
    if (!progPoints_) return false;

    glGenVertexArrays(1, &vao_);
    glGenFramebuffers(1, &fbo_);
    glGenTextures(1, &tex_);
    resize(16, 16);
    return true;
}

void Renderer::resize(int w, int h) {
    if (w <= 0) w = 1;
    if (h <= 0) h = 1;
    if (w == w_ && h == h_) return;

    glBindTexture(GL_TEXTURE_2D, tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           tex_, 0);
    const GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    w_ = w;
    h_ = h;
    if (st == GL_FRAMEBUFFER_COMPLETE) clearTrails();
}

void Renderer::clearTrails() {
    if (!fbo_) return;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, w_, h_);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::present(float exposure) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w_, h_);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);

    glUseProgram(progPresent_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glU1i(progPresent_, "uTex", 0);
    glU1f(progPresent_, "uExposure", exposure);
    glU3f(progPresent_, "uBgTop", 0.030f, 0.036f, 0.060f);
    glU3f(progPresent_, "uBgBot", 0.010f, 0.012f, 0.024f);

    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

void Renderer::render(const Viewport& vp, const RenderParams& p,
                      const float* colors4, int numColors, uint32_t count) {
    // ---- 1. decay the trail buffer in place (no read/write feedback) ----
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, w_, h_);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    glUseProgram(progFade_);
    const float f = std::max(0.0f, std::min(p.fade, 1.0f));
    glU3f(progFade_, "uFade", f, f, f);
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // ---- 2. additive particles, clipped to the letterbox ----------------
    if (count > 0) {
        // Keep screen coverage constant as the population changes: a point
        // scale of `s` at 100k particles becomes s*sqrt(100k/n) elsewhere.
        // Constant screen coverage: pointScale is the size at 50k particles.
        // The zoom term magnifies the sprite with the camera, so moving closer
        // shows bigger, brighter dots instead of a thinner cloud.
        const float autoScale =
            std::sqrt(50000.0f / std::max(static_cast<float>(count), 1.0f));
        const float size = std::max(
            1.0f, p.pointScale * autoScale * std::max(vp.zoom, 0.25f));
        // Deposit (1 - fade) each frame so a stationary pixel settles at
        // `kEmission` regardless of how long the trails are; without this the
        // decay buffer would multiply long trails by 1/(1-fade).
        const float emission = (1.0f - f) * 3.0f;
        int cx, cy, cw, ch;
        vp.contentRect(cx, cy, cw, ch);
        glEnable(GL_SCISSOR_TEST);
        glScissor(cx, cy, cw, ch);
        glBlendFunc(GL_ONE, GL_ONE);

        glUseProgram(progPoints_);
        glU4fv(progPoints_, "uColors", 8, colors4);
        glU2f(progPoints_, "uWorld", vp.worldW, vp.worldH);
        glU2f(progPoints_, "uOffset", vp.offsetX, vp.offsetY);
        glU2f(progPoints_, "uWin", vp.winW, vp.winH);
        glU1f(progPoints_, "uScale", vp.scale);
        glU1f(progPoints_, "uPointScale", size);
        glU1f(progPoints_, "uEmission", emission);
        glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(count));
        glDisable(GL_SCISSOR_TEST);
    }

    (void)numColors;
    present(p.exposure);
}