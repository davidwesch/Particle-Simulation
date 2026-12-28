#include "ui.h"

#include <backends/imgui_impl_opengl3.h>
#include <backends/imgui_impl_sdl2.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <random>
#include <vector>

namespace {

const char* kSpecies[ui::kMaxTypes] = {"A", "B", "C", "D", "E", "F", "G", "H"};

// Static palette used for the point sprites and the legend swatches.
// Alpha doubles as the brightness/size multiplier for the point shader.
const float kPalette[ui::kMaxTypes][4] = {
    {0.36f, 0.78f, 1.00f, 1.0f},   // cyan
    {1.00f, 0.42f, 0.52f, 1.0f},   // pink
    {1.00f, 0.84f, 0.32f, 1.0f},   // amber
    {0.52f, 1.00f, 0.64f, 1.0f},   // green
    {0.80f, 0.58f, 1.00f, 1.0f},   // violet
    {1.00f, 0.62f, 0.34f, 1.0f},   // orange
    {0.40f, 0.96f, 0.94f, 1.0f},   // teal
    {0.96f, 0.96f, 1.00f, 1.0f},   // white
};

constexpr float kPanelW = 380.0f;

std::mt19937& rng() {
    static std::mt19937 gen{std::random_device{}()};
    return gen;
}

float frand(float a, float b) {
    std::uniform_real_distribution<float> d(a, b);
    return d(rng());
}

ImVec4 ruleCellColor(float strength) {
    const float t = std::min(std::fabs(strength), 1.0f);
    const ImVec4 neutral(0.13f, 0.14f, 0.17f, 1.0f);
    const ImVec4 pull(0.17f, 0.72f, 0.42f, 1.0f);
    const ImVec4 push(0.88f, 0.27f, 0.30f, 1.0f);
    const ImVec4 target = strength >= 0.0f ? pull : push;
    return ImVec4(neutral.x + (target.x - neutral.x) * t,
                  neutral.y + (target.y - neutral.y) * t,
                  neutral.z + (target.z - neutral.z) * t, 1.0f);
}

void applyStyle() {
    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 6.0f;
    st.FrameRounding = 4.0f;
    st.GrabRounding = 4.0f;
    st.ScrollbarRounding = 6.0f;
    st.WindowPadding = ImVec2(12.0f, 12.0f);
    st.FramePadding = ImVec2(9.0f, 5.0f);
    st.ItemSpacing = ImVec2(9.0f, 7.0f);
    st.ItemInnerSpacing = ImVec2(7.0f, 5.0f);
    st.ScrollbarSize = 14.0f;
    st.WindowBorderSize = 1.0f;
    st.FrameBorderSize = 0.0f;
    st.WindowMenuButtonPosition = ImGuiDir_None;

    ImVec4* c = st.Colors;
    c[ImGuiCol_Text] = ImVec4(0.93f, 0.95f, 0.98f, 1.0f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.55f, 0.60f, 0.68f, 1.0f);
    c[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.065f, 0.085f, 0.96f);
    c[ImGuiCol_ChildBg] = ImVec4(0.075f, 0.085f, 0.110f, 1.0f);
    c[ImGuiCol_PopupBg] = ImVec4(0.070f, 0.080f, 0.100f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(0.18f, 0.21f, 0.27f, 0.80f);
    c[ImGuiCol_FrameBg] = ImVec4(0.11f, 0.13f, 0.17f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.15f, 0.18f, 0.24f, 1.0f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.18f, 0.22f, 0.30f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.16f, 0.20f, 0.28f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.21f, 0.27f, 0.38f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.16f, 0.36f, 0.62f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.17f, 0.22f, 0.32f, 1.0f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.21f, 0.28f, 0.42f, 1.0f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.16f, 0.37f, 0.63f, 1.0f);
    c[ImGuiCol_CheckMark] = ImVec4(0.35f, 0.68f, 1.00f, 1.0f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.32f, 0.62f, 1.00f, 1.0f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.50f, 0.75f, 1.00f, 1.0f);
    c[ImGuiCol_Separator] = ImVec4(0.20f, 0.24f, 0.31f, 1.0f);
    c[ImGuiCol_SeparatorHovered] = ImVec4(0.30f, 0.40f, 0.55f, 1.0f);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.02f, 0.02f, 0.03f, 0.55f);
}

void drawMatrix(ui::State& s) {
    const int n = s.numTypes;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float labelW = 22.0f;
    const float gap = 3.0f;
    const float cell = std::max(16.0f, std::min(44.0f,
                               (avail - labelW - (n - 1) * gap) / float(n)));
    const float rowH = cell + gap;
    const float headerH = ImGui::GetTextLineHeight() + 7.0f;

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 labelCol = IM_COL32(150, 165, 190, 255);

    for (int c = 0; c < n; ++c)
        dl->AddText(ImVec2(origin.x + labelW + c * rowH, origin.y + 2.0f),
                    labelCol, kSpecies[c]);

    for (int r = 0; r < n; ++r) {
        const float y = origin.y + headerH + r * rowH;
        dl->AddText(ImVec2(origin.x, y + cell * 0.30f), labelCol, kSpecies[r]);

        for (int c = 0; c < n; ++c) {
            const Rule& rule = s.rules[r * n + c];
            const ImVec2 p(origin.x + labelW + c * rowH, y);
            const ImVec4 col = ruleCellColor(rule.strength);

            ImGui::SetCursorScreenPos(p);
            ImGui::PushID(r * 16 + c);
            ImGui::PushStyleColor(ImGuiCol_Button, col);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                                  ImVec4(std::min(col.x + 0.18f, 1.0f),
                                         std::min(col.y + 0.18f, 1.0f),
                                         std::min(col.z + 0.18f, 1.0f), 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                                  ImVec4(col.x * 0.7f, col.y * 0.7f, col.z * 0.7f, 1.0f));
            if (ImGui::Button("##cell", ImVec2(cell, cell))) {
                s.selA = r;
                s.selB = c;
            }
            ImGui::PopStyleColor(3);

            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s -> %s\nstrength %+.2f\nradius %.0f",
                                  kSpecies[r], kSpecies[c], rule.strength,
                                  rule.radius);
            }
            if (r == s.selA && c == s.selB) {
                dl->AddRect(ImVec2(p.x - 2.0f, p.y - 2.0f),
                            ImVec2(p.x + cell + 2.0f, p.y + cell + 2.0f),
                            IM_COL32(255, 255, 255, 235), 4.0f, 0, 2.0f);
            }
            ImGui::PopID();
        }
    }

    ImGui::SetCursorScreenPos(
        ImVec2(origin.x, origin.y + headerH + n * rowH - gap + 4.0f));
}

