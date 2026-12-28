#pragma once

// All GLSL used by the simulation, stored inline so the binary has no
// runtime data-file dependencies.
//
// Grid layout: particles are re-sorted into cell order every frame so that a
// cell's particles occupy one contiguous run in memory.  The force pass can
// then iterate `start[c] .. start[c+1]` as a plain sequential loop instead of
// chasing a per-particle linked list, which is what makes the kernel memory
// bound on random access.
//
// Per particle:
//   hdr[i] = vec4(x, y, species, 0)   // 16 B, one stream in the hot loop
//   vel[i] = vec2(vx, vy)             // 8 B, read once per particle
//
// Pass order per step: histogram -> exclusive scan -> scatter -> forces.

namespace shaders {

// ---------------------------------------------------------------------------
// Pass 1: count how many particles fall in each grid cell.
// ---------------------------------------------------------------------------
inline constexpr const char* kHistComp = R"glsl(
#version 430 core
layout(local_size_x = 256) in;

layout(std430, binding = 0) readonly  buffer Hdr   { vec4 hdr[];   };
layout(std430, binding = 4) coherent  buffer Count { uint count[]; };

uniform uint  uCount;
uniform ivec2 uGrid;
uniform float uCell;
uniform int   uWrap;

ivec2 cellOf(vec2 p) {
    ivec2 c = ivec2(floor(p / uCell));
    if (uWrap != 0) return ((c % uGrid) + uGrid) % uGrid;
    return clamp(c, ivec2(0), uGrid - 1);
}

void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= uCount) return;
    ivec2 c = cellOf(hdr[i].xy);
    atomicAdd(count[uint(c.y) * uint(uGrid.x) + uint(c.x)], 1u);
}
)glsl";

// ---------------------------------------------------------------------------
// Pass 2: exclusive prefix sum over the cells, written to `start[]`.
// The counts buffer is then re-purposed as the scatter cursor, pre-seeded
// with the same exclusive offsets.
// ---------------------------------------------------------------------------
inline constexpr const char* kScanComp = R"glsl(
#version 430 core
layout(local_size_x = 256) in;

layout(std430, binding = 4) coherent buffer Count { uint count[]; };
layout(std430, binding = 5) coherent buffer Start { uint start[]; };

uniform uint uCells;

shared uint chunkSum[256];

void main() {
    uint t = gl_LocalInvocationIndex;
    uint n = uCells;
    if (n == 0u) { if (t == 0u) start[0] = 0u; return; }

    uint chunk = (n + 255u) / 256u;
    uint lo = min(t * chunk, n);
    uint hi = min(lo + chunk, n);

    uint sum = 0u;
    for (uint c = lo; c < hi; ++c) sum += count[c];
    chunkSum[t] = sum;
    barrier();

    // Inclusive Hillis-Steele scan over the 256 chunk sums.
    uint mine = chunkSum[t];
    for (uint off = 1u; off < 256u; off <<= 1u) {
        uint v = (t >= off) ? chunkSum[t - off] : 0u;
        barrier();
        chunkSum[t] += v;
        barrier();
    }

    // Exclusive offset for this thread's chunk = inclusive minus its own sum.
    uint run = chunkSum[t] - mine;
    for (uint c = lo; c < hi; ++c) {
        uint k = count[c];
        start[c] = run;
        count[c] = run;          // becomes the scatter cursor
        run += k;
    }
    if (t == 0u) start[n] = chunkSum[255u];
}
)glsl";

// ---------------------------------------------------------------------------
// Pass 3: gather particles into cell order (histogram-style scatter).
// ---------------------------------------------------------------------------
inline constexpr const char* kScatterComp = R"glsl(
#version 430 core
layout(local_size_x = 256) in;

layout(std430, binding = 0) readonly  buffer HdrA  { vec4 hdrA[]; };
layout(std430, binding = 1) writeonly buffer HdrB  { vec4 hdrB[]; };
layout(std430, binding = 2) readonly  buffer VelA  { vec2 velA[]; };
layout(std430, binding = 3) writeonly buffer VelB  { vec2 velB[]; };
layout(std430, binding = 4) coherent  buffer Count { uint count[]; };

uniform uint  uCount;
uniform ivec2 uGrid;
uniform float uCell;
uniform int   uWrap;

ivec2 cellOf(vec2 p) {
    ivec2 c = ivec2(floor(p / uCell));
    if (uWrap != 0) return ((c % uGrid) + uGrid) % uGrid;
    return clamp(c, ivec2(0), uGrid - 1);
}

void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= uCount) return;
    ivec2 c = cellOf(hdrA[i].xy);
    uint ci = uint(c.y) * uint(uGrid.x) + uint(c.x);
    uint slot = atomicAdd(count[ci], 1u);
    hdrB[slot] = hdrA[i];
    velB[slot] = velA[i];
}
)glsl";

