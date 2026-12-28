# Particle Simulation — Design

C++17 · OpenGL 4.3 core · SDL2 · Dear ImGui

## 1. Purpose

An interactive, GPU-driven particle sandbox. Independent particles attract and
repel one another according to a user-editable rule matrix. Rules start out
random, can be changed at any time while the simulation runs, and the whole
thing stays responsive from a few thousand particles up to a few hundred
thousand.

## 2. Technology choices

| Concern        | Choice                                | Why |
|----------------|---------------------------------------|-----|
| Window/input   | SDL2                                  | already installed, one dependency, portable |
| Graphics       | OpenGL 4.3 core (machine reports 4.6) | compute shaders for the physics, no Vulkan boilerplate |
| UI             | Dear ImGui (vendored)                 | immediate-mode, ideal for live parameter editing |
| Build          | CMake ≥ 3.16 + system pkg-config      | |
| Language       | C++17, `-O3 -march=native`            | |

The project folder name contains a space, so the build must work with both the
Ninja and Unix Make generators (verified for both).

## 3. Architecture

```
main.cpp        window/GL context, frame loop, keyboard, env-driven test hooks
  ├── sim       GPU particle world: buffers, grid rebuild, physics dispatch
  ├── render    trail FBO, present/tonemap pass, particle point pass
  ├── ui        ImGui panels: rules matrix, physics, visuals, stats
  ├── shaders   all GLSL, inline (no runtime data files)
  └── gl_*      thin loader for the ~70 GL entry points we use
```

### 3.1 Data ownership

The simulation state lives **entirely on the GPU**. The CPU never reads back
particle positions in the normal frame loop, so there is no PCIe round-trip.

| Buffer     | Type / layout                  | Bindings | Notes |
|------------|--------------------------------|----------|-------|
| `hdrA/B`   | `vec4` (x, y, species, 0)      | 0 / 1, 8 | position + species; `A` is unsorted and rendered |
| `velA/B`   | `vec2` (vx, vy)                | 2 / 3    | only read for the particle itself |
| `counts`   | `uint[kMaxCells]`              | 4        | histogram, then re-used as the scatter cursor |
| `starts`   | `uint[kMaxCells + 1]`          | 5        | exclusive prefix sum over cells |
| `rules`    | `vec4[kMaxTypes²]`             | 6        | `(strength, 1/R, R·R, R)` — precomputed on the CPU |
| `debug`    | `uint[4]`                      | 7        | pair-test counter for the HUD |

Everything is allocated once at `kMaxParticles = 1,000,000` (≈ 64 MB total);
growing or shrinking the population only touches an integer counter and uploads
a small subrange.

### 3.2 Neighbour search: cell-sorted ranges

Every step rebuilds the grid as **contiguous ranges**, in four dispatches:

1. **Histogram** (`kHistComp`) — one thread per particle computes its cell and
   `atomicAdd`s into `counts`.
2. **Scan** (`kScanComp`, one workgroup) — exclusive prefix sum over the cells
   writes `starts[c]`, and `counts` is overwritten with the same offsets so it
   becomes the scatter cursor.
3. **Scatter** (`kScatterComp`) — each particle claims
   `slot = atomicAdd(counts[cell], 1)` and is copied into cell order.
4. **Forces** (`kForceComp`) — for cell `c`, neighbours are
   `starts[c] .. starts[c+1]`, a plain sequential loop.

Cell size = `max(largest rule radius × 0.34, 6)` world units, recomputed on the
CPU whenever a rule changes; the scan ring is `ceil(radius / cellSize)` in each
direction, so a ring always covers the interaction radius exactly. A per-particle
AABB test (`gx² + gy² > maxRadiusInRow²`) drops cells that cannot reach any rule
of that species before any neighbour is fetched.

**Why this matters.** The first implementation used intrusive linked lists
(`atomicExchange` into per-cell heads). It was correct but ~10× slower: every
neighbour hop was a *serial dependent load* through `nextIdx[]`, so the kernel
could not prefetch, and each candidate touched three separate buffers
(position, species, link). Sorting turns the same search into one contiguous
stream over a single 16-byte record. Measured on an RTX 3060 Ti at 100k
particles: **32 ms → 2.7 ms**.

