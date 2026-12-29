# Obsidian

Obsidian is a modern C++20, software-rendered 2.5D game engine inspired by classic BSP-based rendering technology. The approach is hybrid: proven rendering algorithms combined with a modern architecture.

M0 is project scaffolding only. It opens a window, draws a procedural test pattern into a CPU framebuffer, and presents that buffer. WAD parsing, BSP traversal, gameplay, and later renderer work are out of scope.

## Architecture

```
obsidian (application)
    ├── RasterForge          CPU framebuffer, test pattern, hashing, PPM output
    └── Obsidian platform    SDL3 window, streaming texture, present, resize
```

**RasterForge** is a standalone static library. It has no SDL dependency and can be configured, built, and tested on its own:

```bash
cmake -S RasterForge -B build/rasterforge -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/rasterforge
ctest --test-dir build/rasterforge --output-on-failure
```

**SDL3 is isolated in the platform layer.** Public headers under `include/` and `RasterForge/include/` contain no SDL types. SDL headers appear only in `src/Platform/*.cpp`. `ctest` runs `CheckNoSdlLeak` to enforce that boundary.

**Headless mode** never constructs the platform layer and never calls `SDL_Init`. It renders one frame and writes a binary PPM.

**Pixel format.** Every M0 framebuffer is `Rgba8888`: four bytes per pixel in memory order R, G, B, A. Pitch is measured in pixels and may be wider than the width. Hashing and PPM output walk only the visible `width × height` pixels, so padding cannot change the image or the hash. Creation fails for non-positive sizes, pitch smaller than width, arithmetic overflow, or a buffer larger than 1 GiB.

**Presentation.** The platform uploads the framebuffer to an SDL3 streaming texture with the buffer's pitch in bytes, draws with nearest-neighbour sampling, and letterboxes to preserve the framebuffer aspect ratio. Unused window area is cleared to black. The window is created resizable and with high-DPI pixel density. Present is skipped while the window is minimized or the render output size is zero. SDL failures throw with `SDL_GetError()`.

**Ownership.** Framebuffers, windows, renderers, and textures are RAII types. Copying is disabled; moves are allowed where the underlying handle can move.

## Licensing and upstream source

The repository `LICENSE` file is the GNU General Public License, version 2. The original README described the project as “Licensed under GPL-2.0.” Whether Obsidian is **GPL-2.0-only** or **GPL-2.0-or-later** is not stated by a project copyright notice. That choice is left to the owner.

M0 incorporates **no Doom or other upstream game source**. When later milestones do incorporate original Doom source, each derived file will keep the upstream copyright and permission notices, record the origin, and remain under a GPL-2.0-compatible license. Commercial game assets, including WAD files, are not part of this repository; `*.wad` is ignored in any capitalization.

SDL 3.4.22 is fetched at configure time (zlib license). It is not vendored. Audio, joystick, haptic, camera, HIDAPI, and D-Bus are disabled for this milestone.

## Requirements

- CMake 3.24 or newer
- A C++20 compiler: MSVC, GCC, Clang, or Apple Clang
- Ninja (used by the presets)
- On Linux, the usual SDL3 build packages: X11, Wayland, xkbcommon, and related development headers

SDL3 is downloaded by CMake. Pin: release **3.4.22**, tarball SHA-256 `60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427`, git commit `4efb4a0d95e8187a77f2574d197e6843e483c5bf`.

## Build

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Other presets: `release`, `debug-asan-ubsan`, `debug-tsan`.

Warnings are strict on Obsidian and RasterForge targets. CI also passes `-DOBSIDIAN_WARNINGS_AS_ERRORS=ON`. SDL is not built with those flags.

### Run

Windowed test pattern (Escape or close the window to quit):

```bash
./build/debug/bin/obsidian
```

Headless frame, no display and no SDL video init:

```bash
./build/debug/bin/obsidian --headless --width 320 --height 200 --output frame.ppm
```

Useful options: `--pitch N`, `--window-width N`, `--window-height N`, `--frames N`.

Default framebuffer size is 320×200. Default window size is 960×600.

## Tests

`ctest` runs:

- RasterForge unit tests: invalid and overflowing dimensions, 1×1, odd sizes, pitch wider than width, fixed framebuffer hashes, PPM output
- Headless application smoke (`obsidian --headless`)
- Present-path tests using SDL's dummy video driver and software renderer
- The SDL isolation check

Deterministic hashes use integer math and FNV-1a 64 over the visible RGBA bytes plus width, height, and format.

## CI

GitHub Actions builds and tests:

| Job | What it runs |
| --- | --- |
| `linux-gcc` | Linux, GCC |
| `linux-clang` | Linux, Clang |
| `windows-msvc` | Windows, MSVC |
| `macos-appleclang` | macOS, Apple Clang |
| `linux-asan-ubsan` | Linux, Clang, ASan + UBSan |
| `linux-tsan` | Linux, Clang, ThreadSanitizer |

M0 has no threads. The TSan job still runs the existing tests.