void drawPopulation(ui::State& s) {
    // A slider is stateless: the value passed in each frame is what it shows.
    // Re-seeding it from s.count while the user drags snaps it straight back,
    // so the edit value lives here and is only committed on release.
    static int  editCount = -1;
    static bool dragging  = false;
    if (!dragging) editCount = static_cast<int>(s.count);

    ImGui::TextDisabled("Particles");
    ImGui::SetNextItemWidth(-1.0f);
    int n = editCount;
    ImGui::SliderInt("##count", &n, 1000, 1000000, "%d",
                     ImGuiSliderFlags_Logarithmic);
    editCount = n;
    const bool active = ImGui::IsItemActive();
    if (dragging && !active && editCount != static_cast<int>(s.count)) {
        s.count = static_cast<uint32_t>(editCount);
        s.doRespawn = true;
    }
    dragging = active;

    if (active) ImGui::TextDisabled("%d particles (release to apply)", editCount);
    else        ImGui::TextDisabled("%u particles", s.count);

    const float bw = (ImGui::GetContentRegionAvail().x - 7.0f) / 2.0f;
    if (ImGui::Button("Respawn", ImVec2(bw, 0.0f))) s.doRespawn = true;
    ImGui::SameLine();
    if (ImGui::Button("Double", ImVec2(bw, 0.0f))) {
        s.count = std::min(Sim::kMaxParticles, s.count * 2u);
        s.doRespawn = true;
    }

    // Species: same commit-on-release pattern, plus a rule-matrix re-stride
    // so newly added species come with random rules instead of blanks.
    static int  editTypes = -1;
    static bool draggingT = false;
    if (!draggingT) editTypes = s.numTypes;

    ImGui::TextDisabled("Species");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    int types = editTypes;
    ImGui::SliderInt("##types", &types, 2, ui::kMaxTypes, "%d");
    editTypes = types;
    const bool activeT = ImGui::IsItemActive();
    if (draggingT && !activeT && editTypes != s.numTypes) {
        ui::resizeRules(s.rules, s.numTypes, editTypes);
        s.numTypes = editTypes;
        s.selA = std::min(s.selA, editTypes - 1);
        s.selB = std::min(s.selB, editTypes - 1);
        s.doRespawn = true;
        s.rulesDirty = true;
    }
    draggingT = activeT;
}

