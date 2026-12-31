# M14 inventory, pickups and projectiles

M14 adds weapon ownership, shared ammunition reserves, trigger pickups and
swept projectiles. Simulation stays headless and deterministic. Rendering
consumes immutable snapshots. RasterForge still knows nothing about gameplay.

## Inventory

The player entity carries an `Inventory`. It stores owned weapon ids, the
current slot, a pending switch and ammunition reserves indexed by ammo type.
Weapons that share an ammo type draw from the same reserve. Each ammo type
has a maximum. Enemies keep the M13 per-weapon ammo counter and do not use
inventory.

Weapon definitions may add `kind` (`hitscan` or `projectile`), `ammo_type`,
`slot` (1-9), `switch_ticks` and a `projectile` object. Weapons without
`ammo_type` keep the M12 per-weapon counter so existing combat tests stay
valid.

Switching to an owned slot starts `switch_ticks`. The player cannot fire
while a switch is in progress. Selecting an unowned slot is ignored. `Q`
cycles to the next owned slot.

Auto-switch: if fire is requested, or at the start of combat, and the
current weapon's reserve is below `ammo_per_shot`, the inventory requests
the next owned slot, wrapping from the current slot, that has enough ammo.
The switch delay still applies. If no owned weapon can fire, the empty
weapon stays selected and the shot does nothing.

## Pickups

Pickups are M11 trigger entities with a `pickup` component. Kinds are
`health`, `ammo` and `weapon`. Rules live in JSON: amount, optional cap,
`consume_when_full`, `overheal`, and for weapons the granted id plus ammo.

A pickup is consumed at most once. The lowest eligible `EntityId` wins,
not merely the lowest overlapping id. An overlapping actor that cannot
actually receive the pickup, for example a full-health actor when
`consume_when_full` is false, is not eligible. A health pickup requires a
living entity with `Health`. Ammo and weapon pickups require `Inventory`.
If every overlapping actor is at the cap and `consume_when_full` is false,
the pickup stays. A weapon pickup grants the weapon and the configured ammo.

Ammo grants use the type that actually receives the rounds. A weapon pickup
without `ammo_type` uses the weapon's ammo type. The cap is the ammo-type
maximum, or the smaller of that maximum and an explicit pickup
`ammo_maximum`. Starting ammo, default grants, ammo pickups, weapon pickups
and direct grants all clamp to that maximum. Content validation rejects a
weapon whose `starting_ammo` is above its ammo type maximum.

Respawn is out of scope.

## Projectiles

A projectile weapon spawns a projectile entity at fire time. The entity
carries owner, speed, damage, collision radius, height, remaining lifetime
in ticks and a spawn sequence. Projectiles appear in the entity snapshot
and are drawn as generated placeholder sprites.

Each tick the projectile cylinder is swept continuously against walls,
closed or moving doors, sector floor and ceiling openings, and entity
cylinders. The earliest time of impact wins. At equal distance a wall beats
an entity, matching M12. The owner is never hit. Dead entities and
non-solid volumes neither hit nor block. Fast shots therefore cannot tunnel
through a thin linedef.

In the contact band, including exact tangency, a wall or cylinder blocks
only when the motion points toward that wall or cylinder center. Parallel
or away motion is allowed. Any closing component keeps the surface in the
sweep, so a projectile that starts just off a wall cannot tunnel through it.

Lifetime expiry destroys the projectile with no damage.

## Timers

Every simulation timer advances exactly once per 120 Hz tick: weapon
cooldown and fire animation, weapon switch delay, projectile lifetime,
entity lifetime, AI alert and reaction delays, door and lift wait timers,
door retrigger cooldown, damage flash, and periodic effect periods.

## Tick order

Every 120 Hz tick runs in this order:

1. Process queued creation requests, including periodic effects.
2. Capture the previous tick's world heights and actor poses for AI.
3. Consume player commands, including weapon slot and cycle requests.
4. Resolve M10 interaction requests.
5. Update active sector movers.
6. Resolve support, carry and obstruction.
7. AI.
8. Player movement, then other entity motion. Projectiles are skipped here.
9. Record M10 crossing-trigger events for the next tick.
10. Detect overlap events.
11. Pickups consume from this tick's overlaps.
12. Combat. Switch delay and cooldowns advance. Hitscan shots queue damage.
    Projectile weapons spawn a projectile immediately so it can move later
    in the same tick. Hitscan damage is applied before projectiles move.
13. Projectile movement. Sweeps run for every live shot. Entity impacts are
    then resolved in projectile `EntityId` order, then spawn sequence, then
    target id. Each impact queues M12 damage and applies it before the next
    impact, so a target killed by an earlier shot does not absorb a later
    one. The later projectile continues along its remaining path. Dead
    bodies do not block that continuation.
14. Update animation and lifetime counters.
15. Process destruction requests.
16. Publish height, entity, combat and AI snapshots.

Projectile movement is its own step after combat and before animation.
Hitscan remains instantaneous. Impact sparks queued here spawn at the next
tick's create phase.

## Clear shot

AI enemies may use projectile weapons. The clear-shot check then sweeps the
projectile cylinder from the muzzle. The shot is allowed only when the
first hit is the player. A wall, door or another entity, including the
projectile radius clipping a nearby body, blocks the shot.

## Data formats

Ammo types:

```json
{
    "schema_version": 1,
    "ammo_types": [
        { "id": "bullets", "maximum": 200 }
    ]
}
```

Pickup component:

```json
"pickup": {
    "kind": "health",
    "amount": 25.0,
    "maximum": 100.0,
    "consume_when_full": false,
    "overheal": false
}
```

Unknown keys, negative or non-finite numbers, and unknown references are
errors. After weapons, ammo types, damage types and entity definitions
load, cross-references are checked. An unknown weapon `ammo_type`, pickup
`weapon` or pickup `ammo_type` rejects the whole load. Only an omitted
weapon `ammo_type` means legacy per-weapon ammunition. Loads stay
transactional and use the M11 JSON limits.

## Playtesting

```bash
cmake --preset release
cmake --build --preset release
./build/release/bin/obsidian-mapview --synthetic arsenal --view textured
```

Windows:

```powershell
git fetch
git switch cursor/m14-inventory-projectiles-e25a
cmake --build build\release
.\build\release\bin\obsidian-mapview.exe --synthetic arsenal --view textured
```

The map is named `ARSENAL`. Press `G` for player mode. `1` selects the
pistol, `2` the rocket launcher after it is picked up, and `Q` cycles owned
weapons. Walk over the health pack, ammo pack and launcher. `E` opens the
door. Fire at the east wall to confirm a fast bolt stops on the linedef.
Guards in the east room fire projectile bolts. The HUD shows health, current
weapon, ammo and reserve.
