// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Activate.h>
#include <Simulation/Clock.h>
#include <Simulation/Collision.h>
#include <Simulation/Config.h>
#include <Simulation/Entity.h>
#include <Simulation/Mover.h>
#include <Simulation/Player.h>
#include <Simulation/Registry.h>
#include <Simulation/World.h>

#include <string>
#include <string_view>
#include <vector>

namespace Simulation {

// Headless player simulation. Independent of SDL, RasterForge, and the renderer.
class Simulator {
public:
    explicit Simulator(SimulationConfig config = {});

    void setConfig(const SimulationConfig& config);
    [[nodiscard]] const SimulationConfig& config() const { return m_config; }

    void setWorld(World world);
    [[nodiscard]] const World& world() const { return m_world; }
    [[nodiscard]] const HeightSnapshot& snapshot() const { return m_world.snapshot; }

    void setDefinitions(DefinitionTable definitions);
    [[nodiscard]] const DefinitionTable& definitions() const { return m_definitions; }
    [[nodiscard]] EntityRegistry& registry() { return m_registry; }
    [[nodiscard]] const EntityRegistry& registry() const { return m_registry; }
    [[nodiscard]] const EntitySnapshot& entitySnapshot() const { return m_entitySnapshot; }
    [[nodiscard]] EntityId playerId() const { return m_registry.player(); }

    // Immediate spawn for tests and map setup. During a tick, use queueSpawn.
    [[nodiscard]] EntityId spawnEntity(const SpawnRequest& request);
    [[nodiscard]] EntityId spawnDefinition(std::string_view contentId, Transform transform);
    void queueSpawn(SpawnRequest request);
    void queueDestroy(EntityId id);
    void queueEffect(std::string_view contentId, Transform transform, int periodTicks);
    void publishEntities();

    // Places the player at (x, y) with the given yaw. Feet snap to the support
    // floor. Returns false when the world is unusable or the pose is invalid.
    [[nodiscard]] bool spawn(double x, double y, double yaw);

    void setPlayer(const PlayerState& player);
    [[nodiscard]] const PlayerState& player() const;
    [[nodiscard]] const PlayerState& previousPlayer() const { return m_previous; }

    void tick(const MoveCommand& command);
    void tick(const MoveCommand& command, CommandLog& log);

    // Replay a recorded stream from the current state.
    void replay(const CommandLog& log);

    [[nodiscard]] CameraPose cameraPose() const;
    [[nodiscard]] CameraPose interpolatedCamera(double alpha) const;

    [[nodiscard]] FixedClock& clock() { return m_clock; }
    [[nodiscard]] const FixedClock& clock() const { return m_clock; }

private:
    void refreshSupport();
    void applyVertical(double dt);
    void applyHorizontal(const MoveCommand& command, double dt);
    void pullPlayerFromRegistry();
    void pushPlayerToRegistry();
    void spawnPeriodicEffects();

    SimulationConfig m_config;
    World m_world;
    PlayerState m_player;
    PlayerState m_previous;
    FixedClock m_clock;
    std::vector<double> m_previousFloors;
    std::vector<double> m_previousCeilings;
    bool m_useHeld = false;
    DefinitionTable m_definitions;
    EntityRegistry m_registry;
    EntitySnapshot m_entitySnapshot;
    struct PeriodicEffect {
        DefinitionId definition = kInvalidDefinition;
        Transform transform;
        int periodTicks = 0;
        int remaining = 0;
    };
    std::vector<PeriodicEffect> m_effects;
    mutable PlayerState m_playerView;
};

} // namespace Simulation
