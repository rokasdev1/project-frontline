# Current limits

The five indoor maps and solo mission loop replace the battlefield game. Guard behavior is compact: patrol, line-of-sight detection and shared alarm pursuit, without a full stealth simulation, individual hearing propagation or narrative scripting. Props are deliberately simple and materials repeat at retro resolution. Maps are single-layer grids with a stepped maintenance gallery; there is no general stacked-floor engine.

Low-end hardware is a design target, not a measured guarantee. Current validation covers local Apple Silicon macOS and the in-app WebGL2 browser, plus the WASM bridge in Node. Windows and actual older PCs have not been tested. Native software rendering has simpler lighting/prop presentation than WebGL. Performance numbers in the solo report are CPU measurements on this machine and exclude browser GPU/compositor costs.

The supplied texture sheets were curated into 40 material/prop tiles, eight per base. High-resolution source sheets are not runtime assets. Runtime textures intentionally lose detail to save bytes. No claim is made that this is the world's smallest game.

Legacy configuration fields and some unused engine helpers remain for source compatibility; the exposed game flow is solo infiltration only. Older architecture and optimization notes refer to the former battlefield version.
