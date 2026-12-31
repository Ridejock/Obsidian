# Changelog

All notable changes to Obsidian are recorded here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added

- **M14 inventory, pickups and projectiles**: weapon ownership, shared ammo reserves, trigger pickups, swept projectile collision and M12 damage integration. `--synthetic arsenal` loads the original ARSENAL arena. `1`-`9` select weapon slots and `Q` cycles owned weapons.
- **M13 enemy AI and perception**: data-driven sight, FOV, line of sight, Idle/Alert/Investigate/Chase/Attack/Dead states, last-known memory, collision-aware movement and M12 weapon fire. `--synthetic ai` loads the original AI arena. `J` toggles sight-cone debug.
- **M12 combat foundation**: data-driven health, weapons, damage types, hitscan, death and combat snapshots. `--synthetic combat` loads the original COMBAT arena.
- Review fixes: tangent grazes miss, wall ties beat entities, damage order is tick/source/sequence/target, and invalid damage is rejected.
- **M11 entity system**: generational entity handles, plain-data components, validated JSON definitions, brute-force spatial queries, and a read-only render snapshot. The player is an entity; the registry transform is the only authoritative player position.
- Solid entity cylinders block movement with the M9 tangent rule. Overlap-only volumes emit events. Grounded entities ride lifts. Solid entities reverse closing doors.
- `--synthetic entities` loads the original ENTITIES playground. MAP01 decorations spawn from `data/doom-entity-things.txt` in player mode.
- Review fixes: JSON depth and Unicode escapes, grounded-only lift carry, trigger Enter/Stay/Exit events, stable player-mode spawning, and rotation-aware entity sprites that keep unmapped static things.
- Follow-up: JSON size and collection limits with transactional loads, player reuse across G toggles, camera-relative sprite rotation, optional trigger Stay events, and explicit floor attachment.
- Playtest cleanup: Doom thing sprites `TGRN`, `SMRT`, and `FCAN`; `-` is not reported as a missing texture; map-viewer stderr prints only the current map's diagnostics.
- **M10 interactive world**: `Simulation::World` owns dynamic floor and ceiling heights. Generic sector movers drive doors and lifts. Use and walk-over triggers are data-driven. The renderer consumes a per-tick height snapshot without rebuilding the BSP.
- Interactive doors with configurable speed, opening target, wait, stay-open, manual Use retrigger, and obstruction reverse. Closing doors do not crush; they reverse when they would meet the player.
- Lifts that raise and lower floors, carry a grounded player, and stop when a rising floor would trap the player. Split-floor support prefers a stationary floor when heights are equal.
- `E` Use in `obsidian-mapview`, `--use-reach`, `--synthetic interactive`, and door/lift counts on the `I` stats line.
- Headless Simulation tests for door cycles, obstruction, lifts, activation, the split-floor and closing-door edge cases, and repeated Use bursts.
- Review fixes: tangent contact is not sector overlap, walk-over fires when a tick lands on the line, Doom specials 86 and 90 match the linedef type list, GR 46 stays inert, Use prefers the aim ray, and spectator rendering keeps the current simulated heights.
- Missing animation pictures are skipped quietly, matching Doom. The synthetic map still reports a missing sky once.
- **Simulation** (`Obsidian::Simulation`): a headless library for fixed 120 Hz ticks, player state, movement commands, and collision. It has no SDL, RasterForge, Resources, Graphics, Map, View, or Render dependency.
- Cylindrical player controller with configurable radius, height, eye height, step height, walk and run speeds, and gravity. The configured radius is the physical size: a gap of exactly twice the radius is passable, including an off-centre approach.
- Swept circle-versus-segment collision with wall sliding, opposing-gap passage, concave-corner stops, step-up, gravity, and multi-sector floor and ceiling resolution.
- Step-up view smoothing: the body still snaps to the new floor, while the camera eye eases back to eye height over a configurable time in seconds. The recovery runs on simulation ticks and is interpolated for rendering. Small drops still fall under gravity.
- Player mode in `obsidian-mapview`: `G` toggles player and spectator mode, `Shift` runs, `M` releases or recaptures the mouse, and `--mouse-sensitivity` sets yaw degrees per pixel.
- Deterministic command replay, a stall clamp with a dropped-tick counter, and headless Simulation tests.

