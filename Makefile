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

release/frontline: $(CORE_SRCS) $(MAC_SRCS)
	@mkdir -p release
	$(CC) $(STD_CFLAGS) $(CORE_SRCS) $(MAC_SRCS) -o $@ $(MAC_FRAMEWORKS) $(MAC_STRIP_LDFLAGS)
	strip -x $@

ultralight: release/frontline-ultralight

release/frontline-ultralight: $(CORE_SRCS) $(MAC_SRCS)
	@mkdir -p release
	$(CC) $(UL_CFLAGS) $(CORE_SRCS) $(MAC_SRCS) -o $@ $(MAC_FRAMEWORKS) $(MAC_STRIP_LDFLAGS)
	strip $@

extreme: release/frontline-extreme

release/frontline-extreme: $(CORE_SRCS) $(MAC_SRCS)
	@mkdir -p release
	$(CC) $(EX_CFLAGS) $(CORE_SRCS) $(MAC_SRCS) -o $@ $(MAC_FRAMEWORKS) $(MAC_STRIP_LDFLAGS)
	strip $@

# Native double-clickable macOS ARM64 .app bundle
app: release/frontline
	@mkdir -p release/Frontline.app/Contents/MacOS
	cp release/frontline release/Frontline.app/Contents/MacOS/frontline
	printf '<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n<plist version="1.0"><dict>\n<key>CFBundleExecutable</key><string>frontline</string>\n<key>CFBundleIdentifier</key><string>com.frontline.citadel1939</string>\n<key>CFBundleName</key><string>Project Frontline</string>\n<key>CFBundleVersion</key><string>2.0</string>\n<key>NSHighResolutionCapable</key><true/>\n</dict></plist>\n' > release/Frontline.app/Contents/Info.plist

# Windows x64 cross-compile target (requires mingw-w64)
win64:
	@mkdir -p release
	x86_64-w64-mingw32-gcc -std=c11 -O3 -flto $(CORE_SRCS) $(WIN_SRCS) -o release/frontline-win64.exe -mwindows -lgdi32 -luser32 -lwinmm -lpsapi -lm -s

# Standalone Pure-C11 WebAssembly Build (full software 3D renderer + Nano Banana 3 atlas + 44s rock BGM!)
WASI_CC ?= /tmp/wasi-sdk/bin/clang
WEB_SRCS := \
	src/core/config.c src/core/map.c src/core/assets.c src/core/audio.c \
	src/core/weapon.c src/core/npc.c src/core/game.c src/core/mesh3d.c \
	src/core/render.c src/platform/platform_web.c

web: docs/frontline_v2.wasm

docs/frontline_v2.wasm: $(WEB_SRCS)
	$(WASI_CC) -std=c11 -O3 -flto -mexec-model=reactor $(WARN_FLAGS) $(WEB_SRCS) -o $@ -lm -Wl,--gc-sections -Wl,--strip-all

# Automated test suite (UBSan-clean + unit + 4 modes + loot chests + deterministic battle + leak check)
test: build/test_suite
	./build/test_suite

build/test_suite: $(CORE_SRCS) tests/test_platform_stub.c tests/test_suite.c
	@mkdir -p build
	$(CC) -std=c11 -O2 -g -fsanitize=undefined $(WARN_FLAGS) $(CORE_SRCS) tests/test_platform_stub.c tests/test_suite.c -o $@ -lm

clean:
	rm -rf build/* release/*
