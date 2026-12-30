# M11 entity system

M11 adds a lightweight, data-driven entity architecture. Components are
plain data. Systems implement behaviour. There is no third-party ECS, no
virtual `Update()` on every entity, and no mandatory base entity class.

## Architecture

```
Entity Registry
      |
      v
Simulation Snapshot
      |
      v
Sprite Instance Adapter
      |
      v
Existing Render Library
      |
      v
RasterForge
```

`Simulation` owns identity, components, collision, and the authoritative
tick. The renderer never receives mutable entity access. `Content` loads
JSON definitions into plain `Simulation::EntityDefinition` values. JSON
types stay inside `Content/src`.

Components:

| Component | Role |
| --- | --- |
| Transform | Position and orientation |
| Collider | Radius, height, solid or overlap-only |
| Motion | Velocity, gravity, grounded |
| Visual | Sprite name, animation, full-bright |
| Identity | Resolved definition id |
| Lifetime | Optional expiration in ticks |
| Trigger | Overlap event source |
| Script | Optional patrol for the moving test actor |

The player is an entity. `PlayerState` keeps controller-only fields such as
velocity, grounded, eye offset, and step state. The registry `Transform` is
the only authoritative player position. `Simulator::player()` publishes a
snapshot of that transform.

## Handles

```cpp
struct EntityId {
    std::uint32_t index;
    std::uint32_t generation;
    constexpr auto operator<=>(const EntityId&) const = default;
};
```

Generation 0 is invalid. Destroying an entity increments the slot
generation. If the generation would wrap past `UINT32_MAX`, the slot is
retired and never reused. `setWorld` resets the registry and bumps every
generation, so handles from the previous map are stale.

Live entities iterate in ascending index order. Creation and destruction
during a tick are queued and applied only at the documented safe points.

## Definition schema

`schema_version` must be 1. Unknown keys are errors. Each definition needs
a unique `id`. Components are optional.

```json
{
    "schema_version": 1,
    "id": "industrial_lamp",
    "components": {
        "collider": { "radius": 12.0, "height": 48.0, "solid": true },
        "motion": { "gravity": true },
        "visual": { "sprite": "LAMP", "animation": "idle", "full_bright": true }
    }
}
```

Numeric ranges: radius and height in `(0, 1024]`, lifetime ticks in
`(0, 1000000]`. Malformed files report the file, JSON path, and reason.
Missing sprite resources are handled by the viewer the same way as other
missing graphics: the entity still exists, and a diagnostic is printed.

Ids are resolved when definitions load. Hot loops use dense `DefinitionId`
values.

JSON is parsed by a small strict reader in `Content`. The project does not
vendor a JSON library, and adding one for this schema would be larger than
the reader. NaN, infinity, trailing garbage, wrong types, and duplicate
ids are rejected. `LoadLimits` caps nesting depth, document bytes, array
length, and object member count. A failed load is transactional: the
returned definition table is empty. Whitespace is RFC 8259 only: space,
tab, LF, and CR. `\uXXXX` escapes, including surrogate pairs, decode to
UTF-8. Integer fields must be integral and in range; `1.5` and `1e30` are
errors. Floor attachment is an explicit `attach.floor` flag, independent of
having a collider. A definition with no `attach` flag attaches when it has
gravity, or when it has a visual but no lifetime and no trigger. A raw
`SpawnRequest` has no default attachment.

## Tick order

Every 120 Hz tick runs in this order:

1. Process queued creation requests, including periodic effects.
2. Consume player commands.
3. Resolve M10 interaction requests. Walk-over events recorded on the
   previous tick run here, ordered by segment index.
4. Update active sector movers.
5. Resolve support, carry, and obstruction for the player and other
   grounded physical entities.
6. Process player movement and gravity, then other entity motion in
   ascending index order.
7. Record M10 crossing-trigger events for the next tick.
8. Detect overlap events from trigger volumes. Each pair emits Enter once
   and Exit when the overlap ends or either entity is destroyed. Stay is
   optional and is emitted only when the trigger sets `stay` / `stayEvents`.
   Events are ordered by trigger index, then other index.
9. Update animation and lifetime counters.
10. Process destruction requests.
11. Publish the height snapshot and the entity snapshot.

M10 behaviour is unchanged when no extra entities are present. Walk-over
still fires on the following tick. Closing doors still reverse instead of
crushing.

## Collision

Solid cylinders block movement. Overlap-only entities never block. Tangent
contact is not overlap: a gap of exactly `2r` between two bodies is
passable. Vertical intervals use an open rule: bodies that only touch at a
shared plane do not overlap.

The player cannot stand on an entity in M11. An entity blocks only when
the vertical intervals overlap. The swept test uses the M9 slide and clip
solver, treating an entity as a circular obstacle so a body wedged between
a wall and a barrel stays jitter-free.

Queries are brute force: radius, overlap, nearest, and a read-only ray.
Spatial partitioning is deferred.

A closing door considers the player and every solid entity whose footprint
strictly enters the sector. Lifts carry grounded entities with the M10
support rules, including the stationary-floor tie.

## Playtesting

Synthetic entity playground, no WAD required:

```bash
cmake --preset release
cmake --build --preset release
./build/release/bin/obsidian-mapview --synthetic entities --view textured
```

Windows:

```powershell
.\build\release\bin\obsidian-mapview.exe --synthetic entities --view textured
```

The map is named `ENTITIES`. Press `G` for player mode. Walk into the
solid lamp and crate. The fern is non-solid. The drone patrols the start
room. The pad is a trigger volume; `I` shows the overlap count. A spark
spawns on a timer and expires. One crate rides the lift. One crate sits
in the doorway and should reverse a closing door.

Local DOOM2 playtest, using a WAD that is never committed:

```bash
./build/release/bin/obsidian-mapview --view textured --map MAP01 assets/DOOM2.WAD
```

```powershell
.\build\release\bin\obsidian-mapview.exe --view textured --map MAP01 assets\DOOM2.WAD
```

Press `G`, then walk into barrels and columns. `data/doom-entity-things.txt`
maps a documented subset of decoration types onto the same component
vocabulary. Monsters and pickups stay static sprites. Sprite names refer
to the local WAD at runtime.

Spectator mode and `obsidian-bench` keep the M8–M10 static sprite path, so
those frame hashes stay byte-identical.
