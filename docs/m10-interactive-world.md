# M10 interactive world

M10 adds deterministic doors, lifts, switches, and walk-over triggers. The
static map stays immutable. `Simulation::World` owns the changing floor and
ceiling heights. Collision reads those heights. The renderer consumes a
read-only snapshot published once per tick.

## Static and dynamic state

| Static map | Dynamic world |
| --- | --- |
| Vertices, linedefs, segments | Floor heights |
| BSP nodes and subsector topology | Ceiling heights |
| Original sector heights | Active movers, switch and trigger state |

The BSP is never rebuilt when a sector moves vertically. A snapshot is a
single published copy of the authoritative heights. There is no second world
that is mutated on its own.

## Tick order

Every 120 Hz tick runs in this order:

1. Consume player commands.
2. Resolve interaction requests. Walk-over events recorded on the previous
   tick run here, ordered by segment index. Use is edge-triggered: a press
   activates once, holding the key does nothing.
3. Update active sector movers. Each proposed height is validated before it
   is committed.
4. Resolve player support and obstruction, including platform carry.
5. Process player movement and gravity.
6. Record crossing-trigger events for the next tick.
7. Publish the completed render snapshot.

A door is activated at most once per tick. A new mover on a sector plane that
already has an active mover is rejected. The documented exception is a manual
Use retrigger: Use on an opening, open, or waiting door starts closing, and
Use on a closing door reopens it. `retriggerCooldown` defaults to 0 seconds,
matching classic Doom.

## Support, carry, and the three edge cases

Support still uses the M9 footprint rule: the highest floor under the
cylinder. A neighbouring sector counts only when the cylinder strictly enters
it. Tangent contact, where the distance to the linedef equals the radius, is
not overlap. When two floors have the same height, the stationary floor wins
so a lowering lift does not drag a player who is also standing on unmoving
ground.

- Lift rising above a neighbouring stationary floor: the lift becomes the
  support and carries the player. The ceiling check uses the resulting
  support height.
- Lift lowering below that stationary floor: the stationary floor keeps the
  player. There is no carry and no fall. `z` stays exactly at the stationary
  height.
- Lift crossing the stationary height: support hands over without a pop,
  without step-up eye smoothing, and without a one-tick fall. Eye offset
  stays 0 while riding.

A grounded player on a moving floor travels with it, up or down. A lowering
floor snaps the player down when the per-tick drop is within the step
tolerance. Walking off an edge restores ordinary gravity.

A closing ceiling obstructs if it would go below the top of any player whose
footprint overlaps the sector, including a player who is standing still,
walking in, walking out, or only partly overlapping. The door reverses to
opening before the snapshot is published. While a door is partly closed, the
M9 headroom check uses the current ceiling: the player can pass when the
clearance is at least the player height, and is blocked otherwise.

A rising floor obstructs if the remaining gap would drop below the player
height. The floor stops or reverses according to the mover policy. A floor
never crosses above its ceiling.

## Activation

Use defaults to `E` and reach defaults to 64 units. The aim ray is tested
first. If it hits a usable line within reach, that hit wins. Otherwise the
viewer falls back to the nearest usable line inside the facing cone. A solid
wall, a one-sided line, or a closed portal blocks the trace. Ties break by
distance, then line index. `--use-reach` changes the reach.

Walk-over uses a half-open rule. A step that begins off the line fires when
the centre lands on the line or passes through it. A step that begins on the
line does not fire again, so landing and then backing off records the
crossing once. Spectator mode does not run the simulation, so it neither
opens doors nor fires walk-over lines. Spectator rendering shows the current
simulated heights, including a lift that player mode already moved. Headless
spectator never ticks the world, so those heights stay at the map defaults.

The map adapter translates a documented subset of classic linedef specials.
Simulation never sees WAD identifiers. Keyed doors 26–28 and 32–34 stay
inert. GR 46 is a gunfire trigger and stays inert until shooting exists.
Other unsupported specials are ignored with a one-time log.

Supported specials:

| Special | Kind | Action |
| --- | --- | --- |
| 1 DR, 117 DR blaze | Use, repeatable, manual | Door open, wait, close |
| 31 D1, 118 D1 blaze | Use, one-shot, manual | Door open, stay open |
| 63 SR, 29 S1 | Use | Door open, wait, close |
| 61 SR, 103 S1 | Use | Door open, stay open |
| 90 WR, 4 W1 | Walk-over | Door open, wait, close |
| 86 WR, 2 W1 | Walk-over | Door open, stay open |
| 42 SR, 50 S1 | Use | Door close |
| 75 WR, 3 W1 | Walk-over | Door close |
| 62 SR, 21 S1, 123/122 fast | Use | Lift lower, wait, raise |
| 88 WR, 10 W1, 120/121 fast | Walk-over | Lift lower, wait, raise |

Doom speeds and wait times live in the adapter: 2 or 4 units per 1/35 s tic,
150 tic door wait, 105 tic lift wait.

## Playtesting

Synthetic interactive map, no WAD required:

```bash
cmake --preset release
cmake --build --preset release
./build/release/bin/obsidian-mapview --synthetic interactive --view textured
```

Windows:

```powershell
.\build\release\bin\obsidian-mapview.exe --synthetic interactive --view textured
```

The map is named `INTERACT`. Press `G` for player mode. Face the door and
press `E` to open it. Walk through, step onto the raised lift room, then
cross back over the lift portal to lower it. `I` shows door and lift counts.

Local DOOM2 playtest, using a WAD that is never committed:

```bash
./build/release/bin/obsidian-mapview --view textured --map MAP01 assets/DOOM2.WAD
```

```powershell
.\build\release\bin\obsidian-mapview.exe --view textured --map MAP01 assets\DOOM2.WAD
```

Playtest steps:

1. Open the synthetic map, enter player mode, and confirm the closed door
   blocks the passage.
2. Press `E` once. The door should open, wait, and close. Holding `E` must
   not retrigger.
3. Stand in the doorway while the door closes. The door should reverse
   without trapping the player.
4. Walk into the doorway as the clearance drops below player height. You
   should be blocked until the door reverses or reopens, and you should never
   end a tick inside the ceiling.
5. Sprint through a closing door. No tick should leave the player penetrating
   the ceiling.
6. Ride the lift. The camera should travel with the floor and the eye offset
   should stay 0.
7. Stand half on the lift and half on the neighbouring floor. Raise and lower
   the lift. Support should hand over cleanly at equal height.
8. On MAP01, use a normal DR/D1 door and a walk-over lift if the local map
   has them. Keyed doors stay closed.

Visual interpolation of moving geometry is not enabled. The renderer draws
the latest completed sector state. Heights stay doubles from the snapshot
through walls, planes, and sprite anchors.