void drawRules(ui::State& s) {
    const int n = s.numTypes;
    drawMatrix(s);

    ImGui::Spacing();
    ImGui::Text("%s  ->  %s", kSpecies[s.selA], kSpecies[s.selB]);
    Rule& sel = s.rules[s.selA * n + s.selB];

    ImGui::TextDisabled("Strength");
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::SliderFloat("##str", &sel.strength, -1.0f, 1.0f, "%.2f"))
        s.rulesDirty = true;
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
        sel.strength = 0.0f;
        s.rulesDirty = true;
    }

    ImGui::TextDisabled("Radius");
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::SliderFloat("##rad", &sel.radius, 10.0f, 600.0f, "%.0f"))
        s.rulesDirty = true;

    const float bw = (ImGui::GetContentRegionAvail().x - 7.0f) / 2.0f;
    if (ImGui::Button("Symmetrize", ImVec2(bw, 0.0f))) {
        for (int a = 0; a < n; ++a)
            for (int b = a + 1; b < n; ++b) s.rules[b * n + a] = s.rules[a * n + b];
        s.rulesDirty = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Randomize", ImVec2(bw, 0.0f))) s.doRandomize = true;

    ImGui::Spacing();
    ImGui::TextDisabled("Preset");
    ImGui::SameLine();
    static int preview = 0;
    preview = std::min(preview, ui::presetCount() - 1);
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##preset", ui::presetName(preview))) {
        for (int i = 0; i < ui::presetCount(); ++i) {
            const bool hit = (i == preview);
            if (ImGui::Selectable(ui::presetName(i), hit)) preview = i;
            if (hit) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Apply preset", ImVec2(-1.0f, 0.0f))) {
        s.presetIndex = preview;
        s.doPreset = true;
    }
}

void drawPhysics(ui::State& s) {
    auto row = [](const char* label, float& v, float a, float b,
                  const char* fmt) {
        ImGui::TextDisabled("%s", label);
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::SliderFloat(label, &v, a, b, fmt);
    };
    row("Force scale", s.sim.forceScale, 0.0f, 300.0f, "%.1f");
    row("Core radius", s.sim.coreRadius, 1.0f, 80.0f, "%.1f");
    row("Core repulsion", s.sim.coreStrength, 0.0f, 8.0f, "%.2f");
    row("Damping", s.sim.damping, 0.85f, 1.0f, "%.3f");
    row("Speed limit", s.sim.maxSpeed, 50.0f, 3000.0f, "%.0f");
    row("Time scale", s.sim.timeScale, 0.05f, 3.0f, "%.2fx");

    ImGui::Checkbox("Wrap edges", &s.sim.wrap);
    ImGui::SameLine();
    ImGui::Checkbox("Count pairs", &s.sim.countPairs);
}

