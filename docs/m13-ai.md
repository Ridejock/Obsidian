# M13 enemy AI and perception

M13 adds a reusable, data-driven AI foundation. Simulation stays headless
and deterministic. Rendering consumes immutable snapshots. RasterForge
still knows nothing about gameplay.

## Components

An entity with an `ai` component receives an `AiBrain`. The brain stores
perception parameters, the current state, last known player position and
fire intent. There is no virtual update and no behaviour tree.

Dead enemies take no AI step. They do not chase, fire or perceive.
Horizontal corpse velocity is cleared, gravity still settles the body, and
dead scripted actors do not resume patrol.

## States and transitions

| State | Behaviour |
| --- | --- |
| Idle | Stand still and perceive. Seeing the player enters Alert. |
| Alert | Face the player and wait `reaction_delay_ticks`. Then Chase or Attack. Losing sight enters Investigate. |
| Investigate | Walk toward the last known player position. Reacquiring the player enters Chase or Attack. |
| Chase | Walk toward the player with wall sliding and feeler steering. Attack range with sight enters Attack. |
| Attack | Face the player and request a weapon fire only when the clear-shot check succeeds. If the player is seen but the shot is blocked, the brain returns to Chase and repositions. |
| Dead | No perception, movement or fire. |

Alert duration is counted in ticks. While the player is seen, last known
position and the alert timer refresh. After sight is lost the timer counts
down. When it reaches zero the brain returns to Idle.

## Perception and last-known memory

Sight uses configurable range and field of view. The ray starts at the
enemy eye height and samples the target cylinder z-span, matching the M12
hitscan cylinder. Walls, closed or moving doors and sector floor/ceiling
openings reuse the M12 portal test at the interpolated ray height. A
target hidden behind a step is not seen. A target whose body extends above
that step is seen. Solid cylinders other than the observer and the player
block sight.

The AI decision input is a perception result: seen yes/no, plus the seen
position only when seen is true. The decision function receives that
result, the actor's own brain and pose, and local feeler/clear-shot flags.
It does not receive the frozen world view or the player entity. When the
player is not perceived, the brain has no access to the player's current
position. Investigate walks only toward the stored last-known position.
Memory updates only when sight is regained.

Sight against solid cylinders tests the sloped ray against the whole XY
entry/exit interval, so a ray that enters above a body and later crosses
its volume is blocked.

## Clear shot

Seeing the player does not mean a clear shot. Attack requires a separate
M12 hitscan ray from the enemy muzzle, at eye height, along the facing
yaw. The ray must hit the player first. A wall, door, ledge or another
entity, including another enemy, blocks the shot. If the player is visible
but the shot is blocked, the enemy does not fire. It holds or returns to
Chase and repositions. AI never chooses to shoot through an ally.

## Tick order

Every 120 Hz tick runs in this order:

1. Process queued creation requests, including periodic effects.
2. Capture the previous tick's world heights and actor poses for AI.
3. Consume player commands.
4. Resolve M10 interaction requests.
5. Update active sector movers.
6. Resolve support, carry and obstruction.
7. AI. Every living brain reads the same immutable pre-AI snapshot.
   Decisions are collected as intents. No enemy sees another enemy's
   same-tick move, state change or shot. Intents are then applied in
   ascending `EntityId` order.
8. Player movement, then other entity motion through the existing
   collision solver. AI movers collide against pre-tick poses of other
   non-player bodies. Each result is stored and written back after the
   loop. Remaining overlaps are separated only when vertical ranges
   overlap, and the push uses `slideMove` so a body is not shoved through
   a wall. Entity-versus-entity depenetration also routes the push through
   `slideMove` and reverts if the body would enter a wall.
9. Record M10 crossing-trigger events for the next tick.
10. Detect overlap events.
11. Combat. Cooldowns advance. The player and then each enemy with fire
    intent shoot through M12 hitscan, cooldowns, damage events and death.
    Just before an enemy shot, the live hitscan is traced again. If the
    first entity hit is not the player, the shot is cancelled and no ammo
    or cooldown is spent. Wall ties still beat entities. Damage order is
    unchanged.
12. Update animation and lifetime counters.
13. Process destruction requests.
14. Publish height, entity, combat and AI snapshots.

AI therefore runs before combat and reads the previous tick's world state,
so the order of entities never changes results. Reversing or shuffling
the internal decision order produces the same state hashes. No random
numbers are used. Capture of the AI world view is skipped when no live AI
entity exists. The AI debug snapshot is still published every tick.

## Navigation

Chase and Investigate set a desired velocity. `updateEntityMotion` applies
the existing swept collision and wall slide. Simple feelers probe left,
centre and right and steer toward a clearer side. There is no pathfinding
graph.

## Data format

Enemy behaviour lives on the entity definition:

```json
"ai": {
    "sight_range": 384.0,
    "fov_degrees": 100.0,
    "alert_duration_ticks": 240,
    "reaction_delay_ticks": 18,
    "move_speed": 72.0,
    "attack_range": 220.0,
    "eye_height": 41.0,
    "feeler_length": 36.0
}
```

Unknown keys are errors. Negative and non-finite numbers are rejected.
Loads stay transactional and use the M11 JSON limits. Weapon ids still
resolve through the M12 weapon table.

## Playtesting

```bash
cmake --preset release
cmake --build --preset release
./build/release/bin/obsidian-mapview --synthetic ai --view textured
```

Windows:

```powershell
.\build\release\bin\obsidian-mapview.exe --synthetic ai --view textured
```

The map is named `AI`. Press `G` for player mode. `J` toggles AI debug:
sight cones, the current state label and the last known target position.
`E` opens the door. The east wall of the start room is solid `WALLA`
except for a 64-unit doorway at y 96-160. The closed door uses a
generated red `DOORA` texture. The west-wall switch uses a generated
`SW1A` plate. The arena has three guards, a solid pillar north of the
spawn sight line, a closed door and a raised north ledge.
