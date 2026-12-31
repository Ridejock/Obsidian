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
6. Process player movement and gravity, then other entity motion.
7. Record M10 crossing-trigger events for the next tick.
8. Detect overlap events from trigger volumes.
9. Combat. Cooldowns and weapon animation advance. Fire is processed once.
   Hitscan queues `DamageEvent` values. Damage is applied in target
   `EntityId` order, then source `EntityId`. Health clamps at 0. Death
   fires exactly once, emits a death event, and makes the collider
   non-solid in this same phase. The corpse stays as a non-solid visual.
   Further damage to a dead entity is ignored and counted.
10. Update animation and lifetime counters.
11. Process destruction requests.
12. Publish the height, entity and combat snapshots.

Combat therefore runs after movers, movement and triggers, and before
deferred destruction. Impact sparks queued in step 9 spawn at the next
tick's create phase.

## Hitscan

The shot is one analytic ray from the shooter's eye along yaw. M12 has no
autoaim and no pitch. Walls and closed or partly open portals block using
the current `Simulation::World` heights. A two-sided line is passable only
when the ray height lies inside the vertical opening between the higher
floor and the lower ceiling.

Entities are vertical cylinders. The ray hits a cylinder only when the hit
point's `z` is inside `[z, z+height]`. The nearest hit along the ray wins.
Equal `t` within `1e-9` breaks ties by lower `EntityId` (index, then
generation). The shooter never hits itself. Corpses, non-solid entities
and trigger volumes are not targets.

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
