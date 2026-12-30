# M9 player movement and collision

M9 replaces free spectator flight with a physical player that walks a map. The
Simulation library owns ticks, player state, movement, and collision. It does
not include SDL, RasterForge, Render, View, or Map headers. `obsidian-mapview`
adapts a decoded `Map::Level` into generic collision geometry and derives the
view camera from player state.

## Defaults

These values live in `Simulation::PlayerConfig` and `Simulation::SimulationConfig`.
They are playtesting starting points.

| Property | Default |
| --- | --- |
| Simulation frequency | 120 Hz |
| Player radius | 16 |
| Player height | 56 |
| Eye height | 41 |
| Minimum eye height | 8 |
| Step-up view smoothing | 0.1 s |
| Maximum step height | 24 |
| Walking speed | 160 units/s |
| Running speed | 240 units/s |
| Gravity | 1225 units/s² |
| Slide iterations | 4 |
| Depenetration iterations | 4 |
| Contact tolerance | 0.0001, valid range 0 to 0.01 |
| Maximum contact planes | 8 |
| Maximum ticks per frame | 8 |

Gravity matches classic Doom: one map unit per 1/35 s tic. There is no jump.

## Geometry adapter

One-sided linedefs become solid segments. The classic impassable flag (bit 0)
becomes a generic `blocking` property. Simulation never inspects Doom flag
bits. When BSP data is usable, the adapter copies the tree so point-to-sector
queries match `Map::findSector`. If BSP data is unusable, Simulation falls
back to a ray query against the segment list.

Spawn uses the existing viewer rule: the first player-1 start (thing type 1)
when present, otherwise the centre of the vertex bounds facing east. Thing
type knowledge stays in Map and the viewer.

## Collision

The player is a vertical cylinder. Horizontal motion uses a swept circle
against every segment. A moving circle versus a segment is a ray versus a
capsule: the infinite strip of the segment plus circles at both endpoints.
The solver keeps the earliest hit, ordered by segment index on a tie.

Wall sliding removes the component of remaining motion directed into the
surface and keeps the tangential component. Endpoint circles give corners and
wall ends a round cap, so the player can slide around a vertex instead of
catching on it.

The configured radius is the player's physical size. Contact, depenetration,
and fit tests use that radius. A gap, doorway, or pillar opening of exactly
`2 * radius` is passable. A gap of `2 * radius - 0.01` is blocked. An
off-centre approach to an exact `2 * radius` doorway, pillar gap, or corridor
mouth is also passable. Contact tolerance only decides when a near-touch
counts as a contact. It does not change what fits. The valid range is 0 to
0.01 map units. Larger values are rejected so they cannot widen the contact
band. The same rule applies
vertically: headroom of exactly the player height passes, and a step of
exactly `maxStepHeight` climbs.

When several walls constrain the player at once, the solver clips the
remaining velocity against every contact plane. Opposing contacts, whose
normals point at each other across a gap, keep the velocity along the gap
axis. Two non-parallel planes in a concave corner stop the player. Parallel
contacts keep the shared slide direction. The solver keeps at most
`maxContactPlanes` contacts. If more contacts occur, that move stops rather
than dropping a plane. Iteration counts are hard caps, so a degenerate
corner cannot loop forever.

A two-sided portal is passable only when all of these hold:

- the linedef is not blocking
- `min(front ceiling, back ceiling) - max(front floor, back floor)` is at
  least the player height
- the player's head is not above that opening ceiling
- the opening floor is no more than `maxStepHeight` above the player's feet

Otherwise the portal is treated as a solid wall.

## Floors, ceilings, and steps

A cylinder can overlap more than one sector. Support uses every sector that
contains the centre or whose bounding segment the cylinder strictly enters.
Tangent contact, where the distance to the segment equals the player radius,
is not overlap. Standing flush against a portal into a lower-ceiling sector
therefore keeps the current sector's ceiling, because the camera centre is
still outside that sector. The support floor is the highest of the entered
floors. The support ceiling is the lowest of those ceilings. That rule makes
a ledge, a step, and a low opening agree with the same footprint.

