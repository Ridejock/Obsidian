# Obsidian

Obsidian v0.1.0 is the rendering foundation. It is a modern C++20, software-rendered 2.5D game engine inspired by classic BSP-based rendering technology. The approach is hybrid: proven rendering algorithms combined with a modern architecture.

The libraries load locally supplied WAD archives, decode indexed graphics and classic maps, and draw a first-person textured view with walls, planes, sky, masked surfaces, and sprites. This branch adds M14 inventory, pickups and projectiles: weapon ownership, shared ammunition, trigger pickups, swept projectile collision, and a synthetic arsenal arena. Audio remains out of scope. Commercial WADs are not included and must be supplied by the user. The per-milestone history is in [CHANGELOG.md](CHANGELOG.md).

## Architecture

```
obsidian (application)
    ├── RasterForge          CPU framebuffer, indexed blits, columns, spans, lines, hashing, PPM output
    ├── Resources            BinaryReader, WAD archives, resource manager
    ├── Graphics             Palettes, colormaps, flats, patches, wall textures
    ├── Map                  Classic map geometry, BSP tree, traversal
    ├── View                 Camera, world-to-camera transform, projection, near clip
    ├── Render               BSP wall projection, visplanes, sky, visibility, lighting
    ├── Simulation           Fixed ticks, player state, movement, collision, and sector movers
    └── Obsidian platform    SDL3 window, streaming texture, present, resize

obsidian-wadview             Graphical resource viewer
obsidian-mapview             Top-down, wireframe, and textured map viewer
```

**RasterForge** is a standalone static library. It has no SDL dependency and can be configured, built, tested, installed, and consumed without Obsidian's world, WAD, or gameplay systems. See [RasterForge/README.md](RasterForge/README.md).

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

**Graphics** (`Obsidian::Graphics`) is a standalone static library. It depends on Resources and has no SDL or RasterForge dependency:

```bash
cmake -S Graphics -B build/graphics -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/graphics
ctest --test-dir build/graphics --output-on-failure
```

**Map** (`Obsidian::Map`) is a standalone static library. It depends on Resources and has no SDL, RasterForge, Graphics, or View dependency:

```bash
cmake -S Map -B build/map -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/map
ctest --test-dir build/map --output-on-failure
```

**View** (`Obsidian::View`) is a standalone static library. It has no SDL, RasterForge, Resources, Graphics, Map, or WAD-parsing dependency, so M5 can reuse the camera and projection math on its own:

```bash
cmake -S View -B build/view -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/view
ctest --test-dir build/view --output-on-failure
```

**Render** (`Obsidian::Render`) is a standalone static library. It depends on Map, Graphics, View, and RasterForge. It does not parse WAD data and has no SDL dependency:

```bash
cmake -S Render -B build/render -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/render
ctest --test-dir build/render --output-on-failure
```

**Simulation** (`Obsidian::Simulation`) is a standalone static library. It has no SDL, RasterForge, Resources, Graphics, Map, View, Render, or JSON dependency, so movement, collision, interactive sector motion, entities, combat, and AI can be tested headless. The static map stays immutable. Dynamic floor and ceiling heights live in `Simulation::World` and are published as a read-only snapshot each tick. Entity, weapon and AI definitions are plain C++ structs. See `docs/m10-interactive-world.md`, `docs/m11-entities.md`, `docs/m12-combat.md`, `docs/m13-ai.md`, and `docs/m14-inventory-projectiles.md`.

**Content** (`Obsidian::Content`) loads versioned entity definitions. JSON parsing stays in the `.cpp` files. Public headers contain no JSON types.

```bash
cmake -S Simulation -B build/simulation -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/simulation
ctest --test-dir build/simulation --output-on-failure
```

**SDL3 is isolated in the platform layer.** Public headers under `include/`, `RasterForge/include/`, `Resources/include/`, `Graphics/include/`, `Map/include/`, `View/include/`, `Render/include/`, and `Simulation/include/` contain no SDL types. SDL headers appear only in `src/Platform/*.cpp`. `ctest` runs `CheckNoSdlLeak` to enforce that boundary.

