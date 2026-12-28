#pragma once

#include "gl_api.h"

#include <string>

// Maps the logical simulation world onto the drawable, with a pan/zoom camera.
//
// The view is fitted into everything to the right of `marginL` (the control
// panel) and then offset so that the world point (camX, camY) sits in the
// middle of that area, scaled by `zoom`. At zoom 1 and the default camera the
// result is the familiar letterbox.
struct Viewport {
    float worldW = 1920.0f;
    float worldH = 1080.0f;
    float winW = 1.0f;
    float winH = 1.0f;
    float offsetX = 0.0f;   // screen px of world origin (may be negative)
    float offsetY = 0.0f;
    float scale = 1.0f;     // world units -> screen px
    float marginL = 0.0f;   // width reserved for the control panel

    // camera
    float camX = 960.0f;    // world point shown at the centre of the view
    float camY = 540.0f;
    float zoom = 1.0f;

    void fit(float drawableW, float drawableH, float ml);
    bool screenToWorld(float sx, float sy, float& wx, float& wy) const;
    bool worldToScreen(float wx, float wy, float& sx, float& sy) const;
    // Content rect in framebuffer coordinates (origin bottom-left).
    void contentRect(int& x, int& y, int& w, int& h) const;

    // Zoom by `factor` keeping the world point under (sx, sy) fixed.
    void zoomAt(float sx, float sy, float factor);
    // Drag by (dx, dy) screen pixels.
    void panScreen(float dx, float dy);
    void clampCamera();
};

struct RenderParams {
    float fade      = 0.94f;   // 0 = clean frame, 0.99 = long trails
    float exposure  = 1.0f;
    float pointScale = 3.0f;
};

class Renderer {
public:
    bool init(std::string& err);
    void resize(int w, int h);
    void render(const Viewport& vp, const RenderParams& p,
                const float* colors4, int numColors, uint32_t count);
    void clearTrails();

private:
    void present(float exposure);

    GLuint fbo_ = 0, tex_ = 0;
    GLuint progFade_ = 0, progPresent_ = 0, progPoints_ = 0;
    GLuint vao_ = 0;
    int    w_ = 0, h_ = 0;
};