### 3.3 Force model

For observer species `a` and neighbour species `b`, with rule
`(strength, radius)`:

```
f(d) = strength * (1 - d / radius)                 // pull (>0) or push (<0)
     - coreStrength * (1 - d / coreRadius)          // always-on separation
```

Both terms are zero at `d = radius`, so the force is continuous at the
neighbourhood boundary. The core term guarantees a visible minimum spacing, so
attracting pairs settle into clumps instead of collapsing to a point. Force
direction is the unit vector from the observer to the neighbour.

Asymmetry is allowed: rule `[a][b]` need not equal rule `[b][a]`, which is what
produces predator/prey-style chasing. There is therefore no guarantee of
momentum conservation; a speed clamp (`maxSpeed`) bounds any energy gain.

The inner loop is deliberately division-free: the CPU uploads
`(strength, 1/R, R·R, R)` so the shader does one `inversesqrt` and a handful of
muls per candidate. The observer's whole rule row is fetched once per particle.

### 3.4 Integration

Exactly **one step per rendered frame**, so a frame's cost never depends on the
frame rate — a slow machine cannot make itself slower by asking for more
sub-steps.

```
v = (v + acc * forceScale * dt) * damping^(dt * 60)
|v| = min(|v|, maxSpeed)
p = p + v * dt
p = wrap(p, world)   or   clamp(p, 0, world)
```

`dt` is clamped to 1/30 s so a stall cannot produce an unstable step, and
`damping` is exponentiated on the CPU (one `pow` per frame, not per particle).

### 3.5 Coordinate spaces and the camera

* **World**: a logical canvas, 1920×1080 by default, editable in the panel.
  Rule radii and speeds are in world units, so they mean the same thing at
  every window size.
* **Camera**: `Viewport` fits the canvas into everything right of the control
  panel, then offsets that rectangle so the world point `(camX, camY)` is
  centred, scaled by `zoom`. The point vertex shader applies it as
  `uOffset` / `uScale`. Wheel zooms about the cursor (the anchor is solved
  algebraically from the pre-zoom inverse transform), the middle button pans,
  and both clamp the camera to the canvas so the view can never be lost.
* Mouse coordinates are inverse-transformed through the same matrix before use,
  so the brush and the camera always agree.

Changing the canvas size re-runs `Sim::setWorld`, which rebuilds the grid.

## 4. Rendering pipeline

1. **Trail fade** — fullscreen triangle onto an `RGBA16F` FBO with
   `glBlendFunc(GL_ZERO, GL_SRC_COLOR)` and `uFade = decay`. This multiplies
   the buffer in place with no read/write feedback and no second texture. A
   decay of 0 is a full clear, giving the "trails off" look.
2. **Particles** — `glDrawArrays(GL_POINTS)` with vertex pulling straight out
   of the state SSBO (`gl_VertexID` only, no VBO), additive blending
   (`GL_ONE, GL_ONE`), scissored to the letterbox.
3. **Present** — `1 - exp(-c · exposure)` tonemap of the HDR buffer over a
   subtle vertical background gradient with vignette.
4. **ImGui** on top.

Two adjustments keep the image stable as parameters change:

* **Emission = (1 − trailFade) · 3**. The decay buffer has steady state
  `E / (1 − fade)`; depositing `(1 − fade)` makes that steady state independent
  of trail length, so raising the trail slider no longer blows the image out to
  white. The `·3` gain is the brightness that reads best at the default decay.
* **Point size ∝ √(50 000 / count)**. Screen coverage — and therefore
  brightness per pixel — stays constant whether there are 40k or 400k
  particles.

Memory barriers: `GL_SHADER_STORAGE_BARRIER_BIT` between each pair of
dispatches, and `GL_SHADER_STORAGE_BARRIER_BIT |
GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT` after the force pass before rendering.

## 5. Rules and editing UI

* `Rule { strength ∈ [-1, 1], radius ∈ [10, 600] }`, matrix is
  `numTypes × numTypes`, row = species feeling the force, column = neighbour.
  The matrix is row-major with stride `numTypes`, so changing the species count
  re-strides it: `resizeRules` copies the overlapping block and randomises every
  newly exposed pair instead of leaving blanks.
