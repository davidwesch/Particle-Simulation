# Particle Simulation

A GPU-accelerated particle sandbox: hundreds of thousands of independent
particles that push and pull on each other through a user-editable rule matrix.
Every species pair has its own strength and interaction radius, so ecosystems,
crystals, magnets and swarms all fall out of the same code path.

Built with C++17, SDL2, OpenGL 4.3 compute shaders and Dear ImGui.

This project was fully written by Mimo V2.6 Flash by Xiaomi in OpenCode.

![Particle Simulation](docs/overview.jpg)

## Highlights

- **Rule matrix** — every species pair has its own strength (`-1` push … `+1`
  pull) and interaction radius. Rules start out random and can be re-rolled,
  symmetrised, zeroed or replaced with one of five presets at any time.
- **Species that grow cleanly** — adding a species keeps the rules you already
  have and generates random ones for every new row and column, never blanks.
- **Fully GPU-resident physics** — positions, velocities, the spatial grid and
  the force pass all live in shader storage buffers. The CPU never reads
  positions back, so there is no PCIe round-trip in the frame loop.
- **Canvas and boundaries** — set the width and height of the world, and choose
  whether a particle leaving one edge wraps to the opposite side or bounces
  back.
- **Camera** — wheel to zoom (anchored on the cursor), middle-button drag to
  pan, *Recenter view* to reset.
- **Live instrumentation** — neighbour tests per frame in the header, so you
  can see what a rule change costs before the frame rate tells you.

## Screenshots

**Editing rules** — click any cell in the `N x N` matrix, then drag the
Strength and Radius sliders underneath. Green attracts, red repels, grey is
neutral.

![Rule matrix](docs/rules.jpg)

**Full screen** — `H` hides the panel for a clean view of the field.

![Full screen](docs/fullscreen.jpg)

## Build

```bash
cd "Particle Simulation"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/particle_simulation
```

Dependencies: `cmake`, `g++`, `libsdl2-dev` (via pkg-config). Dear ImGui and
`stb_image_write` are vendored under `third_party/`.

## Using it

The panel on the left is the whole control surface:

| Section | What it controls |
|---|---|
| **Population** | particle count (log slider, applied when you release it), respawn, doubling, species count (2-8) |
| **Canvas** | world width and height, edge behaviour (`Wrap around` / `Repel (bounce)`), recenter view |
| **Rules** | the `N x N` matrix, per-pair Strength and Radius, presets, symmetrise, randomise, zero |
| **Physics** | force scale, core separation, damping, speed limit, time scale, edge wrap, pair counting |
| **Visuals** | trail length, exposure, point size, stats overlay |
| **Controls** | brush radius plus the mouse/keyboard reference |

### Mouse

| Action | Effect |
|---|---|
| Left-drag in the view | pull particles towards the cursor |
| Right-drag in the view | push particles away |
| Mouse wheel over the view | zoom the camera in/out, anchored on the cursor |
| Mouse wheel over the panel | scroll the panel |
| Middle-button drag | pan the camera |
| Slider in **Controls** | brush radius — the circle drawn round the cursor shows it live |

### Keys

| Key | Action |
|---|---|
| `Space` | pause / resume |
| `R` | randomise all rules |
| `N` | respawn the population |
| `T` | toggle trails |
| `H` | hide / show the panel |
| `F` | fullscreen |
| `1`–`5` | apply preset |
| `Esc` | quit |

Shortcuts are only swallowed while a widget is actively being edited, so they
keep working after you have clicked around the panel.

## Performance

The force pass runs entirely on the GPU. Each step rebuilds a uniform grid as
**contiguous cell ranges** (histogram → exclusive scan → scatter) rather than
intrusive linked lists, so neighbour lookups stream sequentially instead of
chasing pointers through memory — this is what keeps large populations fast.

Measured on an RTX 3060 Ti at 1920×1080, vsync off, seed 1:

| Particles | Frame time | FPS |
|----------:|-----------:|----:|
| 40 000    | 0.9 ms     | 1107 |
| 100 000   | 2.8 ms     | 355 |
| **150 000 (default)** | **6.6 ms** | **153** |
| 200 000   | 11 ms      | 92 |
| 300 000   | 28 ms      | 36 |
| 500 000   | 80 ms      | 13 |

Rendering is negligible — with the simulation paused a whole frame costs under
a millisecond even at 400k particles, so the force pass is the only thing that
scales.

Pairwise interaction is inherently `O(n²)` at a fixed world size and fixed
interaction radius, so cost grows quadratically past ~250k particles — no data
structure removes that, only a smaller radius does. If the panel turns orange,
lower the particle count or shrink a rule radius; both change the same quantity
(neighbour tests per frame, shown live in the header).

For reference, the linked-list grid this replaced measured **32 ms at 100k**
particles — the sorted-range rebuild is roughly an order of magnitude faster at
that size.

Point size and per-frame emission are derived from the population and trail
decay respectively, so the image keeps the same density and brightness whether
there are 40k or 400k particles, and long trails no longer blow out to white.

## Layout

```
src/
  main.cpp         window, GL context, input, frame loop, test hooks
  sim.{h,cpp}      GPU particle world: buffers, grid rebuild, physics dispatch
  shaders.h        all GLSL, inline so there are no runtime data files
  render.{h,cpp}   trail buffer, tonemap present pass, point pass
  ui.{h,cpp}       ImGui control panel and stats overlay
  gl_api.*         hand-rolled loader for the ~70 GL entry points used
  gl_util.*        shader compilation and uniform helpers
docs/              screenshots used in this README
third_party/       imgui, stb_image_write
```

See [`DESIGN.md`](DESIGN.md) for the architecture notes, including why the grid
is rebuilt as sorted ranges every frame instead of linked lists.

## Environment variables (for testing)

| Variable | Effect |
|---|---|
| `PS_FRAMES=n` | run `n` frames, print stats, exit |
| `PS_BENCH=1` | disable vsync and drain the GPU before timing |
| `PS_COUNT=n` | initial particle count |
| `PS_TYPES=n` | initial species count |
| `PS_SEED=n` | seed the rule randomiser (reproducible rules) |
| `PS_SCALE=x` | time scale, `0` pauses the simulation |
| `PS_CELL_SCALE=x` | grid cell size as a fraction of the max radius |
| `PS_SNAPSHOT=path` + `PS_SNAPSHOT_FRAME=n` | write frame `n` to a PNG |
| `PS_DUMP_FRAME=n` | print rules, canvas and camera at frame `n` |

```bash
PS_BENCH=1 PS_FRAMES=500 PS_COUNT=200000 ./build/particle_simulation
```

## Usage of AI

This project was completely vibecoded using Mimo V2.6 Flash by Xiaomi in
OpenCode. I have not reviewed the generated code. It may contain bugs or
security issues, so review and test it before relying on it.

## License

The project's original code is licensed under the MIT License; see
[`LICENSE`](./LICENSE). Third-party components under `third_party/` retain
their respective licenses.