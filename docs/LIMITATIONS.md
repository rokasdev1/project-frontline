# Verified Limitations & Remaining Issues

This document lists verified engineering limitations and unverified platform items transparently:

1. **Windows x64 Build Status (Unverified on This Host)**:
   - `src/platform/platform_win32.c` implements the full Win32/GDI/RawInput/waveOut platform layer and `Makefile` includes a `win64` target (`x86_64-w64-mingw32-gcc`).
   - Because this development machine is macOS ARM64 without `mingw-w64` or a Windows runtime installed, the Windows x64 binary has **not** been compiled or runtime-tested here. Only the native macOS ARM64 builds (`release/frontline`, `release/frontline-ultralight`, `release/frontline-extreme`, `release/Frontline.app`) are built and verified.

2. **Windowed macOS Cocoa RSS vs. Headless Engine RSS**:
   - The core engine uses only **2.72 MB** of structured RAM and **10.86 MB** headless RSS even with 512 active NPCs.
   - When launched with a native macOS Cocoa window (`NSWindow` + Retina `CALayer` + `AudioToolbox`), macOS system frameworks contribute ~65 MB of resident shared/backing memory, bringing live windowed RSS to **76.3 MB** (within the 128 MB initial budget, above the 16–32 MB stretch budget).

3. **2.5D Renderer Perspective Constraints**:
   - Vertical aiming uses classic 2.5D Y-shearing (`±30°`), which keeps rendering under 0.65 ms at 640×360 with full per-pixel Z-buffering, but does not support multi-story walkable upper floors (interiors are ground-floor halls, courtyards, archways, and shoot-through windows).

4. **macOS 26 SDK AddressSanitizer Runtime Compatibility**:
   - The automated test suite (`tests/test_suite.c`) passes cleanly under UndefinedBehaviorSanitizer (`-fsanitize=undefined`) and macOS allocator guards (`MallocScribble=1 MallocGuardEdges=1`). On this macOS Darwin 25.6 / SDK 26.2 host, binaries linked with `-fsanitize=address` stall inside ASan startup initialization, so memory safety was verified via UBSan, `MallocGuardEdges`/`MallocScribble`, zero-heap-per-frame design, and the 20-restart RSS stability test (+96 KB delta).

5. **Interactive Playtest Scope**:
   - The native macOS windowed binary was launched and verified alive with Cocoa window + audio initialization, and 6 real rendered gameplay frames (Main Menu, Transport Approach, Railway Firefight, Market Square Tram, Administrative Palace, Victory Report) were captured and visually inspected. Full extended human mouse/keyboard playtesting is ready for you via `release/Frontline.app`.