**Headless mode** never constructs the platform layer and never calls `SDL_Init`. It renders one frame and writes a binary PPM.

**Pixel format.** Every framebuffer is `Rgba8888`: four bytes per pixel in memory order R, G, B, A. Pitch is measured in pixels and may be wider than the width. Hashing and PPM output walk only the visible `width × height` pixels, so padding cannot change the image or the hash. Creation fails for non-positive sizes, pitch smaller than width, arithmetic overflow, or a buffer larger than 1 GiB.

**Indexed pixels.** PLAYPAL, COLORMAP, flats, patches, and composed wall textures stay indexed. Conversion to 32-bit colour happens only when drawing. Transparency is a coverage bit, not a reserved palette index; every index from 0 to 255 is a valid colour.

**Presentation.** The platform uploads the framebuffer to an SDL3 streaming texture with the buffer's pitch in bytes, draws with nearest-neighbour sampling, and letterboxes to preserve the framebuffer aspect ratio. Unused window area is cleared to black. The window is created resizable and with high-DPI pixel density. Present is skipped while the window is minimized or the render output size is zero. SDL failures throw with `SDL_GetError()`.

**Ownership.** Framebuffers, windows, renderers, and textures are RAII types. Copying is disabled. A moved-from `Framebuffer` is left empty: zero width, height, and pitch, and no pixel storage. Accessors on that empty buffer stay safe. `Platform` and `Window` are not movable, because SDL video lifetime is process-wide and must stay paired with one owner.

**WAD archives.** `Resources::WadArchive` loads a standard little-endian IWAD or PWAD from a filesystem path or an owned memory buffer. The 12-byte header, 16-byte directory entries, and 8-byte lump names are decoded with `Resources::BinaryReader`. Directory order is preserved, including duplicate names. Zero-length marker lumps are accepted and never dereference their stored offset. Lookups are ASCII case-insensitive; the last matching entry wins. Names longer than eight characters are rejected as `NameTooLong`. Failed loads report a `WadError` with an enum code, a byte offset, and a reason. Default limits are 256 MiB per archive and 1,000,000 directory entries.

**Resource manager.** `Resources::ResourceManager` holds an ordered list of immutable archives. Later archives override earlier ones, matching the original engine's load order. Indexed access still reaches every duplicate. A failed load leaves the manager unchanged.

**Graphics catalog.** `Graphics::Catalog` decodes PLAYPAL, COLORMAP, flats, patches, PNAMES, TEXTURE1, and optional TEXTURE2. PLAYPAL, COLORMAP, PNAMES, and the TEXTURE lumps use M1 last-match lookup. Flats are collected from `F_START`/`F_END` ranges, including nested `F1_START` markers and PWAD `FF_START`/`FF_END` markers. Patches used for browsing are collected from the matching `P_` / `PP_` / `P1_` ranges. Sprite patches are collected from `S_START`/`S_END` ranges, including nested `SS_` markers. Later archives override earlier flats, patches, and sprite patches of the same name. A lump that shares a name with a resource in another category does not replace it, because flats and patches are identified by marker range.

**Duplicate wall textures.** Lookup searches TEXTURE1 and then TEXTURE2. The first successfully decoded declaration of a name wins. A malformed definition does not reserve its name, so a later valid duplicate may load. Later duplicates of a loaded name are diagnosed and ignored. This is intentional and differs from M1's last-matching-lump rule.

**Texture lump errors.** A bad individual TEXTURE1 or TEXTURE2 definition is diagnosed with the lump name, entry index, and texture name when readable. Other definitions in that lump still load. An unusable count or offset table rejects the whole lump.

**Aggregate limits.** Defaults cap decoded patch storage at 512 MiB and composed-texture storage at 512 MiB. Those budgets sit above classic IWADs and large PWADs, and they are checked before allocation. A resource that would exceed the remaining budget is diagnosed and skipped.

