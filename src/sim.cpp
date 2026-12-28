#include "sim.h"

#include "gl_util.h"
#include "shaders.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <random>
#include <vector>

namespace {

std::mt19937& rng() {
    static std::mt19937 gen{std::random_device{}()};
    return gen;
}

}  // namespace

bool Sim::init(std::string& err) {
    glGenBuffers(1, &hdr_[0]);
    glGenBuffers(1, &hdr_[1]);
    glGenBuffers(1, &vel_[0]);
    glGenBuffers(1, &vel_[1]);
    glGenBuffers(1, &counts_);
    glGenBuffers(1, &starts_);
    glGenBuffers(1, &rulesBuf_);
    glGenBuffers(1, &dbg_);

    const GLsizeiptr hdrBytes = GLsizeiptr(kMaxParticles) * 4 * sizeof(float);
    const GLsizeiptr velBytes = GLsizeiptr(kMaxParticles) * 2 * sizeof(float);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, hdr_[0]);
    glBufferData(GL_SHADER_STORAGE_BUFFER, hdrBytes, nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, hdr_[1]);
    glBufferData(GL_SHADER_STORAGE_BUFFER, hdrBytes, nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, vel_[0]);
    glBufferData(GL_SHADER_STORAGE_BUFFER, velBytes, nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, vel_[1]);
    glBufferData(GL_SHADER_STORAGE_BUFFER, velBytes, nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, counts_);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 GLsizeiptr(kMaxCells) * sizeof(uint32_t), nullptr,
                 GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, starts_);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 GLsizeiptr(kMaxCells + 1) * sizeof(uint32_t), nullptr,
                 GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, rulesBuf_);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 GLsizeiptr(kMaxTypes * kMaxTypes) * 4 * sizeof(float),
                 nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, dbg_);
    glBufferData(GL_SHADER_STORAGE_BUFFER, 4 * sizeof(uint32_t), nullptr,
                 GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    progHist_ = glMakeCompute(shaders::kHistComp, err);
    if (!progHist_) return false;
    progScan_ = glMakeCompute(shaders::kScanComp, err);
    if (!progScan_) return false;
    progScatter_ = glMakeCompute(shaders::kScatterComp, err);
    if (!progScatter_) return false;
    progForce_ = glMakeCompute(shaders::kForceComp, err);
    if (!progForce_) return false;

    updateGrid();
    return true;
}

void Sim::seed(uint32_t n, int numTypes) {
    n = std::min(n, kMaxParticles);
    numTypes = std::max(1, std::min(numTypes, kMaxTypes));
    numTypes_ = numTypes;
    count_ = 0;
    uploadRange(0, n);
    count_ = n;
}

void Sim::setCount(uint32_t n) {
    n = std::min(n, kMaxParticles);
    if (n > count_) uploadRange(count_, n - count_);
    count_ = n;
}

void Sim::setNumTypes(int n) {
    n = std::max(1, std::min(n, kMaxTypes));
    if (n == numTypes_) return;
    numTypes_ = n;

    // Rebuild the species field in place so both ping-pong halves agree.
    std::vector<uint32_t> ty(count_);
    std::uniform_int_distribution<int> d(0, numTypes_ - 1);
    for (auto& t : ty) t = static_cast<uint32_t>(d(rng()));
    if (count_ == 0) return;

    std::vector<float> hdr(size_t(count_) * 4);
    for (int b = 0; b < 2; ++b) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, hdr_[b]);
        glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                           GLsizeiptr(count_) * 4 * sizeof(float), hdr.data());
        for (uint32_t i = 0; i < count_; ++i) hdr[i * 4 + 2] = float(ty[i]);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                        GLsizeiptr(count_) * 4 * sizeof(float), hdr.data());
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    }
}

void Sim::setRules(const Rule* rules) {
    const int n = numTypes_ * numTypes_;
    std::copy(rules, rules + n, rules_);
    rulesDirty_ = true;
}