## [0.1.0] - 2026-12-30

Obsidian v0.1.0 is the rendering foundation after milestones M0 through M8. Gameplay is out of scope. Commercial WADs and other commercial game assets are not included and must be supplied by the user.

### Libraries

- **RasterForge**: standalone CPU rasterization library with an `Rgba8888` framebuffer, indexed blits, line drawing, texture columns, texture spans, masked columns, hashing, and PPM output. The library builds on its own and does not depend on SDL, WAD parsing, or Obsidian world systems.
- **Resources** (`Obsidian::Resources`): little-endian `BinaryReader`, IWAD and PWAD loading, and an ordered resource manager where the last matching lump wins.
- **Graphics** (`Obsidian::Graphics`): PLAYPAL, COLORMAP, flats, patches, PNAMES, TEXTURE1, optional TEXTURE2, and wall-texture composition. Pixels stay indexed until draw time.
- **Map** (`Obsidian::Map`): classic map discovery and decoding, including `VERTEXES`, `LINEDEFS`, `SIDEDEFS`, `SECTORS`, `SEGS`, `SSECTORS`, `NODES`, and `THINGS`, plus BSP validation and iterative front-to-back traversal.
- **View** (`Obsidian::View`): camera, world-to-camera transform, projection, and near clipping, with no SDL or WAD dependency.
- **Render** (`Obsidian::Render`): BSP wall projection, portal openings, visplanes, sky, masked middles, camera-facing sprites, sector and distance lighting, and tick-driven animated flats and walls.
- **Obsidian platform**: SDL3 window, streaming-texture upload, nearest-neighbour present, resize, letterboxing, and minimized idle. SDL stays in this layer.

### Tools

- `obsidian`: windowed and headless test-pattern application, plus `--present-bench`.
- `obsidian-wadinfo`: WAD inspector.
- `obsidian-wadview`: graphical resource viewer with headless PPM output.
- `obsidian-mapview`: top-down, wireframe, and textured map viewer with a free-moving debug camera.
- `obsidian-bench`: headless renderer benchmark with procedural scenes, frame hashes, JSON/CSV reports, and optional local WAD runs.

### Renderer

- Perspective-correct opaque textured walls, portal openings, column visibility, and pegging.
- Perspective-correct textured floors and ceilings, visplanes, and sky.
- Masked two-sided middle textures and camera-facing sprites with directional frames and optional mirroring.
- Sector lighting through colormap tables, distance lighting, and full-bright sky and selected sprite frames.
- Animation sequences supplied as data; the caller sets the tick.
- Missing textures, flats, and skies use deterministic fallbacks and diagnostics.

### Testing and CI

- Unit tests for RasterForge, Resources, Graphics, Map, View, and Render, including an independent ray-intersection reference renderer.
- Viewer, map-viewer, CLI, present-path, key-repeat, and headless smoke tests. Tests build archive bytes in code.
- `CheckNoSdlLeak` keeps SDL out of public headers and non-platform libraries.
- GitHub Actions jobs: `linux-gcc`, `linux-clang`, `windows-msvc`, `macos-appleclang`, `linux-asan-ubsan`, `linux-tsan`, and optional `linux-arm64`. Standalone library builds run in CI.

### Performance

- M8 added `obsidian-bench` and presentation timings. The kept RasterForge change is a scalar wrap that stays bit-identical to the M7 `fmod` sampler.
- Fixed-point and SIMD experiments were measured and left out of the default build. See `docs/m8-optimization.md` for the baseline, the final scalar numbers, and the Windows laptop procedure.
- `obsidian-bench --hash` records deterministic frame hashes for the procedural scenes at 320×200, 640×400, 1280×800, and 1920×1080.