**Patch composition.** PNAMES entries are resolved against the patch catalog first, then by M1 last-match lump lookup so marker-less archives still compose. Missing or malformed patches are diagnosed on the affected texture. The rest of the catalog still loads. Composed textures are stored column-major and keep a coverage mask for pixels that no patch wrote.

**Malformed graphics.** Truncated lumps, invalid patch offsets, posts that run past the image, integer overflow, and allocation-limit breaches are rejected. One bad resource becomes a diagnostic; the viewer stays open.

**Map groups.** A classic map is a marker lump followed by recognised map lumps in the same archive. Markers include `ExMy`, `MAPxx`, and other names identified by the lumps that follow them. `VERTEXES`, `LINEDEFS`, `SIDEDEFS`, and `SECTORS` are read only from that group, never by a global name lookup. When several archives contain the same map name, the last archive's whole group wins. Hexen maps (`BEHAVIOR` or 16-byte linedefs) and UDMF maps (`TEXTMAP`) are reported as unsupported.

**Map records.** Classic layouts are little-endian: `VERTEXES` 4 bytes, `LINEDEFS` 14 bytes, `SIDEDEFS` 30 bytes, `SECTORS` 26 bytes, `SEGS` 12 bytes, `SSECTORS` 4 bytes, `NODES` 28 bytes, `THINGS` 10 bytes. Sidedef index `0xFFFF` means no side. Flags, specials, tags, texture names, offsets, heights, and light are preserved. Seg vertex and linedef indices, subsector counts, and node children are decoded as unsigned 16-bit values; coordinates, deltas, bounding boxes, seg angles, and offsets are signed. Node child bit `0x8000` marks a subsector. Each child is stored as an explicit node-or-subsector value.

**Map diagnostics.** A missing or duplicate required lump, a size that is not a multiple of the record size, an unsupported format, or a configured limit makes that map unusable. Out-of-range references, a missing front side, a zero-length linedef, and a two-sided flag that disagrees with the sides present are warnings; the map can still be shown. Every diagnostic names the map, lump, and record index. One bad map does not stop the others from loading.

**BSP status.** Geometry usability and BSP usability are separate. Missing, duplicate, truncated, or malformed `SEGS`, `SSECTORS`, or `NODES`, an invalid child reference, a cycle, a shared child, or an invalid subsector seg range disables BSP features and leaves the top-down viewer working. Unreachable nodes or subsectors, a zero-length partition, an inverted bounding box, a seg that lacks the linedef side selected by its direction, and segs that disagree on a subsector's sector are warnings. `THINGS` problems affect neither geometry nor BSP. Extended node lumps such as `ZNODES` disable BSP. A map with no nodes is valid when it has exactly one subsector.

**Point on side.** The cross product `dx * (y - node.y) - dy * (x - node.x)` is negative on the right/front side (child 0) and positive on the left/back side (child 1). Exact ties follow the classic engine: a vertical partition (`dx == 0`) chooses child 1 when `dy > 0`, otherwise child 0; a horizontal partition (`dy == 0`) chooses child 1 when `dx < 0`, otherwise child 0; any other partition chooses child 1. A zero-length partition is reported and is not evaluated.

**Traversal.** The walk starts at the last node, the classic root, and uses an explicit stack. It visits the camera-facing child first, then the opposite child, and records every reachable subsector. Storage is reused between frames. The walk never follows an invalid reference and always terminates. Bounding-box and occlusion culling are deferred.

**Camera and projection.** `View::Camera` stores position, yaw in degrees (0 east, counter-clockwise positive), horizontal field of view, and near plane. Movement is independent of SDL. The first player-1 start (thing type 1) sets `x`, `y`, and yaw; `z` is that sector's floor plus a configurable eye height, default 41. If no start exists, the camera sits at the centre of the vertex bounds, facing east, at the first sector's floor plus the eye height, or 41 when the map has no sectors. Focal length is `(width / 2) / tan(horizontalFov / 2)` and is used for both axes, assuming square pixels. Classic 4:3 pixel stretch is not applied; that remains a later decision. Wall segs are clipped in camera space, then projected. Coverage uses a tiny near distance (`1e-4`) so a column whose ray hits a front-facing line at any positive depth is processed, including hits closer than the camera near plane. The reference walker uses the same rule and does not model a separate near plane. A clipped end does not draw a vertical edge. A camera inside a zero-height sector (`floor == ceiling`) draws no wall span; remaining columns fill with that sector's floor and ceiling colours.

