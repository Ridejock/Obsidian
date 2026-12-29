# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

add_executable(GraphicsTests
    TestMain.cpp
    PaletteTests.cpp
    ColormapTests.cpp
    FlatTests.cpp
    PatchTests.cpp
    TextureTests.cpp
    CatalogTests.cpp
)
target_link_libraries(GraphicsTests PRIVATE Obsidian::Graphics)
obsidian_set_warnings(GraphicsTests)
add_test(NAME GraphicsTests COMMAND GraphicsTests)
