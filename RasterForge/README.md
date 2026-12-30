# RasterForge

RasterForge is a C++20 CPU rasterization library. It owns a software framebuffer and the scalar kernels that write into it. It has no windowing, no GPU API, and no dependency on Obsidian's world, WAD, or gameplay systems, so another software-rendered project can use it on its own.

## Scope

RasterForge 0.1.0 provides:

- `Framebuffer`: an `Rgba8888` CPU colour buffer with optional pitch padding
- Indexed and RGBA operations: palette conversion, clipped blits, transparent blits, nearest-neighbour zoom
- Line drawing through `drawLine`
- Texture column, span, and masked-column kernels
- Visible-pixel hashing and binary PPM output
- A deterministic test pattern

The production kernels are portable scalar C++20. See [`docs/m8-optimization.md`](../docs/m8-optimization.md) in the Obsidian repository for the scalar-only design note, the kept wrap optimization, and the rejected fixed-point and SIMD experiments.

## API stability

RasterForge is version 0.1.0. The public headers may still change between 0.x minor versions. Patch releases of 0.1 keep the 0.1 API. `find_package(RasterForge 0.1)` uses CMake `SameMinorVersion` compatibility, so an installed 0.1.z package satisfies a 0.1 request and a 0.2 package does not.

Consumers can read the version from `<RasterForge/Version.h>`:

```cpp
#include <RasterForge/Version.h>

// RasterForge::kVersionMajor, kVersionMinor, kVersionPatch, kVersionString
```

## Build

Requirements: CMake 3.24 or newer, and a C++20 compiler.

Standalone, from this directory or from the Obsidian repository root:

```bash
cmake -S RasterForge -B build/rasterforge -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/rasterforge
ctest --test-dir build/rasterforge --output-on-failure
```

`RASTERFORGE_BUILD_TESTS` defaults to ON only when RasterForge is the top-level project. Pass `-DRASTERFORGE_BUILD_TESTS=ON` to build the tests from a parent project.

## Install

```bash
cmake -S RasterForge -B build/rasterforge -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/rasterforge
cmake --install build/rasterforge --prefix /usr/local
```

`RASTERFORGE_INSTALL` defaults to ON when RasterForge is the top-level project. The install provides the static library, the public headers, `RasterForgeConfig.cmake`, and `RasterForgeConfigVersion.cmake`. The exported target is `RasterForge::RasterForge`.

## Consume

After install:

```cmake
find_package(RasterForge 0.1 REQUIRED)
target_link_libraries(my_app PRIVATE RasterForge::RasterForge)
```

```bash
cmake -S examples/rasterforge-consumer -B build/rasterforge-consumer -DCMAKE_PREFIX_PATH=/usr/local
cmake --build build/rasterforge-consumer
```

From a parent project:

```cmake
add_subdirectory(RasterForge)
target_link_libraries(my_app PRIVATE RasterForge::RasterForge)
```

With FetchContent, point `SOURCE_SUBDIR` at the RasterForge tree if the archive also contains other projects:

```cmake
include(FetchContent)
FetchContent_Declare(RasterForge
    GIT_REPOSITORY https://github.com/Ridejock/Obsidian.git
    SOURCE_SUBDIR RasterForge)
FetchContent_MakeAvailable(RasterForge)
target_link_libraries(my_app PRIVATE RasterForge::RasterForge)
```

The in-tree alias is also `RasterForge::RasterForge`.

A tiny out-of-tree consumer lives in [`examples/rasterforge-consumer`](../examples/rasterforge-consumer). It creates a framebuffer, draws a line and a textured column, and prints a hash. That example uses only RasterForge.

## Licence

RasterForge is licensed under **GPL-2.0-or-later**. Source files carry `SPDX-License-Identifier: GPL-2.0-or-later` and `Copyright (C) 2026 Ervin Ashley`. The Obsidian repository `LICENSE` file is the GNU General Public License, version 2.
