# KILL AREA

An ultra-compact C11 retro FPS: one operative infiltrates five enclosed bases, sabotages three targets, and returns to insertion to extract. No blast doors, outdoor maps, friendly armies, reinforcement waves or multiplayer interface.

## Play

Open the web version through a local HTTP server serving `docs/`, or launch `release/Frontline.app` on Apple Silicon macOS. The web release archive contains just `index.html`, `world_mesh.js` and `frontline_v2.wasm`; it needs an HTTP server rather than a file URL.

WASD moves; mouse looks; left click fires; right click aims; R reloads; hold E sabotages; tap E loots; F uses the field medkit; G throws a grenade; M toggles the map; Q inspects; Escape pauses. Crouch reduces detection range. Death ends the mission; retry starts again.

## Five bases

- **Maintenance Bunker:** red bulkheads, tight concrete service passages and a taller turbine hall. Sabotage power, turbines and control.
- **Signals Headquarters:** peeling olive walls, a central spine and flanking communications rooms. Destroy intelligence, relay and transmitter.
- **Cold Storage:** tiled vaults, refrigeration banks and looping service passages. Disable coolant, stores and compressor.
- **Underground Rail Depot:** a covered freight hall with platforms, stationary wagon cover and side routes. Sabotage manifest, freight and charges.
- **Reactor Vault:** a machinery hall, pump rooms and containment core. Disable pumps, containment and core.

## Build and verify

```
make all             # macOS standard / ultralight / extreme / app
make web             # WASI SDK, configurable WASI_CC
make test            # UBSan gameplay / map / weapon tests
make test-web        # roof geometry and actual WASM bridge tests; Node required
make visual-preview  # test-only five-map browser controls
python3 tools/package_release.py
```

The executable embeds the textures and synthesizes its audio. Materials use 64×64, 16-color tiles; shared guard/weapon sprites retain 128×128 detail. Indices use a checked LZ stream, and WebAssembly uses size optimization, link-time optimization and dead-code stripping. The packer records source hashes in `art/manifest.json`. Regenerate art with `tools/import_indoor_atlas.py`; its default input is the supplied external graphics folder. The original JPEGs are development inputs and are not shipped.

See [the implementation and validation report](docs/SOLO_INFILTRATION.md) for measurements and limits. Older architecture/optimization documents describe the previous battlefield prototype.