void drawVisuals(ui::State& s) {
    ImGui::TextDisabled("Trail length");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SliderFloat("##trail", &s.trailFade, 0.0f, 0.995f, "%.3f");
    ImGui::TextDisabled("Exposure");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SliderFloat("##exp", &s.exposure, 0.10f, 4.0f, "%.2f");
    ImGui::TextDisabled("Point size");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SliderFloat("##pt", &s.pointScale, 0.5f, 12.0f, "%.1f px");
    ImGui::Checkbox("Stats overlay", &s.showStats);
}

void drawCanvas(ui::State& s) {
    ImGui::TextDisabled("Width");
    ImGui::SetNextItemWidth(-1.0f);
    float w = s.worldW;
    if (ImGui::SliderFloat("##cw", &w, 320.0f, 4096.0f, "%.0f px"))
        s.worldW = w;

    ImGui::TextDisabled("Height");
    ImGui::SetNextItemWidth(-1.0f);
    float h = s.worldH;
    if (ImGui::SliderFloat("##ch", &h, 240.0f, 4096.0f, "%.0f px"))
        s.worldH = h;

    ImGui::TextDisabled("Edge behaviour");
    int edge = s.sim.wrap ? 0 : 1;
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::Combo("##edge", &edge, "Wrap around\0Repel (bounce)\0"))
        s.sim.wrap = (edge == 0);

    if (ImGui::Button("Recenter view", ImVec2(-1.0f, 0.0f))) s.recenter = true;
}

void drawPanel(ui::State& s) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(kPanelW, ImGui::GetIO().DisplaySize.y),
                             ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.93f);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysVerticalScrollbar;

    if (ImGui::Begin("##panel", nullptr, flags)) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.78f, 1.0f, 1.0f));
        ImGui::TextUnformatted("PARTICLE SIMULATION");
        ImGui::PopStyleColor();
        ImGui::TextDisabled("%.1f FPS   %.2f ms   %u particles", s.fps,
                            s.frameMs, s.count);
        if (s.pairTests)
            ImGui::TextDisabled("%.2fM neighbour tests/frame",
                                static_cast<double>(s.pairTests) / 1e6);
        if (s.frameMs > 17.5f) {
            ImGui::PushStyleColor(ImGuiCol_Text,
                                  ImVec4(1.00f, 0.62f, 0.35f, 1.0f));
            ImGui::TextUnformatted("Heavy load - lower the particle count");
            ImGui::TextUnformatted("or shrink a rule radius");
            ImGui::PopStyleColor();
        }
        ImGui::Separator();

        if (ImGui::CollapsingHeader("Population", ImGuiTreeNodeFlags_DefaultOpen))
            drawPopulation(s);
        if (ImGui::CollapsingHeader("Canvas", ImGuiTreeNodeFlags_DefaultOpen))
            drawCanvas(s);
        if (ImGui::CollapsingHeader("Rules", ImGuiTreeNodeFlags_DefaultOpen))
            drawRules(s);
        if (ImGui::CollapsingHeader("Physics", ImGuiTreeNodeFlags_DefaultOpen))
            drawPhysics(s);
        if (ImGui::CollapsingHeader("Visuals", ImGuiTreeNodeFlags_DefaultOpen))
            drawVisuals(s);

        if (ImGui::CollapsingHeader("Controls", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::TextDisabled("Brush radius");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::SliderFloat("##brush", &s.brushRadius, 10.0f, 800.0f, "%.0f");
            ImGui::Spacing();
            ImGui::TextDisabled("LMB drag : pull particles in");
            ImGui::TextDisabled("RMB drag : push particles out");
            ImGui::TextDisabled("Wheel    : zoom the camera");
            ImGui::TextDisabled("MMB drag : pan the camera");
            ImGui::Spacing();
            ImGui::TextDisabled("Space pause   R randomize rules   N respawn");
            ImGui::TextDisabled("T trails      H hide this panel   Esc quit");
            ImGui::TextDisabled("1-5 apply preset   F fullscreen");
        }

        ImGui::Spacing();
        ImGui::Separator();
        const float bw = (ImGui::GetContentRegionAvail().x - 7.0f) / 2.0f;
        if (ImGui::Button(s.paused ? "Resume" : "Pause", ImVec2(bw, 0.0f)))
            s.paused = !s.paused;
        ImGui::SameLine();
        if (ImGui::Button("Quit", ImVec2(bw, 0.0f))) s.quit = true;
    }
    ImGui::End();
}