// ---------------------------------------------------------------------------
// Pass 4: pairwise forces + integration over the cell-sorted buffers.
// ---------------------------------------------------------------------------
inline constexpr const char* kForceComp = R"glsl(
#version 430 core
layout(local_size_x = 256) in;

layout(std430, binding = 0) writeonly buffer HdrA  { vec4 hdrA[]; };
layout(std430, binding = 1) readonly  buffer HdrB  { vec4 hdrB[]; };
layout(std430, binding = 2) writeonly buffer VelA  { vec2 velA[]; };
layout(std430, binding = 3) readonly  buffer VelB  { vec2 velB[]; };
layout(std430, binding = 5) readonly  buffer Start { uint start[]; };
layout(std430, binding = 6) readonly  buffer Rules { vec4 rules[]; };
layout(std430, binding = 7) buffer     Debug { uint dbg[]; };

uniform uint  uCount;
uniform ivec2 uGrid;
uniform float uCell;
uniform vec2  uWorld;
uniform int   uWrap;
uniform int   uNumTypes;
uniform float uForceScale;
uniform float uCoreR;
uniform float uCoreInvR;
uniform float uCoreS;
uniform float uDt;
uniform float uDamp;
uniform float uMaxSpeed;
uniform vec2  uMousePos;
uniform float uMouseMode;
uniform float uMouseStr;
uniform float uMouseRad;
uniform int   uRange;
uniform int   uDebug;

shared uint sCand[256];

ivec2 cellOf(vec2 p) {
    ivec2 c = ivec2(floor(p / uCell));
    if (uWrap != 0) return ((c % uGrid) + uGrid) % uGrid;
    return clamp(c, ivec2(0), uGrid - 1);
}

void main() {
    uint li = gl_LocalInvocationIndex;
    uint i  = gl_GlobalInvocationID.x;
    uint cnt = 0u;

    if (i < uCount) {
        vec4 h = hdrB[i];
        vec2 p = h.xy;
        vec2 v = velB[i];
        ivec2 c = cellOf(p);
        vec2 acc = vec2(0.0);

        vec2 off = p - vec2(c) * uCell;
        vec2 hw = uWorld * 0.5;
        uint ti = uint(h.z);

        // The rules SSBO already holds (strength, 1/R, R*R, 0), so the inner
        // loop needs no division and no local-array index.
        uint base = uint(ti) * uint(uNumTypes);
        float best = 0.0;
        for (int k = 0; k < uNumTypes; ++k) best = max(best, rules[base + uint(k)].w);
        float best2 = best * best;

        for (int dy = -uRange; dy <= uRange; ++dy) {
            for (int dx = -uRange; dx <= uRange; ++dx) {
                int ex = dx;
                int ey = dy;
                if (uWrap != 0) {
                    if (ex * 2 > uGrid.x) ex -= uGrid.x;
                    else if (ex * 2 < -uGrid.x) ex += uGrid.x;
                    if (ey * 2 > uGrid.y) ey -= uGrid.y;
                    else if (ey * 2 < -uGrid.y) ey += uGrid.y;
                }
                float gx = ex > 0 ? (float(ex) * uCell - off.x)
                           : (ex < 0 ? (off.x - float(ex + 1) * uCell) : 0.0f);
                float gy = ey > 0 ? (float(ey) * uCell - off.y)
                           : (ey < 0 ? (off.y - float(ey + 1) * uCell) : 0.0f);
                if (gx < 0.0f) gx = 0.0f;
                if (gy < 0.0f) gy = 0.0f;

                ivec2 nc = c + ivec2(dx, dy);
                if (uWrap != 0) {
                    nc = ((nc % uGrid) + uGrid) % uGrid;
                } else {
                    if (nc.x < 0 || nc.y < 0 || nc.x >= uGrid.x || nc.y >= uGrid.y) continue;
                }

                // Skip cells that cannot contain a neighbour within any rule
                // radius of this particle's own species row.
                if (gx * gx + gy * gy > best2) continue;

                uint ci = uint(nc.y) * uint(uGrid.x) + uint(nc.x);
                uint lo = start[ci];
                uint hi = start[ci + 1u];

                for (uint k = lo; k < hi; ++k) {
                    vec4 nh = hdrB[k];
                    vec2 d = nh.xy - p;
                    if (uWrap != 0) {
                        if (d.x >  hw.x) d.x -= uWorld.x;
                        else if (d.x < -hw.x) d.x += uWorld.x;
                        if (d.y >  hw.y) d.y -= uWorld.y;
                        else if (d.y < -hw.y) d.y += uWorld.y;
                    }
                    float d2 = dot(d, d);
                    vec4 rule = rules[base + uint(nh.z)];
                    if (d2 < rule.z && d2 > 1.0e-9) {
                        // One inversesqrt replaces a sqrt plus two divides.
                        float is = inversesqrt(d2);
                        float dist = d2 * is;
                        float f = rule.x * (1.0 - dist * rule.y);
                        if (dist < uCoreR) f -= uCoreS * (1.0 - dist * uCoreInvR);
                        acc += d * (is * f);
                    }
                    cnt += 1u;
                }
            }
        }

        if (uMouseMode != 0.0) {
            vec2 dm = uMousePos - p;
            float md2 = dot(dm, dm);
            if (md2 < uMouseRad * uMouseRad) {
                float md = sqrt(max(md2, 1.0));
                acc += (dm / md) * uMouseMode * uMouseStr * (1.0 - md / uMouseRad);
            }
        }

        vec2 nv = (v + acc * uForceScale * uDt) * uDamp;
        float sp = length(nv);
        if (sp > uMaxSpeed) nv *= uMaxSpeed / sp;
        vec2 np = p + nv * uDt;
        if (uWrap != 0) {
            np = mod(np, uWorld);
        } else {
            // Edge mode "repel": mirror the particle back across the wall and
            // reverse the velocity component that crossed it. Overshoot is
            // bounded first so a huge step cannot fold the particle twice.
            np = clamp(np, -uWorld, 2.0 * uWorld);
            if (np.x < 0.0)             { np.x = -np.x;               nv.x =  abs(nv.x); }
            else if (np.x > uWorld.x)   { np.x = 2.0 * uWorld.x - np.x; nv.x = -abs(nv.x); }
            if (np.y < 0.0)             { np.y = -np.y;               nv.y =  abs(nv.y); }
            else if (np.y > uWorld.y)   { np.y = 2.0 * uWorld.y - np.y; nv.y = -abs(nv.y); }
            np = clamp(np, vec2(0.0), uWorld);
        }

        hdrA[i] = vec4(np, h.z, 0.0);
        velA[i] = nv;
    }

    sCand[li] = cnt;
    barrier();
    for (uint s = 128u; s > 0u; s >>= 1u) {
        if (li < s) sCand[li] += sCand[li + s];
        barrier();
    }
    if (li == 0u && uDebug != 0) atomicAdd(dbg[0], sCand[0]);
}
)glsl";

