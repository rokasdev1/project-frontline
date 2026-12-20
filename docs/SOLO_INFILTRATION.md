# Solo infiltration implementation — 20 December 2026

The local Antigravity checkout now contains five fully indoor bases: Maintenance, Signals, Cold Storage, Rail Depot and Reactor. Maintenance preserves its authored service corridors/turbine hall; four new room graphs provide side routes, loops and different cover. All blast-door placement and rendering have been removed from the playable maps. Outdoor generators, browser multiplayer controls, remote actors, reinforcement armies, vehicles and battlefield presentation were removed from the game flow.

Each mission has one operative, a finite guard force, three hold-to-sabotage targets and extraction at insertion. Guards patrol and react to visibility and shared alarms. Gunfire and sabotage alert security; crouching reduces detection distance. Death ends the attempt. The HUD, menus and instructions now reflect infiltration. Geometry remains enclosed, and the previous height-correct ballistics and lowered weapon presentation remain in place.

## Art and compression

All ten supplied sheets contribute to a curated 40-tile selection: eight material/prop tiles per base. Materials are downsampled to 64×64 and quantized to 16 RGB565 colors. Shared weapon/guard art remains 128×128. Offline source hashes and tile choices are recorded in `art/manifest.json`; source images do not ship.

The 540,672-byte texture-index stream compresses to 171,579 bytes through LZ backreferences. Startup expands materials into the existing texture arena and releases its scratch allocation. The giant recorded soundtrack was replaced with synthesized ambient audio. Unused outdoor/friendly/bomber art is zeroed in the shipped atlas. WebAssembly uses -Oz, LTO, section collection and symbol stripping. The web distribution is only three files and has no CDN/font/asset downloads. Gzip and ZIP release outputs are round-trip verified.

The former outdoor browser implementation, old screenshots, recorded music header and unused hero artwork were moved to the local `output/kill-area-solo/retired` backup. A complete pre-change snapshot also exists at `output/kill-area-solo/before-solo.tar.gz` in the user's ChatGPT workspace. Existing unrelated changes were preserved; nothing was pushed or merged.

## Validation

- UBSan suite: five maps across three seeds; every cell indoors; zero doors/vehicles; three reachable targets; lone-player enemy-only roster; hold/release sabotage; extraction; death/retry; no reinforcements; finite guard movement; firing alarms; height-correct torso/head hits; 84 weapon/aim/fire/resolution poses; generated audio; five native render smoke frames.
- Roof mesh: 11,664 panels, 112 transition faces and 192 upward enclosure rays.
- Actual production WASM bridge: startup, play, finite mesh/buffers, low-resolution framebuffer and focus-loss pause. About 0.12 ms median / 0.21 ms P95 for CPU simulation, HUD and bridge in Node; GPU work excluded.
- Browser: inspected all five maps in WebGL2; minigun and rocket aim clearance; firing; software fallback; real production menu and mission launch. Visual checks caught and removed the old loot particle fountain and a stale multiplayer keyboard-handler reference.
- macOS standard, ultralight, extreme and application builds succeeded. Windows was not built or tested.

Local Apple Silicon headless software benchmark, 480×270, five simulated seconds: Maintenance/30 guards averaged 0.810 ms per frame (P95 0.999 ms); Reactor/64 guards averaged 1.085 ms (P95 1.352 ms). Audio averaged 0.008 ms. RSS was about 19 MB. These CPU benchmarks do not predict frame rates on old PCs or include browser GPU/compositor costs.

Release byte counts and SHA256 hashes are in `release/size-report.json`. The game module is about 335 KiB versus 1,769,027 bytes in the pre-solo local build (about 81% smaller). The complete three-file web ZIP is about 235 KiB. Native binaries are approximately 473 KiB standard, 376 KiB ultralight and 344 KiB extreme.

## Limits

Guard behavior is deliberately compact, with shared alarm pursuit rather than a full stealth simulation. The grid engine has limited vertical layering. Native software rendering has simpler lighting/props than WebGL. Retro resolution, repeating materials and simple geometry are intentional size/performance tradeoffs. Actual potato hardware, Windows, and long player-led playthroughs remain unverified. Older architecture/optimization files describe the retired battlefield version.