**Textured columns.** `RasterForge::drawTextureColumn` samples one indexed texture column with nearest-neighbour wrapping, applies a colour table, and writes a vertical framebuffer span. Index 0 is a valid colour. Uncovered texels write a caller-supplied colour. `drawMaskedTextureColumn` uses the same sampling rule and leaves the destination unchanged where coverage is zero. An optional visitor receives each covered texel in that same walk. The loop advances the destination pointer only when another row remains, so it never forms a pointer past the last write. Wrapping stays bit-identical to the M7 `fmod` sampler. An in-range sample and a bounded truncating reduction avoid the libm calls when they produce the same texel; huge magnitudes keep `fmod`.

**Textured spans.** `RasterForge::drawTextureSpan` is the horizontal counterpart. It samples a row-major indexed image, wraps both axes, and writes a horizontal framebuffer run. Each column computes `u` and `v` from the span origin and the column index, so clipping cannot drift or change texels. The destination pointer advances only when another pixel remains.

**Wall rendering.** `Render` walks the BSP front to back, projects each visible seg, and draws middle, upper, and lower walls. Horizontal texture coordinates are perspective-correct: reciprocal depth and `u/d` are interpolated, then `u` is recovered per column. Pixel `i` is covered when `i + 0.5` lies in the half-open projected interval. Each screen column keeps an open visibility interval. Solid walls close it; upper and lower walls and the reserved floor and ceiling regions shrink it. Two-sided middle textures are collected as masked fragments and drawn after the opaque pass. A closed opening still draws its upper and lower textures, then closes the column. Missing or `-` textures on an exposed wall use a 16×16 magenta-style checker fallback. Walls still clip at depth `1e-4`.

**Subsector sector.** A subsector's sector is the sector of its first valid seg. Front wall heights, light, sky tests, and opening or clip decisions use that subsector sector for every seg in the subsector, matching plane selection. Textures and offsets still come from the seg's own sidedef. The back sector comes from the other side of the linedef. Scene preparation uses the same front-sector choice when deciding whether a missing upper or lower can be seen. The independent ray reference follows sidedef sectors, so maps whose segs disagree on a subsector sector are checked by explicit assertions rather than reference comparison.

**Planes and visplanes.** During the same front-to-back walk, visible floor and ceiling intervals are recorded instead of filled. After the walk, those vertical intervals become horizontal spans. Compatible pieces share a visplane only when height, flat, light, sky status, and floor-versus-ceiling all match, and only when the new interval does not already occupy that column. Disconnected coverage therefore stays in separate visplanes. Storage grows as needed and keeps capacity between frames. There is no full-screen depth buffer and no historical visplane cap. Walls are drawn first; planes and sky write only the recorded pixels, so a closed scene covers the screen once.

**Flat mapping.** Flats stay 64×64 row-major indexed. Texture `x` increases with world `x`, and texture `y` increases as world `y` decreases, on a 64-unit world grid. The same flat continues across sectors at equal or different heights. Wrapping uses `fmod` and accepts negative and large coordinates. With a level camera, every pixel in a row meets a horizontal plane at the same forward depth: `depth = (planeHeight - eyeZ) * focal / (height/2 - (y + 0.5))`. A plane at eye height is edge-on and covers nothing. Horizon rows never divide by zero. With the eye on or outside a plane, rows past the horizon show a nearly flat texel smear; that is acceptable for now. Missing flats use a 64×64 checker fallback and are reported once per map. Planes combine sector light with view-space depth.