void drawStats(const ui::State& s) {
    // Top-right corner, clear of the simulation area.
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(ds.x - 16.0f, 16.0f), ImGuiCond_Always,
                            ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.80f);
    const ImGuiWindowFlags f =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove;

    if (ImGui::Begin("##stats", nullptr, f)) {
        ImGui::Text("%.1f fps   %.2f ms", s.fps, s.frameMs);
        ImGui::Text("%u particles  %d species", s.count, s.numTypes);
        ImGui::Text("%.2fM pair tests/frame", double(s.pairTests) / 1e6);
        ImGui::Text("brush radius %.0f", s.brushRadius);
        ImGui::Text("%s", s.paused ? "PAUSED" : "running");

        // Species legend.
        const float sw = 15.0f;
        const ImVec2 o = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (int i = 0; i < s.numTypes; ++i) {
            const float* c = kPalette[i];
            const float x = o.x + i * (sw + 4.0f);
            dl->AddRectFilled(ImVec2(x, o.y), ImVec2(x + sw, o.y + sw),
                              IM_COL32(int(c[0] * 255), int(c[1] * 255),
                                       int(c[2] * 255), 255),
                              3.0f);
        }
        ImGui::Dummy(ImVec2(s.numTypes * (sw + 4.0f), sw + 4.0f));
    }
    ImGui::End();
}

}  // namespace

// ---------------------------------------------------------------------------
// Rule presets
// ---------------------------------------------------------------------------

namespace ui {

int presetCount() { return 5; }

const char* presetName(int i) {
    switch (i) {
        case 0:  return "Ecosystem";
        case 1:  return "Crystal";
        case 2:  return "Magnet";
        case 3:  return "Gas";
        default: return "Swarm";
    }
}

void seedRules(unsigned seed) { rng().seed(seed); }

void randomizeRules(Rule* rules, int numTypes) {
    std::uniform_real_distribution<float> s(-1.0f, 1.0f);
    std::uniform_real_distribution<float> r(40.0f, 100.0f);
    std::uniform_real_distribution<float> chance(0.0f, 1.0f);
    for (int i = 0; i < numTypes * numTypes; ++i) {
        float st = s(rng());
        if (chance(rng()) < 0.25f) st = 0.0f;
        rules[i].strength = st;
        rules[i].radius = r(rng());
    }
}

void resizeRules(Rule* rules, int oldN, int newN) {
    if (newN <= 0 || newN > kMaxTypes || newN == oldN) return;

    // The matrix is row-major with stride == numTypes, so growing or shrinking
    // the species count re-strides everything. Keep the overlapping block and
    // give every newly exposed pair a fresh random rule.
    Rule tmp[kMaxTypes * kMaxTypes];
    std::uniform_real_distribution<float> s(-1.0f, 1.0f);
    std::uniform_real_distribution<float> r(40.0f, 100.0f);
    std::uniform_real_distribution<float> chance(0.0f, 1.0f);

    for (int a = 0; a < newN; ++a) {
        for (int b = 0; b < newN; ++b) {
            if (a < oldN && b < oldN) {
                tmp[a * newN + b] = rules[a * oldN + b];
                continue;
            }
            float st = s(rng());
            if (chance(rng()) < 0.25f) st = 0.0f;
            tmp[a * newN + b] = Rule{st, r(rng())};
        }
    }
    std::memcpy(rules, tmp, sizeof(tmp));
}

void applyPresetRules(Rule* rules, int n, int preset) {
    auto set = [&](int a, int b, float s, float rad) {
        rules[a * n + b] = Rule{s, rad};
    };
    switch (preset) {
        case 0:  // Ecosystem: cohesion, forward chase, backward flight
            for (int a = 0; a < n; ++a) {
                set(a, a, 0.70f, 110.0f);
                set(a, (a + 1) % n, 1.00f, 300.0f);
                set(a, (a + n - 1) % n, -0.85f, 280.0f);
                for (int b = 0; b < n; ++b) {
                    if (b == a || b == (a + 1) % n || b == (a + n - 1) % n) continue;
                    set(a, b, frand(-0.30f, 0.40f), frand(90.0f, 240.0f));
                }
            }
            break;
        case 1:  // Crystal: bond with self, push everything else away
            for (int a = 0; a < n; ++a)
                for (int b = 0; b < n; ++b)
                    set(a, b, a == b ? 1.0f : -0.55f, a == b ? 75.0f : 240.0f);
            break;
        case 2:  // Magnet: everything attracts, core term keeps the spacing
            for (int a = 0; a < n; ++a)
                for (int b = 0; b < n; ++b) set(a, b, 0.8f, 280.0f);
            break;
        case 3:  // Gas: everything repels
            for (int a = 0; a < n; ++a)
                for (int b = 0; b < n; ++b)
                    set(a, b, a == b ? -0.75f : -1.0f, 210.0f);
            break;
        default:  // Swarm: asymmetric so pairs chase instead of settling
            for (int a = 0; a < n; ++a)
                for (int b = 0; b < n; ++b)
                    set(a, b, (a <= b ? 0.8f : -0.56f), 260.0f);
            break;
    }
}

// ---------------------------------------------------------------------------
// Dear ImGui front end
// ---------------------------------------------------------------------------

bool init(SDL_Window* window, void* glContext, std::string& err) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    // NavNoCaptureKeyboard keeps io.WantCaptureKeyboard tied to an actively
    // edited widget instead of to "nav has focus", which otherwise latches on
    // after the first click in the panel and silently kills every hotkey.
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard |
                      ImGuiConfigFlags_NavNoCaptureKeyboard;

