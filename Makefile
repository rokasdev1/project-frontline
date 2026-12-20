CC := clang
CORE_SRCS := \
	src/core/config.c \
	src/core/map.c \
	src/core/assets.c \
	src/core/audio.c \
	src/core/weapon.c \
	src/core/npc.c \
	src/core/game.c \
	src/core/mesh3d.c \
	src/core/render.c \
	src/core/bench.c

CORE_HEADERS := $(wildcard src/core/*.h) src/platform/platform.h

MAC_SRCS := src/platform/platform_macos.m src/main.c
WIN_SRCS := src/platform/platform_win32.c src/main.c

WARN_FLAGS := -Wall -Wextra -Wshadow -Wno-unused-function
STD_CFLAGS := -std=c11 -O3 -flto $(WARN_FLAGS)
UL_CFLAGS  := -std=c11 -Os -flto -fvisibility=hidden -fno-unwind-tables -fno-asynchronous-unwind-tables $(WARN_FLAGS)
EX_CFLAGS  := -std=c11 -Oz -flto -fvisibility=hidden -fno-unwind-tables -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -DNDEBUG -DFRONTLINE_EXTREME $(WARN_FLAGS)

MAC_FRAMEWORKS := -framework Cocoa -framework QuartzCore -framework AudioToolbox -lm
MAC_STRIP_LDFLAGS := -Wl,-dead_strip

.PHONY: all standard ultralight extreme app web test clean

all: standard ultralight extreme app

standard: release/frontline

release/frontline: $(CORE_SRCS) $(MAC_SRCS) $(CORE_HEADERS)
	@mkdir -p release
	$(CC) $(STD_CFLAGS) $(CORE_SRCS) $(MAC_SRCS) -o $@ $(MAC_FRAMEWORKS) $(MAC_STRIP_LDFLAGS)
	strip -x $@

ultralight: release/frontline-ultralight

release/frontline-ultralight: $(CORE_SRCS) $(MAC_SRCS) $(CORE_HEADERS)
	@mkdir -p release
	$(CC) $(UL_CFLAGS) $(CORE_SRCS) $(MAC_SRCS) -o $@ $(MAC_FRAMEWORKS) $(MAC_STRIP_LDFLAGS)
	strip $@

extreme: release/frontline-extreme

release/frontline-extreme: $(CORE_SRCS) $(MAC_SRCS) $(CORE_HEADERS)
	@mkdir -p release
	$(CC) $(EX_CFLAGS) $(CORE_SRCS) $(MAC_SRCS) -o $@ $(MAC_FRAMEWORKS) $(MAC_STRIP_LDFLAGS)
	strip $@

# Native double-clickable macOS ARM64 .app bundle
app: release/frontline
	@mkdir -p release/Frontline.app/Contents/MacOS
	cp release/frontline release/Frontline.app/Contents/MacOS/frontline
	printf '<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n<plist version="1.0"><dict>\n<key>CFBundleExecutable</key><string>frontline</string>\n<key>CFBundleIdentifier</key><string>com.frontline.citadel1939</string>\n<key>CFBundleName</key><string>KILL AREA</string>\n<key>CFBundleVersion</key><string>2.0</string>\n<key>NSHighResolutionCapable</key><true/>\n</dict></plist>\n' > release/Frontline.app/Contents/Info.plist

# Windows x64 cross-compile target (requires mingw-w64)
win64:
	@mkdir -p release
	x86_64-w64-mingw32-gcc -std=c11 -O3 -flto $(CORE_SRCS) $(WIN_SRCS) -o release/frontline-win64.exe -mwindows -lgdi32 -luser32 -lwinmm -lpsapi -lm -s

# Standalone Pure-C11 WebAssembly Build (software renderer, packed atlas and synthesized audio)
WASI_CC ?= /tmp/wasi-sdk/bin/clang
WEB_SRCS := \
	src/core/config.c src/core/map.c src/core/assets.c src/core/audio.c \
	src/core/weapon.c src/core/npc.c src/core/game.c src/core/mesh3d.c \
	src/core/render.c src/platform/platform_web.c

web: docs/frontline_v2.wasm

docs/frontline_v2.wasm: $(WEB_SRCS) $(CORE_HEADERS)
	$(WASI_CC) -std=c11 -Oz -flto -ffunction-sections -fdata-sections -mexec-model=reactor $(WARN_FLAGS) $(WEB_SRCS) -o $@ -lm -Wl,--gc-sections -Wl,--strip-all

# Automated test suite (UBSan + indoor maps, mission loop, guards and weapon clearance)
test: build/test_suite
	./build/test_suite

build/test_suite: $(CORE_SRCS) tests/test_platform_stub.c tests/test_suite.c $(CORE_HEADERS)
	@mkdir -p build
	$(CC) -std=c11 -O2 -g -fsanitize=undefined $(WARN_FLAGS) $(CORE_SRCS) tests/test_platform_stub.c tests/test_suite.c -o $@ -lm

clean:
	rm -rf build/* release/*

# Development-only web checks and deterministic browser scenes (not shipped).
.PHONY: test-web visual-preview
test-web: web
	node tests/test_world_mesh.js
	node tests/test_web_bridge.js

visual-preview: build/qa.wasm build/qa.html

build/qa.wasm: $(WEB_SRCS) $(CORE_HEADERS) tests/web_visual.c
	@mkdir -p build
	$(WASI_CC) -std=c11 -Oz -flto -ffunction-sections -fdata-sections -mexec-model=reactor $(WARN_FLAGS) $(filter-out src/platform/platform_web.c,$(WEB_SRCS)) tests/web_visual.c -o $@ -lm -Wl,--gc-sections -Wl,--strip-all

build/qa.html: docs/index.html docs/world_mesh.js tests/build_visual_preview.py
	@mkdir -p build
	python3 tests/build_visual_preview.py

.PHONY: package
package: web
	python3 tools/package_release.py
