#pragma once

#include "sim.h"

#include <SDL2/SDL.h>

#include <cstdint>
#include <string>

namespace ui {

constexpr int kMaxTypes = 8;

// Everything the operator can edit, plus one-shot action flags the main loop
// consumes after each frame.
struct State {
    // population
    uint32_t count    = 150000;
    int      numTypes = 5;

    // rule matrix, row = species feeling the force, column = neighbour
    Rule rules[kMaxTypes * kMaxTypes] = {};
    int  selA = 0;
    int  selB = 0;

    // simulation canvas (logical world size) and what happens at its edge
    float worldW = 1920.0f;
    float worldH = 1080.0f;

    // physics (feeds Sim::frame directly)
    SimParams sim;

    // mouse brush: radius in world units, plus the circle we draw over the view
    float brushRadius = 320.0f;
    float brushPt     = 0.0f;     // radius converted to ImGui points
    bool  brushShow   = false;

    // visuals
    float trailFade  = 0.88f;   // 0 = clean frame, 0.99 = long trails
    float exposure   = 1.0f;
    float pointScale = 3.0f;

    // controls
    bool paused     = false;
    bool showPanel  = true;
    bool showStats  = true;

    // one-shot actions, consumed by the main loop
    bool doRespawn   = false;   // rebuild the population from count/numTypes
    bool doRandomize = false;   // randomise every rule
    bool doPreset    = false;   // apply presetIndex to the rule matrix
    int  presetIndex = 0;
    bool rulesDirty  = true;    // rules changed -> re-upload to the GPU
    bool recenter    = false;   // reset the camera
    bool quit        = false;

    // live readouts, filled by the main loop before draw()
    float    fps       = 0.0f;
    float    frameMs   = 0.0f;
    uint64_t pairTests = 0;
};

bool init(SDL_Window* window, void* glContext, std::string& err);
void shutdown();

// dt is the frame time in seconds; winW/winH are drawable pixels.
void beginFrame(int winW, int winH, float dt);
void draw(State& s);
void render();
void processEvent(const SDL_Event& e);

// Width reserved for the control panel (0 when it is hidden).
float panelWidth(bool visible);

bool wantMouse();
bool wantKeyboard();

// 8 RGBA colours, one per species, ready for the point shader.
const float* palette();
int           paletteCount();

// Rule-matrix presets (also used before the UI exists).
int         presetCount();
const char* presetName(int i);
void        randomizeRules(Rule* rules, int numTypes);
void        seedRules(unsigned seed);
void        applyPresetRules(Rule* rules, int numTypes, int preset);
// Re-stride the matrix when the species count changes: the overlapping block
// keeps its values, every newly exposed row/column gets a random rule.
void        resizeRules(Rule* rules, int oldN, int newN);

}  // namespace ui