* The panel shows a colour-coded matrix (green = attract, red = repel, grey =
  neutral). Clicking a cell selects it and exposes Strength and Radius sliders;
  hovering shows a tooltip with both values. "Randomize", "Symmetrize",
  "Zero" and five hand-authored presets (Ecosystem, Crystal, Magnet, Gas,
  Swarm) fill the matrix at once.
* Rules are uploaded to the GPU only when marked dirty.

## 6. Performance

Measured on an RTX 3060 Ti, 1920×1080 world, default rule radii, vsync off:

| Particles | Frame time | FPS   | Neighbour tests/frame |
|----------:|-----------:|------:|----------------------:|
| 40 000    | 0.8 ms     | 1226  | 27 M                  |
| 100 000   | 2.7 ms     | 377   | 167 M                 |
| 200 000   | 9.6 ms     | 105   | 688 M                 |
| 350 000   | 39.8 ms    | 25    | 2475 M                |
| 500 000   | 84.3 ms    | 12    | —                     |

Rendering is negligible: with the simulation paused the whole frame costs
0.4–0.6 ms even at 400k particles, so the force pass is the only thing that
scales.

Complexity is `O(n · k)` where `k = density × π × maxRadius²`. Both radius and
density are user-controlled, so cost is quadratic by nature past ~250k
particles — no data structure removes that, only a smaller radius does. The
panel therefore shows the live neighbour-test count and turns orange with a
hint when a frame exceeds 17.5 ms.

A workgroup-wide reduction inside the force shader maintains the neighbour-test
counter (one atomic per workgroup); it is read back at most every 30 frames so
the HUD never becomes a pipeline stall. Measured: disabling the readback
changes neither the mean nor the maximum frame time.

## 7. Test hooks

Environment variables so behaviour can be verified without a human at the
keyboard:

| Variable | Effect |
|---|---|
| `PS_FRAMES=n` | run n frames, print stats, exit |
| `PS_BENCH=1`  | vsync off + `glFinish()` before timing |
| `PS_COUNT=n` / `PS_TYPES=n` | initial population / species count |
| `PS_SEED=n`   | seed the rule randomiser (reproducible rules) |
| `PS_SCALE=x`  | time scale (`0` pauses) |
| `PS_CELL_SCALE=x` | cell size as a fraction of the max radius |
| `PS_SNAPSHOT=path` + `PS_SNAPSHOT_FRAME=n` | write frame n as PNG |

```bash
PS_BENCH=1 PS_FRAMES=500 PS_COUNT=200000 ./build/particle_simulation
```

## 8. Risks / gotchas

* **GLSL signed `int` modulo** — negative indices must be normalised with
  `((c % grid) + grid) % grid` before use as a buffer index.
* **Barriers** — a missing one shows up as flicker or stale geometry, never as
  a crash; every dispatch boundary in `Sim::stepOnce` is barriered.
* **Cell size vs. radius** — cell size is derived from the largest rule radius
  every frame, which is the invariant that makes the scan ring exact. The ring
  is recomputed alongside it.
* **`half` is a reserved word** in GLSL — naming a local `half` fails to
  compile on the NVIDIA driver with a confusing syntax error.
* **Force explosion** — clamped velocity plus a clamped frame delta keep any
  randomly generated rule set from diverging.
* **ImGui swallowing hotkeys** — with `ImGuiConfigFlags_NavEnableKeyboard`,
  `io.WantCaptureKeyboard` latches to true as soon as nav has focus (i.e. after
  the first click anywhere in the panel) and never lets go, so every shortcut
  silently dies. Adding `ImGuiConfigFlags_NavNoCaptureKeyboard` ties the flag to
  an actively edited widget only. Symptom is easy to miss because the app keeps
  running; test shortcuts with real key events (`xdotool key`) rather than
  synthetic window events, which SDL ignores.
* **Window geometry** — this desktop's compositor clamps resizable windows to
  948×1020 on map; the window size is re-asserted for the first frames and then
  left alone so a manual resize is never fought.