While grounded, a support floor above the feet and within `maxStepHeight` is
climbed immediately. The body `z` still snaps to that floor, so collision,
physics, and determinism stay the same. The camera does not snap with it.
`PlayerState::eyeOffset` is reduced by the step delta, then recovers toward
zero over `viewHeightSmoothTime` seconds. `eyeOffsetRate` is a speed in
units per second. Each simulation tick adds `eyeOffsetRate * dt`, with `dt`
equal to the tick duration, so changing the tick rate keeps the same
real-time recovery. The step tick keeps the full offset; later ticks recover
it. Rendering interpolates the eye offset with the same alpha as position
and never advances the recovery once per frame. The eye stays at least
`minEyeHeight` above the feet and below the ceiling by the same headroom
the body already keeps. If the footprint moves under a lower ceiling, the
tick clamps the eye immediately. Interpolated frames then use the minimum of
the blended eye and that current ceiling limit, so an in-between frame
cannot sit above the clamp.

A lower support floor starts a fall, including a drop no taller than
`maxStepHeight`. Doom falls in that case too. Snapping a small grounded drop
onto the lower floor would change body `z` and landing time, so the current
fall stays. Gravity then integrates vertical velocity until the feet meet
the current support floor. Walking off a platform therefore drops once the
footprint no longer overlaps the higher sector. There is no jump command.
Spectator flight does not use this eye offset.

## Time and input

The viewer keeps a time accumulator and runs at most `maxTicksPerFrame`
simulation ticks in one frame. The clamp is configurable. After a long stall
the accumulator can hold more whole ticks than the clamp. Those extra ticks
are dropped, and only the fractional part of one tick is kept. Simulated
time then falls behind wall-clock time. That is intentional: catching up
without a clamp can spiral, because a slow frame asks for more ticks and
makes the next frame slower still. Dropped ticks are counted and shown on
the `I` stats line. The simulation is deterministic for a given command
stream. It is not locked to wall-clock time after a stall. Rendering
interpolates the camera between the previous and current tick poses.
Interpolation never writes back into simulation state.

WASD builds a movement command. Diagonal input is renormalized so it has no
speed bonus. Mouse deltas accumulate into the yaw of the next tick. Mouse sensitivity
defaults to 0.15 degrees per pixel and is set with `--mouse-sensitivity`.
Keyboard turn remains available when the mouse is released. Spectator flight
is still the default and is unchanged. Entering player mode tries the current
camera pose first. If that spawn fails, the map start is used. If both fail,
the viewer stays in spectator mode and reports the failure.

Determinism is bit-identical for the same build and command stream. The
simulation uses IEEE-754 `double` arithmetic and does not enable fast-math.
Cross-platform bit identity is not promised: `sin`, `cos`, and `sqrt` can
differ by a few ulps between libm implementations. `CommandLog` records a
command stream so a test can replay it.

## Playtesting

`obsidian-mapview` starts in spectator mode. In the textured view:

| Key | Action |
| --- | --- |
| G | Toggle player and spectator |
| WASD | Move and strafe |
| Shift | Run |
| Mouse | Yaw, while captured |
| M | Release or recapture the mouse |
| Left / Right | Turn |
| I | Toggle statistics, including player position, floor, ceiling, grounded, sector, and dropped ticks |
| R | Reset to the spawn pose |

Windows, from a Visual Studio developer prompt after configuring the presets:

```powershell
cmake --preset debug
cmake --build --preset debug
.\build\debug\bin\obsidian-mapview.exe --view textured --map MAP01 assets\DOOM2.WAD

cmake --preset release
cmake --build --preset release
.\build\release\bin\obsidian-mapview.exe --view textured --map MAP01 assets\DOOM2.WAD
```

`assets\DOOM2.WAD` is a local file and is never committed.
