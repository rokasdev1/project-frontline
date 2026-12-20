# PROJECT FRONTLINE — Warsaw 1939
### Ultra-Compact WWII First-Person Combat Engine

**Project Frontline** is a standalone, zero-dependency C11 World War II tactical first-person shooter set during the **Battle of Warsaw (September 1939)**, engineered for maximum battlefield scale, responsiveness, and late-1990s retro atmosphere per byte and per CPU cycle.

---

## Key Highlights (Measured on Apple M4, macOS ARM64)

| Edition | Uncompressed Binary | Gzip-9 Size | External Assets | 128 NPCs @ 480x270 | 512 NPCs @ 480x270 |
|---|---:|---:|---:|---:|---:|
| **Standard Edition** (`release/frontline`) | **230.5 KB** | **99.5 KB** | **0 KB** (100% procedural) | **2,592 FPS** (0.39 ms) | **2,073 FPS** (0.48 ms) |
| **Ultra-Light Edition** (`release/frontline-ultralight`) | **149.9 KB** | **62.5 KB** | **0 KB** | — | — |
| **Extreme Engineering Edition** (`release/frontline-extreme`) | **117.7 KB** | **52.9 KB** | **0 KB** | **1,677 FPS** (0.60 ms) | — |

- **Zero external dependencies**: links only native OS frameworks (`Cocoa`, `QuartzCore`, `AudioToolbox` on macOS; `user32`, `gdi32`, `winmm`, `psapi` on Windows).
- **Startup + Procedural Asset Generation**: **~1.5 ms**.
- **Engine Memory**: **2.72 MB** struct footprint / **10.86 MB** headless RSS / **76.3 MB** live windowed Cocoa RSS.

---

## Quick Launch (macOS Apple Silicon)

Double-click **`release/Frontline.app`** in Finder, or run from a terminal:

```bash
./release/frontline
```

Launch with a custom HOI4-compatible battle configuration and result output:

```bash
./release/frontline --config scenarios/warsaw_1939.json --result battle_result.json
```

Run the deterministic benchmark:

```bash
./release/frontline --benchmark --seed 1939 --npc-count 128 --duration 10 --res med
```

---

## Building from Source

```bash
make all       # Builds Standard, Ultra-Light, Extreme editions + Frontline.app
make test      # Compiles & runs UBSan automated test suite
make clean     # Cleans build/ and release/
```

Windows x64 cross-compilation (requires `x86_64-w64-mingw32-gcc`):

```bash
make win64
```

---

## Documentation

- [Technical Architecture](docs/ARCHITECTURE.md)
- [Optimization & Benchmark Report](docs/OPTIMIZATION.md)
- [Player Manual](docs/MANUAL.md)
- [Verified Limitations & Remaining Issues](docs/LIMITATIONS.md)
- Gameplay screenshots in `docs/` (`01_main_menu.png` through `06_victory_report.png`)