void Sim::uploadRange(uint32_t first, uint32_t n) {
    if (n == 0) return;

    std::vector<float> hdr(size_t(n) * 4);
    std::vector<float> vel(size_t(n) * 2);

    std::uniform_real_distribution<float> ux(0.0f, worldW), uy(0.0f, worldH);
    std::uniform_real_distribution<float> uv(-60.0f, 60.0f);
    std::uniform_int_distribution<int> ut(0, numTypes_ - 1);

    for (uint32_t i = 0; i < n; ++i) {
        hdr[i * 4 + 0] = ux(rng());
        hdr[i * 4 + 1] = uy(rng());
        hdr[i * 4 + 2] = float(ut(rng()));
        hdr[i * 4 + 3] = 0.0f;
        vel[i * 2 + 0] = uv(rng());
        vel[i * 2 + 1] = uv(rng());
    }

    const GLsizeiptr hOff = GLsizeiptr(first) * 4 * sizeof(float);
    const GLsizeiptr hLen = GLsizeiptr(n) * 4 * sizeof(float);
    const GLsizeiptr vOff = GLsizeiptr(first) * 2 * sizeof(float);
    const GLsizeiptr vLen = GLsizeiptr(n) * 2 * sizeof(float);
    for (int b = 0; b < 2; ++b) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, hdr_[b]);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, hOff, hLen, hdr.data());
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, vel_[b]);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, vOff, vLen, vel.data());
    }
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

void Sim::setWorld(float w, float h) {
    w = std::max(64.0f, std::min(8192.0f, w));
    h = std::max(64.0f, std::min(8192.0f, h));
    if (w == worldW && h == worldH) return;
    worldW = w;
    worldH = h;
    updateGrid();          // cell layout depends on the world size
}

void Sim::updateGrid() {
    float maxR = 0.0f;
    const int n = numTypes_ * numTypes_;
    for (int i = 0; i < n; ++i) maxR = std::max(maxR, rules_[i].radius);
    maxRadius_ = maxR;

    // PS_CELL_SCALE: 0.5 -> 5x5 cell scan, 1.0 -> 3x3 cell scan.
    const char* cs = std::getenv("PS_CELL_SCALE");
    const float factor = cs ? std::atof(cs) : 0.34f;
    cellSize_ = std::max(maxR * factor, 6.0f);
    gridX_ = std::max(1, static_cast<int>(std::ceil(worldW / cellSize_)));
    gridY_ = std::max(1, static_cast<int>(std::ceil(worldH / cellSize_)));

    if (gridX_ * gridY_ > kMaxCells) {
        cellSize_ = std::max(cellSize_,
                             std::sqrt(worldW * worldH / float(kMaxCells)) * 1.05f);
        gridX_ = std::max(1, static_cast<int>(std::ceil(worldW / cellSize_)));
        gridY_ = std::max(1, static_cast<int>(std::ceil(worldH / cellSize_)));
    }
    cellRange_ = std::max(1, static_cast<int>(std::ceil(maxR / cellSize_)));
    cells_ = uint32_t(gridX_) * uint32_t(gridY_);
}

void Sim::clearCounters() {
    const uint32_t zero = 0;
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, dbg_);
    glClearBufferData(GL_SHADER_STORAGE_BUFFER, GL_R32UI, GL_RED_INTEGER,
                      GL_UNSIGNED_INT, &zero);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

void Sim::frame(const SimParams& p, float dt, const MouseForce& mouse) {
    if (rulesDirty_) {
        const int n = numTypes_ * numTypes_;
        std::vector<float> data(size_t(n) * 4);
        for (int i = 0; i < n; ++i) {
            const float R = rules_[i].radius;
            data[i * 4 + 0] = rules_[i].strength;
            data[i * 4 + 1] = R > 0.0f ? 1.0f / R : 0.0f;  // 1/R
            data[i * 4 + 2] = R * R;                        // R*R
            data[i * 4 + 3] = R;                            // raw radius
        }
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, rulesBuf_);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                        GLsizeiptr(n) * 4 * sizeof(float), data.data());
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        rulesDirty_ = false;
        updateGrid();
    }

    if (p.countPairs) clearCounters();
    if (count_ == 0 || p.timeScale <= 0.0f) return;

    const float total = std::min(std::max(dt, 0.0f), 1.0f / 30.0f) * p.timeScale;
    if (total <= 0.0f) return;

    // Exactly one step per rendered frame: the cost of a frame is then
    // independent of the frame rate, so a slow machine can never make itself
    // slower by asking for more sub-steps.
    const float damp = std::pow(p.damping, total * 60.0f);
    stepOnce(p, total, damp, mouse);
}

