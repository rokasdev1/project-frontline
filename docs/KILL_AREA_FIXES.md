# KILL AREA local repair handoff — 20 December 2026

## Checkout and preservation

Working checkout: `/Users/rokas/.gemini/antigravity/scratch/project-frontline`.
Remote: https://github.com/rokasdev1/project-frontline . Local HEAD and remote main were both `f00c5b4495cc0d9c770351165ed019345b432e57` when checked. The newer KILL AREA bunker, textures, music, logo, menu and gameplay work was uncommitted. No reset, stash, checkout, commit, push or merge was performed.

The complete starting tree (excluding .git) is backed up as `before-fixes.tar.gz` in `/Users/rokas/Documents/ChatGPT/Rokas 3/output/kill-area/`. `before-fixes.patch` records the starting tracked diff. `changes-from-start.patch` contains this repair's text changes relative to that starting tree; do not blindly apply it over the already-updated checkout. Atlas, BGM, logo and background were retained byte-for-byte.

## Recording review and repairs

Reviewed the 78.017-second, 1254x758, 60 FPS recording recovered from the original chat attachment. The recording has no audio track. Distributed samples cover the entire clip, with closer 1 FPS inspection of the 12–17s weapon/loot section and 30–38s hall section.

| Evidence / issue | Repair |
| --- | --- |
| 6–20s and 53–67s: weapons and flashes occupy the aiming area | Reduced viewport-relative scale; keep artwork below the sight line in hip/ADS poses; stable union of idle/fire sprite bounds prevents scale pumping; retain hand anchoring, bob/reload/switch/inspect. Blend muzzle flashes correctly in software. |
| 32–40s: sky showing through hall walls/ceiling | Independent ceiling coverage above short solid machinery, full-height seals at the 4.125m hall / 2.375m corridor transition. Avoid duplicate coplanar caps. Software ceiling pass uses the same elevations and transition seals. |
| 12–14s, 33–35s: giant bright streaks | Replace long, thick horizontal tracer boxes with short, thin moving streaks aligned to the actual 3D shot, suppressing streaks extremely close to the camera. |
| 33–36s: unsupported black bars crossing hall | Remove center-span floating railings; keep gallery edge rails with supports and leave ground-level approaches clear. |
| Doors protrude through low ceilings; doorway can be bypassed along corridor edge; shots pass through shut doors | Retract the visible panel into the header; size panels and collision across every corridor lane; closed doors block LOS, bullets and movement while remaining in the AI navigation graph; remove radial player push that could push into adjacent walls. E refreshes open hold. Auto-open remains. |
| 13s: nearby crates appear black | Give opaque props the room point lights and a readable night ambient level, retaining the existing textures and single instanced draw. |
| 26s / 60s: outdoor convoy and artillery in bunker | Reject convoy, Stuka, overhead aircraft, artillery and parachute supply drops underground. Blocked call-ins retain points and cooldown. Keep infantry boss events. Suppress indoor rain overlay and outdoor night embers. |
| Code inspection: torso hits commonly counted as headshots; elevation ignored | Use shooter eye height, target feet height and actual pitch in NPC hit tests. Match standing/crouched/bomber sprite height and require a head-height intersection for headshots. Tracer endpoints follow shot pitch. |
| Header/atlas edits can leave stale builds | Add core header dependencies to native, test and WASM targets. Add reproducible web checks and isolated visual preview targets. |
| Bunker inaccessible through explicit CLI map selection | Accept `--map bunker`, `fortress`, or `kill-area`, including configuration map aliases. |

## Verification

- `make test`: all 9 groups pass with UBSan, including existing modes, weapons, loot, vehicles, destruction, weather, audio and boss checks.
- Added regression checks for all seven weapons across hip/ADS, idle/fire and three resolutions (84 poses), torso/head/elevation hits, closed/open door bullet/LOS/collision behavior, full corridor door width, roof elevations, blocked call-in resources and a 600-tick automatic door traversal without entering solid cells.
- `make test-web`: passes. Synthetic enclosure coverage checks 11,664 panels, 112 transition faces and 192 upward rays. A separate real WASM bridge test boots the production binary, starts play, builds finite map geometry, verifies buffer limits and checks focus-loss pause.
- `make all web`: standard, ultralight, extreme, macOS app and WASM rebuilt.
- Browser checks: production menu/start/pause, deterministic hall, raised gallery, heavy weapons, room materials and WebGL/software switch. No captured browser warning/error logs during these checks. Screenshot `webgl-hall.jpg` is a deterministic fixture with NPCs disabled; the high ticket counters belong only to that fixture.
- Native/software hall rendered to `native-hall.png`.
- `git diff --check`: clean.

The installed Apple sanitizer toolchain emits “input verification failed” linker warnings for some objects. Compilation exits successfully and the UBSan test process reports no runtime errors. Node labels WASI experimental. These warnings were not hidden.

## Size and performance

No runtime dependencies or new raster assets were introduced. Existing atlas/music assets were preserved.

| Measurement | Before | After |
| --- | ---: | ---: |
| WASM bytes | 1,765,179 | 1,769,027 (+3,848; 0.22%) |
| WASM gzip-9 bytes | see backup | 966,931 |
| Standard native bytes | see backup | 1,738,856 |
| Ultralight native bytes | see backup | 1,557,160 |
| Extreme native bytes | see backup | 1,326,480 |
| Native 800x450 / 64 NPCs, 600 frames, average | 3.056ms (327 FPS) | 3.592ms (278 FPS) |
| Native same run, p95 | 3.463ms | 4.185ms |
| Native RSS | 21.73MB | 21.75MB |

The corrected software ceilings/doors add about 0.54ms average in this benchmark; performance is still comfortably above 60 FPS on this machine. Combat changes mean final casualties differ, so this is representative rather than instruction-for-instruction equivalence. Web CPU simulation/HUD/bridge median was 0.41ms, p95 0.69ms in the final check. These web timings exclude GPU work and are not an end-to-end GPU FPS claim. The world mesh is built on map revision, not every frame: 110,514 vertices / 5.30MB, about 29ms in the final Node measurement.

## Run / continue in Gemini

From the checkout:

```sh
make test test-web
make all web
python3 -m http.server 8765 --bind 127.0.0.1 --directory docs
```

Open http://127.0.0.1:8765/ . The browser preview was left paused. Native app: `release/Frontline.app` (the existing legacy bundle name is retained).

For deterministic visual scenes:

```sh
make visual-preview
python3 -m http.server 8766 --bind 127.0.0.1
```

Open http://127.0.0.1:8766/build/qa.html . Test controls compile through `tests/web_visual.c`; they are absent from production WASM. `docs/world_mesh.js` is now required alongside `docs/index.html` when hosting the game.

## Limits and remaining review

This fixes the reproduced issues and the related defects listed above; it is not a guarantee of zero bugs. Browser verification used deterministic scenes plus production start/pause, not a complete human-played campaign. Raw pointer-lock mouse aiming, audible playback, multiplayer/WebRTC, Windows builds, every seed and prolonged matches remain unverified. Software/native rendering still has simpler environmental prop art than WebGL (the new turbine/ladder/hanging-lamp sprite treatment is WebGL-specific). The engine still uses a height-field world and conservative 2D wall LOS, so this pass does not add stacked walkable rooms or fully volumetric ballistics. The original README size/performance claims describe a much older procedural build and should not be used for the current asset-heavy game.
