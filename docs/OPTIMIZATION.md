# Optimization & Benchmark Report

## 1. Test Hardware & Software Environment

- **CPU**: Apple M4 (10-core ARM64)
- **Memory**: 16 GB Unified RAM
- **Operating System**: macOS Darwin 25.6.0 (`arm64-apple-darwin25.6.0`)
- **Compiler**: Apple clang 17.0.0 (`-std=c11`, LTO, dead-code stripping)
- **Benchmark Command**: `./release/frontline --benchmark --seed 1939 --npc-count <N> --duration 10 --res <med|high>`

---

## 2. Resource Budget Verification

| Metric | Initial Target | Preferred Target | Extreme Stretch | Measured Result | Status |
|---|---:|---:|---:|---:|---|
| Complete distributable (uncompressed) | 10 MB | 5 MB | 1 MB | **230.5 KB** (Std) / **117.7 KB** (Extreme) | **Exceeds Stretch** |
| Complete distributable (gzip-9) | 10 MB | 5 MB | 1 MB | **99.5 KB** (Std) / **52.9 KB** (Extreme) | **Exceeds Stretch** |
| Executable size | 5 MB | 2 MB | 512 KB | **230.5 KB** (Std) / **117.7 KB** (Extreme) | **Exceeds Stretch** |
| Engine working set (structs + audio) | 128 MB | 64 MB | 16–32 MB | **2.72 MB** (`GameState` 1.20 MB + `Renderer` 1.32 MB + Audio 0.20 MB) | **Exceeds Stretch** |
| Headless process RSS (512 NPCs) | 128 MB | 64 MB | 16–32 MB | **10.86 MB** | **Exceeds Stretch** |
| Live windowed macOS Cocoa RSS | 128 MB | 64 MB | 16–32 MB | **76.3 MB** (includes macOS AppKit/QuartzCore/Retina backing) | **Meets Initial** |
| Startup + Procedural Asset Init | 3000 ms | 1000 ms | 250 ms | **1.41 – 5.47 ms** | **Exceeds Stretch** |
| Active NPCs | 64 | 128 | 256+ | **512** simultaneously simulated @ 2,073 FPS | **Exceeds Stretch** |
| Frame rate (128 NPCs @ 480×270) | 60 FPS | 120 FPS | 240 FPS | **2,592 FPS** (0.386 ms avg, 0.458 ms p99) | **Exceeds Stretch** |
| Frame rate (128 NPCs @ 640×360) | 60 FPS | 120 FPS | 240 FPS | **1,611 FPS** (0.621 ms avg, 0.729 ms p99) | **Exceeds Stretch** |
| External dependencies | Minimal | None beyond OS | Standalone | **None beyond OS** (verified via `otool -L`) | **Exceeds Stretch** |

---

## 3. Before-and-After Renderer Optimization Measurements

Profiling the initial release build revealed that ~98% of frame time was spent in `draw_sky_and_planes()`:
- Sky pixels evaluated `sinf()` and `cosf()` twice per pixel (~64,800 trig calls/frame).
- Floor and ceiling scanlines evaluated floating-point `floorf()` and per-pixel fog distance division even though `row_dist` is constant along each horizontal scanline.

**Applied Optimizations**:
1. Precomputed per-column skyline heights and horizontal cloud waves once per column `x` before the sky scanline loop.
2. Converted floor and indoor ceiling scanline traversal to **16.16 fixed-point integer stepping** (`fx >> 16`, `(fx >> 10) & 63`).
3. Hoisted fog blend factor `fog_t` once per scanline `y`.

| Scenario | Before (Avg FPS / ms) | After (Avg FPS / ms) | Speedup | P99 After |
|---|---:|---:|---:|---:|
| 128 NPCs @ 480×270 | 1,095.9 FPS (0.912 ms) | **2,592.1 FPS (0.386 ms)** | **2.36×** | 0.458 ms |
| 256 NPCs @ 480×270 | 1,088.3 FPS (0.919 ms) | **2,470.0 FPS (0.405 ms)** | **2.27×** | 0.492 ms |
| 512 NPCs @ 480×270 | 1,004.3 FPS (0.996 ms) | **2,073.1 FPS (0.482 ms)** | **2.06×** | 0.574 ms |
| 128 NPCs @ 640×360 | 659.1 FPS (1.517 ms) | **1,611.0 FPS (0.621 ms)** | **2.44×** | 0.729 ms |

---

## 4. NPC Scaling Benchmark Matrix (Post-Optimization, Standard Edition @ 480×270)

| Active NPCs | Avg FPS | Avg Frame | Median | P95 | P99 | Max Spike | Sim Cost | Render Cost | Audio Cost | Peak RSS |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **16** | 2,406.2 | 0.416 ms | 0.379 ms | 0.573 ms | 1.063 ms | 1.278 ms | 0.002 ms | 0.410 ms | 0.004 ms | 10.86 MB |
| **32** | 2,636.6 | 0.379 ms | 0.374 ms | 0.410 ms | 0.453 ms | 0.504 ms | 0.003 ms | 0.372 ms | 0.005 ms | 10.88 MB |
| **64** | 2,572.4 | 0.389 ms | 0.384 ms | 0.418 ms | 0.473 ms | 0.529 ms | 0.005 ms | 0.377 ms | 0.006 ms | 10.86 MB |
| **128** | 2,592.1 | 0.386 ms | 0.383 ms | 0.412 ms | 0.458 ms | 0.479 ms | 0.011 ms | 0.367 ms | 0.008 ms | 10.86 MB |
| **256** | 2,470.0 | 0.405 ms | 0.401 ms | 0.438 ms | 0.492 ms | 0.506 ms | 0.023 ms | 0.374 ms | 0.008 ms | 10.86 MB |
| **512** | 2,073.1 | 0.482 ms | 0.479 ms | 0.525 ms | 0.574 ms | 0.650 ms | 0.054 ms | 0.421 ms | 0.008 ms | 10.86 MB |

Notice that scaling from **16 to 512 active combatants (32×)** adds only **0.052 ms** to simulation cost thanks to O(1) BFS flow fields, the 24×24 intrusive spatial grid, SoA cache layout, and staggered LOD decision ticks, while memory remains flat at **10.86 MB**.

---

## 5. Edition Size & Compression Comparison

| Edition | Build Flags | Uncompressed | Gzip-9 | 128 NPCs @ 480×270 |
|---|---|---:|---:|---:|
| **Standard Edition** | `-O3 -flto -Wl,-dead_strip` + `strip -x` | **236,040 B** (230.5 KB) | **101,867 B** (99.5 KB) | 2,592.1 FPS |
| **Ultra-Light Edition** | `-Os -flto -fvisibility=hidden -fno-unwind-tables` + `strip` | **153,480 B** (149.9 KB) | **63,982 B** (62.5 KB) | — |
| **Extreme Engineering** | `-Oz -flto -fvisibility=hidden -fno-unwind-tables -ffunction-sections -fdata-sections -DNDEBUG` + `strip` | **120,496 B** (117.7 KB) | **54,152 B** (52.9 KB) | 1,677.0 FPS |

All three editions contain the **complete playable game** (Warsaw map, all 22 procedural textures, directional sprites, 3 weapons, 12 procedural audio effects, 512-NPC AI, menus, settings, benchmark, and HOI4 JSON I/O). No third-party executable packers (such as UPX) are used, preserving clean OS compatibility.