// ---------------------------------------------------------------------------
// Fullscreen triangle used for the trail fade and the final present pass.
// ---------------------------------------------------------------------------
inline constexpr const char* kTriVert = R"glsl(
#version 430 core
out vec2 vUV;
void main() {
    const vec2 pos[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
    vec2 p = pos[gl_VertexID];
    vUV = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
)glsl";

// Multiplicative decay of the trail buffer (dst = dst * uFade).
inline constexpr const char* kFadeFrag = R"glsl(
#version 430 core
in vec2 vUV;
out vec4 frag;
uniform vec3 uFade;
void main() { frag = vec4(uFade, 1.0); }
)glsl";

// Tonemap the HDR trail buffer over a subtle gradient backdrop.
inline constexpr const char* kPresentFrag = R"glsl(
#version 430 core
in vec2 vUV;
out vec4 frag;
uniform sampler2D uTex;
uniform float uExposure;
uniform vec3  uBgTop;
uniform vec3  uBgBot;

void main() {
    vec3 hdr = texture(uTex, vUV).rgb;
    vec3 col = vec3(1.0) - exp(-hdr * uExposure);
    vec2 q = vUV * 2.0 - 1.0;
    float vig = 1.0 - 0.30 * dot(q, q);
    col += mix(uBgBot, uBgTop, vUV.y) * vig;
    frag = vec4(col, 1.0);
}
)glsl";

// ---------------------------------------------------------------------------
// Particle rendering: vertex pulling straight out of the state SSBO.
// ---------------------------------------------------------------------------
inline constexpr const char* kPointFrag = R"glsl(
#version 430 core
in vec4 vColor;
out vec4 frag;
uniform float uEmission;
void main() {
    vec2 c = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(c, c);
    if (r2 > 1.0) discard;
    float glow = exp(-3.0 * r2) - exp(-3.0);
    float core = smoothstep(0.30, 0.0, r2);
    // uEmission = (1 - trailFade) * intensity: the steady state of the decay
    // buffer then stays constant no matter how long the trails are.
    frag = vec4(vColor.rgb * (core * 1.35 + glow * 1.05) * vColor.a * uEmission, 1.0);
}
)glsl";

inline constexpr const char* kPointVert = R"glsl(
#version 430 core
layout(std430, binding = 8) readonly buffer Hdr { vec4 hdr[]; };

uniform vec4  uColors[8];
uniform vec2  uWorld;
uniform vec2  uOffset;
uniform vec2  uWin;
uniform float uScale;
uniform float uPointScale;

out vec4 vColor;

void main() {
    int i = gl_VertexID;
    vec4 h = hdr[i];
    vec2 px = h.xy * uScale + uOffset;
    vec2 ndc = vec2(px.x / uWin.x * 2.0 - 1.0, 1.0 - px.y / uWin.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    vec4 c = uColors[int(h.z)];
    vColor = vec4(c.rgb, c.a);
    gl_PointSize = uPointScale * c.a;
}
)glsl";

}  // namespace shaders