void Sim::stepOnce(const SimParams& p, float dt, float damp,
                   const MouseForce& mouse) {
    const uint32_t groups = (count_ + 255u) / 256u;

    // 1. Reset the histogram.
    const uint32_t zero = 0;
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, counts_);
    glClearBufferData(GL_SHADER_STORAGE_BUFFER, GL_R32UI, GL_RED_INTEGER,
                      GL_UNSIGNED_INT, &zero);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, hdr_[kWork]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, counts_);

    // 2. Count particles per cell.
    glUseProgram(progHist_);
    glU1ui(progHist_, "uCount", count_);
    glU2i(progHist_, "uGrid", gridX_, gridY_);
    glU1f(progHist_, "uCell", cellSize_);
    glU1i(progHist_, "uWrap", p.wrap ? 1 : 0);
    glDispatchCompute(groups, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

    // 3. Exclusive prefix sum over cells -> starts[]; counts[] becomes the
    //    scatter cursor pre-seeded with the same offsets.
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, counts_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, starts_);
    glUseProgram(progScan_);
    glU1ui(progScan_, "uCells", cells_);
    glDispatchCompute(1, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

    // 4. Gather particles into cell order.
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, hdr_[kWork]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, hdr_[kSorted]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, vel_[kWork]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, vel_[kSorted]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, counts_);
    glUseProgram(progScatter_);
    glU1ui(progScatter_, "uCount", count_);
    glU2i(progScatter_, "uGrid", gridX_, gridY_);
    glU1f(progScatter_, "uCell", cellSize_);
    glU1i(progScatter_, "uWrap", p.wrap ? 1 : 0);
    glDispatchCompute(groups, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

    // 5. Pairwise forces + integration over the sorted buffers.
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, hdr_[kWork]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, hdr_[kSorted]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, vel_[kWork]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, vel_[kSorted]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, starts_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 6, rulesBuf_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 7, dbg_);

    glUseProgram(progForce_);
    glU1ui(progForce_, "uCount", count_);
    glU2i(progForce_, "uGrid", gridX_, gridY_);
    glU1f(progForce_, "uCell", cellSize_);
    glU2f(progForce_, "uWorld", worldW, worldH);
    glU1i(progForce_, "uWrap", p.wrap ? 1 : 0);
    glU1i(progForce_, "uNumTypes", numTypes_);
    glU1f(progForce_, "uForceScale", p.forceScale);
    glU1f(progForce_, "uCoreR", p.coreRadius);
    glU1f(progForce_, "uCoreInvR",
          p.coreRadius > 0.0f ? 1.0f / p.coreRadius : 0.0f);
    glU1f(progForce_, "uCoreS", p.coreStrength);
    glU1f(progForce_, "uDt", dt);
    glU1f(progForce_, "uDamp", damp);
    glU1f(progForce_, "uMaxSpeed", p.maxSpeed);
    glU2f(progForce_, "uMousePos", mouse.x, mouse.y);
    glU1f(progForce_, "uMouseMode", mouse.mode);
    glU1f(progForce_, "uMouseStr", mouse.strength);
    glU1f(progForce_, "uMouseRad", mouse.radius);
    glU1i(progForce_, "uRange", cellRange_);
    glU1i(progForce_, "uDebug", p.countPairs ? 1 : 0);
    glDispatchCompute(groups, 1, 1);

    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT |
                    GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);
}

void Sim::bindForRender() {
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 8, hdr_[kWork]);
}

void Sim::pollPairTests() {
    if (++framesSincePoll_ < 30) return;
    framesSincePoll_ = 0;

    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, dbg_);
    uint32_t v = 0;
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, sizeof(uint32_t), &v);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    pairTests_ = v;
}