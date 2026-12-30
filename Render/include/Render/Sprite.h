// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Render {

// One directional picture of a sprite. rotation 0 applies to every view.
// rotation 1 faces the camera; later rotations proceed counter-clockwise.
struct SpriteFrameDef {
    std::string patch;
    int frame = 0;
    int rotation = 0;
    bool mirror = false;
    bool fullBright = false;
};

// Data-driven sprite. worldWidth/worldHeight of 0 use the patch size in
// world units. Resource identifiers are patch names, not game entities.
struct SpriteDef {
    std::string name;
    double worldWidth = 0.0;
    double worldHeight = 0.0;
    std::vector<SpriteFrameDef> frames;
};

// One placed billboard. z is the floor anchor. angle uses the camera yaw
// convention: degrees, 0 east, counter-clockwise.
struct SpriteInstance {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double angle = 0.0;
    int def = -1;
    int frame = 0;
    bool fullBright = false;
};

enum class AnimKind : std::uint8_t {
    Wall = 0,
    Flat,
};

struct AnimSequence {
    AnimKind kind = AnimKind::Wall;
    std::vector<std::string> frames;
    int ticksPerFrame = 8;
};

} // namespace Render
