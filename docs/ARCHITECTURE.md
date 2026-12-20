# Technical Architecture Summary

## 1. Technology Selection

After evaluating C11, C++, Rust, SDL2, OpenGL, and custom software rendering against executable size, memory footprint, startup latency, cross-platform portability, and zero-dependency distribution:

- **Language**: Standard **C11** for 100% of core simulation, rendering, procedural asset generation, audio synthesis, and configuration I/O (`src/core/`).
- **Platform Abstraction (`src/platform/platform.h`)**:
  - **macOS ARM64 (`platform_macos.m`)**: Native Cocoa `NSWindow` + `CALayer` nearest-neighbor presentation (`kCAFilterNearest`), raw mouse deltas via `CGAssociateMouseAndMouseCursorPosition(false)`, `AudioToolbox` `AudioQueue` streaming stereo PCM, `mach_absolute_time()` high-resolution clock.
  - **Windows x64 (`platform_win32.c`)**: Native Win32 `CreateWindowEx`, `StretchDIBits` nearest-neighbor blitting, `WM_INPUT` Raw Input mouse deltas, `waveOut` triple-buffered audio thread, `QueryPerformanceCounter`.
- **Zero External Libraries**: Eliminates multi-megabyte runtime bundles (SDL2, OpenGL loaders, PNG/OGG decoders, C++ standard library bloat).

---

## 2. Multi-Height 2.5D Z-Buffered Software Renderer (`src/core/render.c`)

Rather than a flat Wolfenstein raycaster, Project Frontline implements a **multi-height urban 2.5D software renderer** with a per-pixel 16-bit depth buffer (`uint16_t zbuf[640 * 360]` = 450 KB):

1. **Atmospheric Skybox & Skyline Pass**: Time-of-day and weather-driven sky gradient, per-column precomputed Warsaw skyline silhouette, and autumn smoke clouds.
2. **16.16 Fixed-Point Floor & Indoor Ceiling Casting**: Horizontal scanline floor casting with hoisted per-scanline distance fog, directional steel tram/railway rails, and conditional indoor ceiling casting (`CELL_FLAG_INDOOR`) for enterable buildings and courtyard archways.
3. **Front-to-Back Multi-Height DDA Wall Pass**:
   - Variable building heights (`0.35` to `4.0` stories) with distinct ground-floor (`wall_tex`) and upper-story (`upper_tex`) architectural textures.
   - True shoot-through **windows** (`CELL_WINDOW`), walk-through **doorways/archways** (`CELL_DOORWAY`), fluted classical **colonnade pillars** (`CELL_PILLAR`), and waist-high **low cover** (`CELL_LOW_COVER`: sandbags, barricades, rubble, burnt vehicles, Warsaw tramcar) with 3D horizontal top caps.
   - Early column termination once a solid building reaches `y <= 0`; shorter buildings allow taller skyline buildings behind them to render cleanly above their rooflines.
4. **Per-Pixel Z-Buffered Sprites, Particles & 3D Tracers**:
   - 8-directional soldier sprites (4 generated angles + horizontal mirroring) clip pixel-accurately behind waist-high sandbags, window sills, and corners.
   - 3D near-plane-clipped bullet tracers, impact sparks, brick dust, and rising wreck smoke.
5. **First-Person Weapon Viewmodel & Bitmap HUD**: Walk-bobbing, ADS iron-sight shift/zoom, recoil kickback, reload dip, crisp 5×7 bitmap UI, and real-time tactical minimap.

---

## 3. Procedural Asset Engine (`src/core/assets.c` & `src/core/audio.c`)

All visual and audio assets are deterministically synthesized from compact mathematical recipes at startup in **~1.5 ms**:

- **22 Procedural 64×64 Textures**: Red/damaged brick, ochre/cream Warsaw plaster with cornices, Polish shopfronts, tenement windows, classical limestone, red-brick railway depot, burlap sandbags, barricades, rubble, vehicle steel, red-and-cream Warsaw tramcar, cobblestones, sidewalks, railway gravel, interior wood/marble floors, ceilings, and shell craters.
- **Directional Soldier Sprites (32×48)**: 2 factions (Wehrmacht feldgrau + M35 Stahlhelm vs. Polish wz. 36 khaki-olive + wz. 31 helmet) × 6 poses (idle, walk A/B, firing with muzzle flash, crouching, fallen casualty) × 4 angles + mirroring = 8 full facing directions, with dark silhouette outlining.
- **8 Environmental Props & 3 Weapon Viewmodels** (Kar98k / wz. 29, MP 38 / wz. 39 Mors, P08 Luger / Vis wz. 35).
- **12 Synthesized 22050 Hz Mono SFX** (200.7 KB total arena) mixed through a lock-free ring buffer into a **24-voice prioritized stereo mixer** with distance attenuation, automatic distant-gunfire low-pass substitution, stereo panning, pitch jitter, ambient urban hum, and soft rational limiting.

---

## 4. Scalable NPC Battlefield Simulation (`src/core/npc.c` & `src/core/map.c`)

- **Memory Layout**: Fixed-capacity **Structure-of-Arrays (SoA)** pool (`MAX_NPCS = 512`, zero per-frame allocations).
- **Shared BFS Flow-Field Navigation**: 5 precomputed distance/gradient fields (`96 × 96` map = 336m × 336m city) allow 512 combatants to navigate streets, courtyards, doorways, and flanking alleys in **O(1)** per NPC with zero pathfinding spikes.
- **Intrusive Spatial Hash Grid (`24 × 24`)**: Rebuilt in O(N) per tick for fast enemy target search, anti-congestion separation steering, and hitscan ray-vs-NPC tests.
- **Staggered LOD Tactical FSM**: Nearby NPCs (< 84m) think at 10 Hz; distant NPCs think at 4 Hz. States: `ADVANCE`, `DEFEND`, `ENGAGE`, `SEEK_COVER`, `IN_COVER` (with ballistic cover damage reduction), `RETREAT`, and `DEAD`.

---

## 5. Strategic HOI4 Integration Boundary (`src/core/config.c`)

Strategic configuration and reporting are isolated from simulation and rendering:
- **Input (`--config <file.json>`)**: Parses `battle_id`, `map`, `seed`, `player_side`, `attacker`/`defender` manpower, organisation, equipment, experience, supply, `weather`, `time_of_day`, and `fortification` — all directly driving spawned forces, weapon mix, marksmanship, fortification density, atmosphere, and reinforcements.
- **Output (`--result <file.json>`)**: Exports genuine simulation-derived outcomes (`winner`, `duration_seconds`, `objectives_captured`, casualties, equipment losses, remaining organisation, `player_survived`, kills, accuracy) upon battle completion.
