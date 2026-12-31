# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

add_executable(SimulationTests
    TestMain.cpp
    WorldTests.cpp
    CollisionTests.cpp
    MovementTests.cpp
    InteractiveTests.cpp
    EntityTests.cpp
    CombatTests.cpp
    AiTests.cpp
    InventoryTests.cpp
)
target_link_libraries(SimulationTests PRIVATE Obsidian::Simulation)
obsidian_set_warnings(SimulationTests)
add_test(NAME SimulationTests COMMAND SimulationTests)