**Sky.** The flat name `F_SKY1` marks sky on a ceiling or a floor. Sky-to-sky upper openings are sky as well. Sky is not a horizontal plane: column angle is `yaw - atan(screenOffset / focal)`, wrapped four times around 360 degrees, matching the classic 1024-column turn of a 256-wide sky. Increasing yaw turns left and advances the sky angle. Vertical sampling is fixed to the screen: `v = (y + 0.5) * skyHeight / framebufferHeight`, independent of camera height and scaled so the sky looks the same at any resolution. Camera translation does not move the sky. Adjacent sky sectors at different heights share one continuous sky sample. Sky is full bright. `Render` does not parse map names; the viewer chooses `SKY1`–`SKY3` for `MAPxx` and `SKY1`–`SKY4` for `ExMy`. A missing sky uses another available `SKYn`, otherwise a deterministic procedural sky, and reports that once.

**Masked surfaces and sprites.** After the opaque pass, visible two-sided middles and camera-facing billboards are depth-ordered per screen column and clipped against opaque wall and plane occluders. Transparent texels never write. Two-sided middles hang from the opening top unless lower-unpegged pins them to the opening bottom. Sprites use world position, floor anchoring, patch origin offsets, directional frames, and optional mirroring. Sprite light comes from `Map::findSector` at the sprite origin. A sprite exactly on a BSP partition takes the sector chosen by that lookup's classic point-on-side tie rule. Sprite definitions are data: resource names, frames, and world size. The renderer does not know thing types.

**Pegging.** One-sided middles hang from the ceiling unless the lower-unpegged flag pins the texture bottom to the floor. Upper textures sit on the back ceiling unless upper-unpegged hangs them from the front ceiling. Lower textures hang from the back floor unless lower-unpegged aligns them as if they started at the front ceiling. Two-sided middles use the opening top or, when lower-unpegged, the opening bottom. Sidedef Y offsets are added after pegging.

**Lighting.** Sector light 0–255 maps to colormap tables 0–31, bright to dark, using at most 32 tables. Combined tables store `palette[colormap[i]]` so the hot loop needs one lookup. Distance then darkens by one table per 16 world units of view-space depth. Sky and full-bright sprite frames stay on table 0. Textured mode always uses palette 0 and does not follow the resource viewer's selected palette or colormap.

**Animation.** Flat and wall sequences are supplied as data. The caller sets an integer tick; the scene selects `frames[(tick / ticksPerFrame) % count]` and never advances time itself. Pixel loops use already resolved texture pointers. Classic Doom defines a cycle by a start name and an end name and uses every resource between those names in lump order. `data/doom-anims.txt` lists those frames explicitly. If two sequences of the same kind share a frame, both stay loaded, the overlap is reported once with both sequence names, and the first sequence in the file wins.

**Line drawing.** `RasterForge::drawLine` rasterizes a line with Ervin Ashley's fixed-point DDA. Callers stay on that interface so another algorithm can be swapped in later. Both endpoints are drawn. Clipping advances the original accumulator to the first visible step instead of rebuilding the slope from clipped endpoints. Lines whose major axis is at most 65,535 pixels use 16.16 arithmetic; longer lines use 32.32. `drawLine` returns true when at least one pixel was written.

**Lifetimes.** Lump byte views point into storage owned by the archive. Moving a `WadArchive` transfers that storage without relocating the bytes, so a view taken before the move remains valid and refers to the destination. A moved-from archive is empty and safe to query. `ResourceView` values stay valid until the manager is destroyed or assigned. Adding an archive or moving the manager does not invalidate existing views. A moved-from manager is empty. The graphics catalog copies decoded pixels, so it does not keep views into WAD storage.

**Inspector.** `obsidian-wadinfo <file.wad>` prints the archive type, size, and directory. Malformed files write a diagnostic with the reason and offset to stderr and exit nonzero. Lump names are escaped before printing.

**Viewer font.** `obsidian-wadview` draws labels with an original 8×8 bitmap font created for this project and licensed GPL-2.0-or-later. It is not derived from a third-party typeface.

**Minimized windows.** While the window is minimized the present path is skipped and the event loop waits for the next event with a short timeout, so the process does not busy-spin. Restore and quit still wake the loop. A `--frames` run counts those idle iterations toward the frame limit so a minimized window cannot hang the run. The idle counter is 64-bit and does not wrap in any practical run.

