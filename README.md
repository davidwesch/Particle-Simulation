# Particle Simulation

A GPU-accelerated particle sandbox: hundreds of thousands of independent
particles that push and pull on each other through a user-editable rule matrix.
Every species pair has its own strength and interaction radius, so ecosystems,
crystals, magnets and swarms all fall out of the same code path.

Built with C++17, SDL2, OpenGL 4.3 compute shaders and Dear ImGui.

This project was fully written by Mimo V2.6 Flash by Xiaomi in OpenCode.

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

- **Population** — particle count (log slider, applied when you release it),
  respawn, and the number of species (2-8). Growing the species count keeps
  the rules you already have and generates **random rules** for every newly
  added row and column, so the matrix is never left with blanks.
- **Canvas** — the simulation's width and height, what happens at the edge
  (**Wrap around** sends a particle out one side and in the other, **Repel
  (bounce)** reflects it back), and a *Recenter view* button for the camera.
- **Rules** — the `N x N` matrix. Row is the species that *feels* the force,
  column is the neighbour. Green cells attract, red cells push apart, grey is
  neutral. Click a cell to select it, then edit **Strength** (`-1..+1`) and
  **Radius** (`10..600`) with the sliders underneath. Hover for a tooltip.
  *Randomize*, *Symmetrize*, *Zero* and the five presets fill the whole matrix
  at once.
- **Physics** — force scale, core separation, damping, speed limit, time scale.
- **Visuals** — trail length, exposure, point size.
- **Controls** — the brush radius slider plus the mouse/keyboard reference.

### Mouse

| Action | Effect |
|---|---|
| Left-drag in the view | pull particles towards the cursor |
| Right-drag in the view | push particles away |
| Mouse wheel over the view | zoom the camera in/out, anchored on the cursor |
| Mouse wheel over the panel | scroll the panel |
| Middle-button drag | pan the camera |
| Brush radius | slider in **Controls**; the circle drawn round the cursor shows it live |

### Keys

`Space` pause · `R` randomize rules · `N` respawn · `T` trails on/off ·
`H` hide the panel · `F` fullscreen · `1`-`5` presets · `Esc` quit

Shortcuts are only swallowed while a widget is actively being edited, so they
keep working after you have clicked around the panel.

## Performance

The force pass runs entirely on the GPU. Each step rebuilds a uniform grid as
**contiguous cell ranges** (histogram → exclusive scan → scatter) rather than
intrusive linked lists, so neighbour lookups stream sequentially instead of
chasing pointers through memory — this is what keeps large populations fast.

Measured on an RTX 3060 Ti, 1920x1080 world, default rule radii:

| Particles | Frame time | FPS |
|----------:|-----------:|----:|
| 40 000    | 0.9 ms     | 1160 |
| 100 000   | 2.7 ms     | 375 |
| **150 000 (default)** | **5.6 ms** | **180** |
| 200 000   | 9.9 ms     | 100 |
| 300 000   | 24 ms      | 41 |
| 500 000   | 83 ms      | 12 |

Pairwise interaction is inherently `O(n²)` at fixed world size and fixed
interaction radius, so cost grows quadratically past ~250k particles — no data
structure removes that, only a smaller radius does. If the panel turns orange,
lower the particle count or shrink a rule radius; both change the same quantity
(neighbour tests per frame, shown live in the header).

For reference, the linked-list grid this replaced measured **32 ms at 100k**
particles — the sorted-range rebuild is ~12x faster at that size.

Point size and per-frame emission are derived from the population and trail
decay respectively, so the image keeps the same density and brightness whether
there are 40k or 400k particles, and long trails no longer blow out to white.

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

## Layout

```
src/
  main.cpp      window, GL context, input, frame loop, test hooks
  sim.{h,cpp}   GPU particle world: buffers, grid rebuild, physics dispatch
  shaders.h     all GLSL, inline so there are no runtime data files
  render.{h,cpp}   trail buffer, tonemap present pass, point pass
  ui.{h,cpp}    ImGui control panel and stats overlay
  gl_api.*      hand-rolled loader for the ~70 GL entry points used
  gl_util.*     shader compilation and uniform helpers
third_party/    imgui, stb_image_write
```

See `DESIGN.md` for the architecture notes, including why the grid is
rebuilt as sorted ranges every frame instead of linked lists.

## Usage of AI

This project was completely vibecoded using Mimo V2.6 Flash by Xiaomi in
OpenCode. I have not reviewed the generated code. It may contain bugs or
security issues, so review and test it before relying on it.


## License

The project's original code is licensed under the MIT License; see
[`LICENSE`](./LICENSE). Third-party components under `third_party/` retain
their respective licenses.