    if (!io.Fonts->AddFontFromFileTTF(
            "/usr/share/fonts/google-noto/NotoSans-Regular.ttf", 16.5f)) {
        io.Fonts->AddFontDefault();
    }

    applyStyle();

    if (!ImGui_ImplSDL2_InitForOpenGL(window, glContext)) {
        err = "ImGui SDL2 backend failed to initialise";
        return false;
    }
    if (!ImGui_ImplOpenGL3_Init("#version 430 core")) {
        err = "ImGui OpenGL3 backend failed to initialise";
        return false;
    }
    return true;
}

void shutdown() {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
}

void beginFrame(int winW, int winH, float dt) {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();
    ImGui::GetIO().DeltaTime = dt > 0.0f ? dt : (1.0f / 60.0f);
    (void)winW;
    (void)winH;
}

void draw(State& s) {
    if (s.showStats) drawStats(s);
    if (s.showPanel) drawPanel(s);

    // Brush outline over everything, so the current radius is always visible
    // while the pointer is inside the simulation.
    if (s.brushShow && s.brushPt > 1.0f) {
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        const ImVec2 c = ImGui::GetIO().MousePos;
        const float r = s.brushPt;
        dl->AddCircle(c, r, IM_COL32(255, 255, 255, 200), 96, 2.0f);
        dl->AddCircle(c, r * 0.2f, IM_COL32(255, 255, 255, 90), 32, 1.0f);
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.0f", s.brushRadius);
        dl->AddText(ImVec2(c.x + r + 7.0f, c.y - 9.0f),
                    IM_COL32(255, 255, 255, 230), buf);
    }
}

void render() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void processEvent(const SDL_Event& e) { ImGui_ImplSDL2_ProcessEvent(&e); }

float panelWidth(bool visible) { return visible ? kPanelW : 0.0f; }

bool wantMouse() { return ImGui::GetIO().WantCaptureMouse; }
bool wantKeyboard() { return ImGui::GetIO().WantCaptureKeyboard; }

const float* palette() { return &kPalette[0][0]; }
int paletteCount() { return kMaxTypes; }

}  // namespace ui