## Licensing and upstream source

Original Obsidian, RasterForge, Resources, Graphics, Map, View, Render, and Simulation code is licensed under **GPL-2.0-or-later**. Source, build, and workflow files carry `SPDX-License-Identifier: GPL-2.0-or-later` and `Copyright (C) 2026 Ervin Ashley`. The repository `LICENSE` file is the unmodified GNU General Public License, version 2.

M0 through M6 incorporate **no Doom or other upstream game source**. Format layouts follow the publicly documented classic WAD structures. When later milestones do incorporate original Doom source, each derived file will keep the upstream copyright and permission notices, record the origin, and remain under the upstream license terms. Commercial game assets, including WAD files, are not part of this repository; `*.wad` is ignored in any capitalization. Tests build archive bytes in code.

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

Warnings are strict on Obsidian, RasterForge, Resources, Graphics, Map, View, Render, and Simulation targets. CI also passes `-DOBSIDIAN_WARNINGS_AS_ERRORS=ON`. SDL is not built with those flags.

### Run

Windowed test pattern (Escape or close the window to quit):

```bash
./build/debug/bin/obsidian
```

Headless frame, no display and no SDL video init:

```bash
./build/debug/bin/obsidian --headless --width 320 --height 200 --output frame.ppm
```

Useful options: `--pitch N`, `--window-width N`, `--window-height N`, `--frames N`, `--version`.

Default framebuffer size is 320×200. Default window size is 960×600.

### Graphical resource viewer

Open a locally supplied WAD. Additional archives override earlier ones:

```bash
./build/debug/bin/obsidian-wadview path/to/file.wad
./build/debug/bin/obsidian-wadview --wad base.wad --wad extra.wad
```

Windows PowerShell:

```powershell
.\build\debug\bin\obsidian-wadview.exe C:\wads\file.wad
.\build\debug\bin\obsidian-wadview.exe --wad C:\wads\base.wad --wad C:\wads\extra.wad
```

Headless viewer frame, no SDL video init:

```bash
./build/debug/bin/obsidian-wadview --headless --category patch --index 0 --output view.ppm path/to/file.wad
```

```powershell
.\build\debug\bin\obsidian-wadview.exe --headless --category texture --output view.ppm C:\wads\file.wad
```

Controls:

| Key | Action |
| --- | --- |
| Left / Right | Previous / next resource |
| Up / Down | Previous / next category |
| P / Shift+P | Next / previous palette |
| L / Shift+L | Next / previous lighting table |
| + / - | Zoom in / out with nearest-neighbour scaling |
| T | Toggle the transparency checkerboard |
| Escape | Quit |

`--category` accepts `palette`, `flat`, `patch`, or `texture`. Left and Right in the palette category change both the label and the displayed swatches. P and Shift+P stay in sync with that selection. Every diagnostic is written to stderr. The window shows the last four and, when more exist, the total count. A malformed resource does not make the viewer exit.

### Map viewer

Open one or more locally supplied WADs. Later archives replace earlier maps of the same name:

```bash
./build/debug/bin/obsidian-mapview path/to/file.wad
./build/debug/bin/obsidian-mapview --wad base.wad --wad extra.wad --map MAP01
```

Windows PowerShell:

```powershell
.\build\debug\bin\obsidian-mapview.exe C:\wads\file.wad
.\build\debug\bin\obsidian-mapview.exe --wad C:\wads\base.wad --wad C:\wads\extra.wad --map MAP01
```

Headless map frame, no SDL video init:

```bash
./build/debug/bin/obsidian-mapview --headless --map MAP01 --output map.ppm path/to/file.wad
./build/debug/bin/obsidian-mapview --headless --view perspective --camera 32 32 41 --yaw 0 --output view.ppm path/to/file.wad
./build/debug/bin/obsidian-mapview --headless --view textured --camera 32 32 41 --yaw 0 --tick 0 --output textured.ppm path/to/file.wad
```

`--mouse-sensitivity` sets player-mode yaw in degrees per mouse pixel. The default is 0.15.

