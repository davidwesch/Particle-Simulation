#include <SDL2/SDL.h>

#include "gl_api.h"
#include "render.h"
#include "sim.h"
#include "ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace {

int envInt(const char* name, int def) {
    const char* v = std::getenv(name);
    return v ? std::atoi(v) : def;
}

const char* envStr(const char* name, const char* def) {
    const char* v = std::getenv(name);
    return v ? v : def;
}

constexpr float kMouseStrength = 140.0f;
constexpr int   kWinW = 1600;
constexpr int   kWinH = 900;

}  // namespace

int main(int /*argc*/, char** /*argv*/) {
    const int   maxFrames = envInt("PS_FRAMES", 0);
    const char* snapshot  = envStr("PS_SNAPSHOT", nullptr);
    const int   snapAt    = envInt("PS_SNAPSHOT_FRAME", 60);
    const bool  bench     = envStr("PS_BENCH", nullptr) != nullptr;
    // PS_DUMP_FRAME=n dumps at frame n; unset dumps on the final frame.
    const int   dumpAt    = envInt("PS_DUMP_FRAME", -1);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS,
                        SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);

    SDL_Window* window = SDL_CreateWindow(
        "Particle Simulation", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        kWinW, kWinH, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                      SDL_WINDOW_ALLOW_HIGHDPI);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GLContext glctx = SDL_GL_CreateContext(window);
    if (!glctx) {
        std::fprintf(stderr, "SDL_GL_CreateContext: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetSwapInterval(bench ? 0 : 1);

    // Some window managers clamp a resizable window to their own geometry on
    // map; re-assert the requested size once the context exists so it sticks.
    SDL_SetWindowSize(window, kWinW, kWinH);

    std::string err;
    if (!glApiLoad(err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    if (!ui::init(window, glctx, err)) {
        std::fprintf(stderr, "UI init failed: %s\n", err.c_str());
        return 1;
    }

    Sim sim;
    if (!sim.init(err)) {
        std::fprintf(stderr, "Sim init failed: %s\n", err.c_str());
        return 1;
    }
    Renderer renderer;
    if (!renderer.init(err)) {
        std::fprintf(stderr, "Renderer init failed: %s\n", err.c_str());
        return 1;
    }

    // --- initial state: random rules, as specified -------------------------
    ui::State s;
    if (const char* sd = std::getenv("PS_SEED"))
        ui::seedRules(static_cast<unsigned>(std::atoi(sd)));
    ui::randomizeRules(s.rules, s.numTypes);
    // PS_COUNT / PS_TYPES let the benchmark harness set the load explicitly.
    if (const char* c = std::getenv("PS_COUNT"))
        s.count = static_cast<uint32_t>(std::atoi(c));
    if (const char* t2 = std::getenv("PS_TYPES"))
        s.numTypes = std::max(2, std::min(ui::kMaxTypes, std::atoi(t2)));
    if (const char* ts = std::getenv("PS_SCALE"))
        s.sim.timeScale = static_cast<float>(std::atof(ts));
    sim.seed(s.count, s.numTypes);
    sim.setRules(s.rules);
    s.rulesDirty = false;

    int drawW = 0, drawH = 0;
    SDL_GL_GetDrawableSize(window, &drawW, &drawH);
    renderer.resize(drawW, drawH);
    Viewport vp;
    vp.fit(static_cast<float>(drawW), static_cast<float>(drawH), ui::panelWidth(s.showPanel));

    const uint64_t freq = SDL_GetPerformanceFrequency();
    uint64_t last = SDL_GetPerformanceCounter();
    double avgMs = 0.0;
    double minMs = 1e9;
    double maxMs = 0.0;
    double totalPairTests = 0.0;
    float msEma = 16.7f;
    bool running = true;
    int frame = 0;
    bool panning = false;         // middle-button camera drag
    int  panX = 0, panY = 0;
    bool sizeFix = true;          // drop once the user takes over
    std::vector<unsigned char> pixels;

    while (running) {
        // ---- events ------------------------------------------------------
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ui::processEvent(ev);
            if (ev.type == SDL_QUIT) running = false;
            if (ev.type == SDL_WINDOWEVENT &&
                (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                 ev.window.event == SDL_WINDOWEVENT_RESIZED)) {
                SDL_GL_GetDrawableSize(window, &drawW, &drawH);
                renderer.resize(drawW, drawH);
                vp.fit(static_cast<float>(drawW), static_cast<float>(drawH),
                       ui::panelWidth(s.showPanel));
            }
            if (ev.type == SDL_KEYDOWN && !ev.key.repeat && !ui::wantKeyboard()) {
                const SDL_Keycode k = ev.key.keysym.sym;
                if (k == SDLK_ESCAPE) running = false;
                else if (k == SDLK_SPACE) s.paused = !s.paused;
                else if (k == SDLK_r) s.doRandomize = true;
                else if (k == SDLK_n) s.doRespawn = true;
                else if (k == SDLK_h) s.showPanel = !s.showPanel;
                else if (k == SDLK_t) {
                    s.trailFade = s.trailFade > 0.0f ? 0.0f : 0.88f;
                } else if (k == SDLK_f) {
                    const Uint32 fl = SDL_GetWindowFlags(window);
                    const Uint32 want = (fl & SDL_WINDOW_FULLSCREEN_DESKTOP)
                                            ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP;
                    SDL_SetWindowFullscreen(window, want);
                    sizeFix = false;
                } else if (k >= SDLK_1 && k <= SDLK_5) {
                    s.presetIndex = static_cast<int>(k - SDLK_1);
                    s.doPreset = true;
                }
            }
            if (ev.type == SDL_MOUSEWHEEL && !ui::wantMouse() &&
                ev.wheel.y != 0) {
                // Zoom about the pointer so the spot under the cursor stays
                // put. Screen coordinates come from the pointer, drawable
                // pixels from the GL surface; convert the same way as below.
                int ww = 0, wh = 0;
                SDL_GetWindowSize(window, &ww, &wh);
                int mwx = 0, mwy = 0;
                SDL_GetMouseState(&mwx, &mwy);
                const float px = ww > 0 ? mwx * (drawW / static_cast<float>(ww)) : 0.0f;
                const float py = wh > 0 ? mwy * (drawH / static_cast<float>(wh)) : 0.0f;
                vp.zoomAt(px, py, std::pow(1.12f, static_cast<float>(ev.wheel.y)));
            }
        }

        // The compositor may clamp the window while it is being mapped; keep
        // re-asserting the requested size for the first few frames so the
        // window settles where it was asked to be. Later frames are left
        // alone so a manual resize is never fought.
        if (sizeFix && frame < 60) {
            // Ask the server, not SDL's cache: SDL_SetWindowSize updates the
            // cached size immediately, which would otherwise make us believe
            // the size had been accepted before the compositor replies.
            int dw = 0, dh = 0;
            SDL_GL_GetDrawableSize(window, &dw, &dh);
            if (dw != kWinW || dh != kWinH) SDL_SetWindowSize(window, kWinW, kWinH);
        }

        // ---- timing -------------------------------------------------------
        const uint64_t nowCnt = SDL_GetPerformanceCounter();
        float dt = static_cast<float>(nowCnt - last) / static_cast<float>(freq);
        last = nowCnt;
        if (!(dt > 0.0f) || dt > 0.25f) dt = 1.0f / 60.0f;

        // ---- live readouts for the HUD -----------------------------------
        // One EMA, then derive fps from it: tracking 1/dt and dt separately
        // makes the two readouts disagree whenever frame times vary.
        msEma    = msEma * 0.90f + dt * 1000.0f * 0.10f;
        s.frameMs = msEma;
        s.fps     = msEma > 0.0f ? 1000.0f / msEma : 0.0f;
        s.pairTests = sim.pairTests();

        // ---- apply one-shot actions queued by the UI ----------------------
        if (s.doRespawn) {
            sim.seed(s.count, s.numTypes);
            s.doRespawn = false;
            s.rulesDirty = true;
        }
        if (s.doRandomize) {
            ui::randomizeRules(s.rules, s.numTypes);
            s.doRandomize = false;
            s.rulesDirty = true;
        }
        if (s.doPreset) {
            ui::applyPresetRules(s.rules, s.numTypes, s.presetIndex);
            s.doPreset = false;
            s.rulesDirty = true;
        }
        if (s.numTypes != sim.numTypes()) {
            sim.setNumTypes(s.numTypes);
            s.rulesDirty = true;
        }
        if (s.count != sim.count()) sim.setCount(s.count);
        if (s.rulesDirty) {
            sim.setRules(s.rules);
            s.rulesDirty = false;
        }

        // ---- canvas size, camera, view transform --------------------------
        if (s.worldW != sim.worldW || s.worldH != sim.worldH) {
            sim.setWorld(s.worldW, s.worldH);
            s.worldW = sim.worldW;   // adopt the clamped value
            s.worldH = sim.worldH;
            renderer.clearTrails();  // trails belong to the old layout
        }
        if (s.recenter) {
            vp.camX = sim.worldW * 0.5f;
            vp.camY = sim.worldH * 0.5f;
            vp.zoom = 1.0f;
            s.recenter = false;
        }

        // Middle-button drag pans the camera.
        {
            int pmx = 0, pmy = 0;
            const Uint32 pbtn = SDL_GetMouseState(&pmx, &pmy);
            int pww = 0, pwh = 0;
            SDL_GetWindowSize(window, &pww, &pwh);
            if ((pbtn & SDL_BUTTON_MIDDLE) && !ui::wantMouse()) {
                if (panning && (pmx != panX || pmy != panY)) {
                    const float kx = drawW / static_cast<float>(std::max(1, pww));
                    const float ky = drawH / static_cast<float>(std::max(1, pwh));
                    vp.panScreen((pmx - panX) * kx, (pmy - panY) * ky);
                }
                panX = pmx;
                panY = pmy;
                panning = true;
            } else {
                panning = false;
            }
        }

        vp.worldW = sim.worldW;
        vp.worldH = sim.worldH;
        // The panel can be toggled at any time, so recompute the view.
        vp.fit(static_cast<float>(drawW), static_cast<float>(drawH),
               ui::panelWidth(s.showPanel));

        // ---- mouse force --------------------------------------------------
        int mx = 0, my = 0;
        const Uint32 buttons = SDL_GetMouseState(&mx, &my);
        int winW = 0, winH = 0;
        SDL_GetWindowSize(window, &winW, &winH);
        const float sx = winW > 0 ? mx * (drawW / static_cast<float>(winW)) : 0.0f;
        const float sy = winH > 0 ? my * (drawH / static_cast<float>(winH)) : 0.0f;

        MouseForce mouse;
        float wx = 0.0f, wy = 0.0f;
        const bool overView = vp.screenToWorld(sx, sy, wx, wy);

        // Brush outline: world radius -> screen px -> ImGui points.
        const float pxPerPt =
            drawW > 0 ? winW / static_cast<float>(drawW) : 1.0f;
        s.brushPt = s.brushRadius * vp.scale * pxPerPt;
        s.brushShow = overView && !ui::wantMouse();

        if (overView && !ui::wantMouse()) {
            mouse.x = wx;
            mouse.y = wy;
            mouse.radius = s.brushRadius;
            if (buttons & SDL_BUTTON_LMASK) {
                mouse.mode = 1.0f;
                mouse.strength = kMouseStrength;
            } else if (buttons & SDL_BUTTON_RMASK) {
                mouse.mode = -1.0f;
                mouse.strength = kMouseStrength;
            }
        }

        // ---- step ---------------------------------------------------------
        if (!s.paused) sim.frame(s.sim, dt, mouse);
        sim.pollPairTests();

        // ---- render -------------------------------------------------------
        sim.bindForRender();
        RenderParams rp;
        rp.fade = s.trailFade;
        rp.exposure = s.exposure;
        rp.pointScale = s.pointScale;
        renderer.render(vp, rp, ui::palette(), ui::paletteCount(), sim.count());

        // ---- PS_DUMP_FRAME: print the whole editable state ----------------
        if (dumpAt >= 0 && frame == dumpAt) {
            std::printf("DUMP frame=%d count=%u types=%d world=%.0fx%.0f wrap=%d\n",
                        frame, s.count, s.numTypes, sim.worldW, sim.worldH,
                        s.sim.wrap ? 1 : 0);
            std::printf("DUMP brush=%.0f cam=(%.1f,%.1f) zoom=%.3f scale=%.4f\n",
                        s.brushRadius, vp.camX, vp.camY, vp.zoom, vp.scale);
            std::printf("DUMP paused=%d panel=%d trails=%.3f sel=%d,%d\n",
                        s.paused ? 1 : 0, s.showPanel ? 1 : 0, s.trailFade,
                        s.selA, s.selB);
            for (int a = 0; a < s.numTypes; ++a) {
                std::printf("DUMP rules[%d]:", a);
                for (int b = 0; b < s.numTypes; ++b) {
                    const Rule& r = s.rules[a * s.numTypes + b];
                    std::printf(" (%.2f,%.0f)", r.strength, r.radius);
                }
                std::printf("\n");
            }
            std::fflush(stdout);
        }

        // ---- HUD ----------------------------------------------------------
        ui::beginFrame(drawW, drawH, dt);
        ui::draw(s);
        ui::render();

        // ---- snapshot -----------------------------------------------------
        if (snapshot && frame == snapAt) {
            pixels.resize(static_cast<size_t>(drawW) * drawH * 4);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, drawW, drawH, GL_RGBA, GL_UNSIGNED_BYTE,
                         pixels.data());
            stbi_flip_vertically_on_write(1);
            if (stbi_write_png(snapshot, drawW, drawH, 4, pixels.data(),
                               drawW * 4)) {
                std::printf("wrote %s (%dx%d)\n", snapshot, drawW, drawH);
            } else {
                std::fprintf(stderr, "failed to write %s\n", snapshot);
            }
        }

        // In bench mode there is no vsync, so drain the GPU before
        // timing or the numbers only measure command submission.
        if (bench) glFinish();

        SDL_GL_SwapWindow(window);

        // ---- statistics ---------------------------------------------------
        const double ms = dt * 1000.0;
        avgMs = avgMs * 0.98 + ms * 0.02;
        minMs = std::min(minMs, ms);
        maxMs = std::max(maxMs, ms);
        totalPairTests += static_cast<double>(sim.pairTests());

        ++frame;
        if (maxFrames > 0 && frame >= maxFrames) running = false;
    }

    if (frame > 0) {
        std::printf("frames=%d  avg=%.2f ms (%.1f fps)  min=%.2f  max=%.2f\n",
                    frame, avgMs, 1000.0 / avgMs, minMs, maxMs);
        std::printf("avg pair tests/frame=%.2fM\n",
                    totalPairTests / (1e6 * frame));
    }

    ui::shutdown();
    SDL_GL_DeleteContext(glctx);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}