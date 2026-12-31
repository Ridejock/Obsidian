# M12 combat foundation

M12 adds data-driven health, weapons, hitscan attacks, damage events and
death. Simulation stays headless. Rendering consumes immutable snapshots.
RasterForge still knows nothing about gameplay.

## Components

`Health` stores current and maximum hit points plus alive/dead state.
`Weapon` stores the resolved weapon id, ammunition, cooldown in ticks and
the animation state `idle`, `fire` or `cooldown`. Both follow the M11
plain-data component style. There is no virtual update and no third-party
ECS.

Weapon definitions and damage-type names are versioned JSON loaded by
`Content`. Unknown keys are errors. A failed load is transactional.
Simulation sees only plain structs. Public headers contain no JSON.

## Data formats

Damage types:

```json
{
    "schema_version": 1,
    "damage_types": ["generic", "bullet", "melee"]
}
```

Weapons:

```json
{
    "schema_version": 1,
    "id": "test_pistol",
    "damage": 12.0,
    "range": 1024.0,
    "cooldown_ticks": 30,
    "ammo_per_shot": 1,
    "starting_ammo": 40,
    "damage_type": "bullet",
    "fire_ticks": 8,
    "impact_effect": "impact_spark"
}
```

Entity definitions may add:

```json
"health": { "maximum": 24.0, "death_animation": "death" },
"weapon": { "id": "test_pistol" }
```

Damage type names resolve to compact ids at load. Weapon ids resolve when
an entity is spawned.

## Tick order

Every 120 Hz tick runs in this order:

1. Process queued creation requests, including periodic effects.
2. Consume player commands, including the fire flag.
3. Resolve M10 interaction requests.
4. Update active sector movers.
5. Resolve support, carry and obstruction.
6. AI writes intent from the previous tick's world state. See `docs/m13-ai.md`.
7. Process player movement and gravity, then other entity motion.
8. Record M10 crossing-trigger events for the next tick.
9. Detect overlap events from trigger volumes.
10. Combat. Cooldowns and weapon animation advance. Fire is processed once.
   Hitscan queues `DamageEvent` values. Damage is applied in tick order,
   then source `EntityId`, then the per-source sequence number assigned
   when the event is queued, then target `EntityId`. That sequence is the
   source's fire order. Insertion order across systems is never used.
   Health clamps at 0. Death
   fires exactly once, emits a death event, and makes the collider
   non-solid in this same phase. The corpse stays as a non-solid visual.
   Further damage to a dead entity is ignored and counted.
11. Update animation and lifetime counters.
12. Process destruction requests.
13. Publish the height, entity, combat and AI snapshots.

Combat therefore runs after movers, AI, movement and triggers, and before
deferred destruction. Impact sparks queued in the combat step spawn at the
next tick's create phase.

## Hitscan

The shot is one analytic ray from the shooter's eye along yaw. M12 has no
autoaim and no pitch. Walls and closed or partly open portals block using
the current `Simulation::World` heights. A two-sided line is passable only
when the ray height lies inside the vertical opening between the higher
floor and the lower ceiling.

Entities are vertical cylinders. The ray hits a cylinder only when the hit
point's `z` is inside `[z, z+height]`. Tangent contact is not a hit; a
graze is rejected with the solver `contactTolerance` band. A ray that
starts on, or numerically at, a blocking line is blocked at `t = 0` only
when it points into the blocking side. A ray fired away from that line
into free space is not blocked. The nearest hit along the ray wins. When a wall or
door and an entity meet at the same distance within `1e-9`, the wall
wins. Equal entity `t` values break ties by lower `EntityId` (index, then
generation). The shooter never hits itself. Corpses, non-solid entities
and trigger volumes are not targets.

Non-finite or negative queued damage is rejected and counted. Weapon
damage is validated at load.

Firing uses held or edge input processed once per tick. A shot requires
`cooldown <= 0` and enough ammunition. Input spam inside one tick cannot
fire twice.

## Playtesting

```bash
cmake --preset release
cmake --build --preset release
./build/release/bin/obsidian-mapview --synthetic combat --view textured
```

The map is named `COMBAT`. Press `G` for player mode. Left mouse or Ctrl
fires. `I` shows health, ammo, cooldown, the last ray and recent combat
events. `H` draws the last hitscan ray in the map or wireframe view.

The arena has a short dummy, a tall dummy, a floating dummy, a dummy
pressed against the west wall, overlapping dummies, a closed door, a lift
and a raised north ledge.