```powershell
.\build\debug\bin\obsidian-mapview.exe --headless --map MAP01 --output map.ppm C:\wads\file.wad
.\build\debug\bin\obsidian-mapview.exe --headless --view perspective --camera 32 32 41 --yaw 90 --output view.ppm C:\wads\file.wad
```

Controls:

| Key | Action |
| --- | --- |
| W / S | Move forward / backward |
| A / D | Strafe left / right |
| Left / Right | Turn |
| PageUp / PageDown | Raise / lower the spectator camera |
| Tab | Cycle top-down, wireframe, and textured views |
| G | Toggle player mode and spectator mode |
| E | Use a nearby switch or door while player mode is active |
| Shift | Run while player mode is active |
| M | Release or recapture the mouse in player mode |
| I | Toggle textured rendering statistics, and player collision stats in player mode, including dropped simulation ticks |
| `[` / `]` | Previous / next map |
| Mouse drag, Shift+arrows | Pan the top-down view |
| Wheel, + / - | Zoom toward the cursor, or the view centre for keys |
| F | Fit the current map |
| Home | Reset the top-down view |
| R | Reset the camera |
| P | Toggle BSP partition lines |
| B | Toggle node bounding boxes |
| T | Toggle traversal inspection |
| Comma / Period | Previous / next subsector in front-to-back order |
| Escape | Quit |

Map Y points up. One-sided lines are drawn light grey; two-sided lines are drawn cyan. The top-down view also shows the camera, its field of view, and the current subsector. The perspective view is a wireframe debugger: segs are drawn with floor and ceiling heights from their sectors, and occluded lines may remain visible. The textured view draws opaque walls, textured floors and ceilings, sky, masked middles, and static map things as sprites. Thing-to-sprite mapping and animation sequences come from `data/doom-things.txt` and `data/doom-anims.txt`, or from `--sprites` and `--anims`. `--tick N` freezes animation at that simulation tick; otherwise the windowed viewer advances 35 ticks per second. If BSP data is unusable, wireframe and textured modes show a message and the top-down view keeps working. If PLAYPAL or COLORMAP is missing, textured mode shows a message and the other modes still work. Spectator camera keys work in every view. Spectator movement is frame-rate independent while keys are held. Player mode uses a 120 Hz simulation, WASD, mouse yaw, and cylinder collision; the camera is derived from player state and interpolated for display. `G` switches modes. The window shows the map name, camera pose, subsector, sector, zoom, spectator or player, and diagnostic total. `I` shows subsector, segment, column, pixel, occlusion, wall, plane, sky, span, masked, sprite, and overdraw counts; in player mode it also shows position, floor, ceiling, grounded state, and sector. CPU time is shown only in the window so headless images stay byte-identical. Headless textured mode prints the same counters to stdout. Headless runs stay in spectator mode so M8 frame hashes remain comparable. See `docs/m9-movement.md` for collision rules, `docs/m10-interactive-world.md` for doors, lifts, and triggers, and `docs/m11-entities.md` for the entity playground. `--synthetic interactive` loads the original INTERACT playtest map. `--synthetic entities` loads the original ENTITIES playground. Use the release preset for interactive textured viewing; a debug build can be slow:

```bash
cmake --preset release
cmake --build --preset release
./build/release/bin/obsidian-mapview --view textured path/to/file.wad
```

```powershell
cmake --preset release
cmake --build --preset release
.\build\release\bin\obsidian-mapview.exe --view textured C:\wads\file.wad
```

Startup writes the current map's diagnostics to stderr. The `I` overlay still counts diagnostics from every loaded map. The viewer stays idle, with no redraw, when nothing is changing.

## Tests

`ctest` runs:

