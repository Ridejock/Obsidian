// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Render/Sprite.h>
#include <View/Camera.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace BenchScenes {

struct SceneSpec {
    std::string name;
    std::string description;
    std::vector<std::byte> wad;
    std::string mapName = "MAP01";
    std::vector<Render::SpriteDef> spriteDefs;
    std::vector<Render::SpriteInstance> sprites;
    View::Camera origin;
    double yawStep = 0.0;
    double moveX = 0.0;
    double moveY = 0.0;
};

[[nodiscard]] std::vector<std::string> sceneNames();
[[nodiscard]] bool loadScene(std::string_view name, SceneSpec& scene, std::string& error);
[[nodiscard]] View::Camera cameraAt(const SceneSpec& scene, int frame, int frames);

} // namespace BenchScenes
