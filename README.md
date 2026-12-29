# Obsidian

Obsidian is a modern C++20, software-rendered 2.5D game engine inspired by classic BSP-based rendering technology. The approach is hybrid: proven rendering algorithms combined with a modern architecture.

M0 is project scaffolding: a window, a procedural test pattern in a CPU framebuffer, and presentation of that buffer. M1 adds an independent Resources library that reads little-endian IWAD and PWAD archives, a resource manager with last-match override, and the `obsidian-wadinfo` inspector. Lump contents, BSP traversal, gameplay, and later renderer work remain out of scope. The application is not wired to WAD files in this milestone.

## Architecture

```
obsidian (application)
    ├── RasterForge          CPU framebuffer, test pattern, hashing, PPM output
    ├── Resources            BinaryReader, WAD archives, resource manager
    └── Obsidian platform    SDL3 window, streaming texture, present, resize
```

**RasterForge** is a standalone static library. It has no SDL dependency and can be configured, built, and tested on its own:

```bash
cmake -S RasterForge -B build/rasterforge -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/rasterforge
ctest --test-dir build/rasterforge --output-on-failure
```

**Resources** (`Obsidian::Resources`) is a standalone static library. It has no SDL or RasterForge dependency and can be configured, built, and tested on its own, including `obsidian-wadinfo`:

```bash
cmake -S Resources -B build/resources -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/resources
ctest --test-dir build/resources --output-on-failure
./build/resources/bin/obsidian-wadinfo path/to/file.wad
```

**SDL3 is isolated in the platform layer.** Public headers under `include/`, `RasterForge/include/`, and `Resources/include/` contain no SDL types. SDL headers appear only in `src/Platform/*.cpp`. `ctest` runs `CheckNoSdlLeak` to enforce that boundary.

**Headless mode** never constructs the platform layer and never calls `SDL_Init`. It renders one frame and writes a binary PPM.

**Pixel format.** Every M0 framebuffer is `Rgba8888`: four bytes per pixel in memory order R, G, B, A. Pitch is measured in pixels and may be wider than the width. Hashing and PPM output walk only the visible `width × height` pixels, so padding cannot change the image or the hash. Creation fails for non-positive sizes, pitch smaller than width, arithmetic overflow, or a buffer larger than 1 GiB.

**Presentation.** The platform uploads the framebuffer to an SDL3 streaming texture with the buffer's pitch in bytes, draws with nearest-neighbour sampling, and letterboxes to preserve the framebuffer aspect ratio. Unused window area is cleared to black. The window is created resizable and with high-DPI pixel density. Present is skipped while the window is minimized or the render output size is zero. SDL failures throw with `SDL_GetError()`.

**Ownership.** Framebuffers, windows, renderers, and textures are RAII types. Copying is disabled. A moved-from `Framebuffer` is left empty: zero width, height, and pitch, and no pixel storage. Accessors on that empty buffer stay safe. `Platform` and `Window` are not movable, because SDL video lifetime is process-wide and must stay paired with one owner.

**WAD archives.** `Resources::WadArchive` loads a standard little-endian IWAD or PWAD from a filesystem path or an owned memory buffer. The 12-byte header, 16-byte directory entries, and 8-byte lump names are decoded with `Resources::BinaryReader`. Directory order is preserved, including duplicate names. Zero-length marker lumps are accepted and never dereference their stored offset. Lookups are ASCII case-insensitive; the last matching entry wins. Names longer than eight characters are rejected as `NameTooLong`. Failed loads report a `WadError` with an enum code, a byte offset, and a reason. Default limits are 256 MiB per archive and 1,000,000 directory entries.

**Resource manager.** `Resources::ResourceManager` holds an ordered list of immutable archives. Later archives override earlier ones, matching the original engine's load order. Indexed access still reaches every duplicate. A failed load leaves the manager unchanged.

**Lifetimes.** Lump byte views point into storage owned by the archive. Moving a `WadArchive` transfers that storage without relocating the bytes, so a view taken before the move remains valid and refers to the destination. A moved-from archive is empty and safe to query. `ResourceView` values stay valid until the manager is destroyed or assigned. Adding an archive or moving the manager does not invalidate existing views. A moved-from manager is empty.

**Inspector.** `obsidian-wadinfo <file.wad>` prints the archive type, size, and directory. Malformed files write a diagnostic with the reason and offset to stderr and exit nonzero. Lump names are escaped before printing.

**Minimized windows.** While the window is minimized the present path is skipped and the event loop waits for the next event with a short timeout, so the process does not busy-spin. Restore and quit still wake the loop. A `--frames` run counts those idle iterations toward the frame limit so a minimized window cannot hang the run. The idle counter is 64-bit and does not wrap in any practical run.

## Licensing and upstream source

Original Obsidian, RasterForge, and Resources code is licensed under **GPL-2.0-or-later**. Source, build, and workflow files carry `SPDX-License-Identifier: GPL-2.0-or-later` and `Copyright (C) 2026 Ervin Ashley`. The repository `LICENSE` file is the unmodified GNU General Public License, version 2.

M0 and M1 incorporate **no Doom or other upstream game source**. When later milestones do incorporate original Doom source, each derived file will keep the upstream copyright and permission notices, record the origin, and remain under the upstream license terms. Commercial game assets, including WAD files, are not part of this repository; `*.wad` is ignored in any capitalization. Tests build archive bytes in code.

SDL 3.4.22 is fetched at configure time and keeps its own zlib license. It is not vendored. Audio, joystick, haptic, camera, HIDAPI, and D-Bus are disabled for this milestone.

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

Warnings are strict on Obsidian, RasterForge, and Resources targets. CI also passes `-DOBSIDIAN_WARNINGS_AS_ERRORS=ON`. SDL is not built with those flags.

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

- RasterForge unit tests: invalid and overflowing dimensions, 1×1, odd sizes, pitch wider than width, fixed framebuffer hashes, PPM output, and Framebuffer move construction and assignment
- Resources unit tests: BinaryReader endianness, signs, seeking, and failed reads; WAD validation rows; resource-manager precedence, ownership, and lifetimes; inspector output and diagnostics; truncation and a seeded malformed-archive pass
- CLI parsing tests for empty, negative, trailing, and overflowing integers
- Headless application smoke (`obsidian --headless`)
- Present-path tests using SDL's dummy video driver and software renderer, checking exact colours, nearest-neighbour scaling, pitch padding, and letterboxing before `SDL_RenderPresent`
- A short dummy-driver `--frames` run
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