- RasterForge unit tests: invalid and overflowing dimensions, 1×1, odd sizes, pitch wider than width, fixed framebuffer hashes, PPM output, Framebuffer move construction and assignment, indexed blit, transparency, clipping, colormap remap, column-major sampling, textured columns, masked columns, textured spans, wrap identity against the M7 `fmod` sampler, and line octants, endpoints, clipping, pitch, and the 16.16 / 32.32 threshold
- Resources unit tests: BinaryReader endianness, signs, seeking, and failed reads; WAD validation rows; resource-manager precedence, ownership, and lifetimes; inspector output and diagnostics; truncation and a seeded malformed-archive pass
- Graphics unit tests: palettes, colormaps, flats, patches, sprite-marker patches, texture composition, duplicate-texture lookup, marker ranges, archive overrides, malformed inputs, a valid texture after a bad definition, and an aggregate composed-texture budget
- Map unit tests: exact decoded records, discovery across maps and archives, whole-group overrides, mixed-group prevention, Hexen and UDMF rejection, validation errors and warnings, truncation, limits, BSP records, tree validation, point-on-side ties, zero-length partitions, front-to-back order against an independent side test, and spawn selection
- View unit tests: camera translation, rotation, reset, field of view, near plane, known projections, perspective scaling, near-plane clipping, extreme coordinates, and yaw wrapping into `[0, 360)` without negative zero
- Render unit tests: lighting tables, missing textures and flats, square, split, and three-room maps, clipped-versus-unclipped texels, reusable scratch storage, cameras outside the map, closed-scene overdraw, adjacent sectors that share a flat but not a light, cameras with the eye on or outside a plane, a subsector whose segs disagree on the sector, negative and large flat wrapping, sky rotation and translation, continuous sky across heights, masked grates, sprite projection and occlusion, distance lighting, tick animation, and comparison against an independent ray-intersection reference renderer that reports wall, plane, sky, masked, and sprite hits
- Simulation unit tests: sector lookup, highest-floor and lowest-ceiling support at a boundary, solid walls, sliding, high-speed sweeps, corners, blocking lines, portals, stairs, oversized steps, low ceilings, gravity, diagonal speed, command replay, determinism, frame-rate independence, clock clamping and dropped-tick counts, exact-fit corridors, doorways, and pillar gaps, including off-centre exact-fit approaches, concave-corner holding, exact step and headroom boundaries, step-up eye smoothing, interpolated eye clamp under a lower ceiling, and dropping off a ledge
- Viewer tests: headless drawing, selection, palette and lighting cycling, palette Left/Right matching the drawn swatches, continued operation after a malformed resource, and a real `obsidian-wadview` run that prints every diagnostic
- Map viewer tests: world-to-screen, zoom at the cursor, fit, headless drawing of a synthetic map with exact pixels, camera marker heading at low and high zoom, top-down drawing when BSP data is malformed, deterministic perspective wireframe output with pitch padding, deterministic textured output with pitch padding, a real `obsidian-mapview` run that prints the current map's diagnostics, rejection of an unknown `--map` or out-of-range `--index`, a synthetic-map player spawn that translates one-sided lines into blocking segments, and a local `DOOM2.WAD` check that every mapped sprite prefix exists
- CLI parsing tests for empty, negative, trailing, and overflowing integers
- Headless application smoke (`obsidian --headless`)
- Present-path tests using SDL's dummy video driver and software renderer, checking exact colours, nearest-neighbour scaling, pitch padding, and letterboxing before `SDL_RenderPresent`
- Key-repeat tests that push SDL down, repeat, and up events through the platform translator and check that a held key stays down until key-up and that a toggle fires once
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
| `linux-arm64` | Optional ARM64 debug build and hash check |

The engine has no threads. The TSan job still runs the existing tests.

## Benchmarks

`obsidian-bench` is headless and does not link SDL. It builds original procedural scenes for a closed room, portals, large planes, dense sprites, masked fences, and extreme clipping. Optional `--wad` and `--map` run a local archive that is never committed.

```bash
./build/release/bin/obsidian-bench
./build/release/bin/obsidian-bench --hash --frames 2 --warmup 0
./build/release/bin/obsidian --present-bench --width 1920 --height 1080 --frames 120
```

RasterForge renders with the optimized scalar kernels only. See `docs/m8-optimization.md` for the baseline, the rejected fixed-point and SIMD experiments, and the Windows laptop procedure.
