#pragma once

#include "gl_api.h"

#include <cstdint>
#include <string>

// Interaction between two species. Row = species that feels the force,
// column = neighbour. strength > 0 pulls, < 0 pushes.
struct Rule {
    float strength = 0.0f;
    float radius   = 160.0f;
};

struct SimParams {
    float forceScale   = 60.0f;
    float coreRadius   = 20.0f;
    float coreStrength = 1.6f;
    float damping      = 0.965f;  // per 1/60 s
    float maxSpeed     = 700.0f;  // world units / second
    float timeScale    = 1.0f;
    bool  wrap         = true;
    bool  countPairs   = true;
};

struct MouseForce {
    float x = 0.0f;
    float y = 0.0f;
    float mode = 0.0f;      // +1 attract, -1 repel, 0 off
    float strength = 0.0f;
    float radius = 300.0f;
};

// GPU-resident particle world. Particles are re-sorted into grid-cell order
// every step so the force pass reads a contiguous run per neighbouring cell
// instead of chasing a linked list; see DESIGN.md and src/shaders.h.
class Sim {
public:
    static constexpr uint32_t kMaxParticles = 1000000u;
    static constexpr int      kMaxCells     = 65536;
    static constexpr int      kMaxTypes     = 8;

    float worldW = 1920.0f;
    float worldH = 1080.0f;

    bool init(std::string& err);

    void seed(uint32_t count, int numTypes);
    void setCount(uint32_t count);
    void setNumTypes(int n);
    void setRules(const Rule* rules);   // numTypes^2, row-major
    // Resizes the simulation canvas; the grid depends on it, so it must be
    // rebuilt. Existing particles simply wrap or bounce into the new bounds.
    void setWorld(float w, float h);

    // Advances the world by `dt` seconds (one step per rendered frame).
    void frame(const SimParams& p, float dt, const MouseForce& mouse);

    void bindForRender();               // binds the current state at 8
    void pollPairTests();               // throttled counter readback

    uint32_t count() const { return count_; }
    int      numTypes() const { return numTypes_; }
    uint64_t pairTests() const { return pairTests_; }

private:
    void uploadRange(uint32_t first, uint32_t n);
    void stepOnce(const SimParams& p, float dt, float damp,
                  const MouseForce& mouse);
    void updateGrid();
    void clearCounters();

    static constexpr int kWork = 0;    // unsorted side, also rendered state
    static constexpr int kSorted = 1;  // cell-ordered side
    GLuint hdr_[2] = {0, 0};     // vec4 x,y,species,0
    GLuint vel_[2] = {0, 0};     // vec2 vx,vy
    GLuint counts_ = 0;          // uint[kMaxCells]  (cell histogram / cursor)
    GLuint starts_ = 0;          // uint[kMaxCells+1]
    GLuint rulesBuf_ = 0, dbg_ = 0;

    GLuint progHist_ = 0, progScan_ = 0, progScatter_ = 0, progForce_ = 0;

    uint32_t count_ = 0;
    int      numTypes_ = 0;
    bool     rulesDirty_ = false;
    Rule     rules_[kMaxTypes * kMaxTypes] = {};

    float maxRadius_ = 0.0f;
    float cellSize_ = 16.0f;
    int   gridX_ = 1, gridY_ = 1;
    int   cellRange_ = 2;
    uint32_t cells_ = 1;

    uint64_t pairTests_ = 0;
    int      framesSincePoll_ = 0;
};