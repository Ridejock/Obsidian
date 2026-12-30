// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Graphics/Catalog.h>
#include <Map/Level.h>
#include <Render/Sprite.h>

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace Obsidian {

struct ViewerSpriteData {
    std::unordered_map<int, std::string> things;
    std::vector<Render::AnimSequence> animations;
    std::vector<std::string> notes;
};

// Loads thing mappings and animation sequences. Overlapping sequences of the
// same kind are all kept. Each overlap is reported once in data.notes with
// both sequence names. The first sequence in the file wins when a frame
// belongs to more than one sequence.
[[nodiscard]] bool loadViewerSpriteData(const std::filesystem::path& thingsPath,
                                        const std::filesystem::path& animsPath,
                                        ViewerSpriteData& data, std::string& error);

void buildMapSprites(const Map::Level& level, const Graphics::Catalog& catalog,
                     const ViewerSpriteData& data, std::vector<Render::SpriteDef>& defs,
                     std::vector<Render::SpriteInstance>& sprites, std::vector<std::string>& notes,
                     std::vector<int>* thingTypes = nullptr);

// Discovers rotation frames for one animation letter. rotation 0 is the
// any-angle lump; otherwise rotations 1-8 and mirrored pairs are used.
void discoverSpriteFrames(const Graphics::Catalog& catalog, std::string_view spriteName, char frame,
                          int frameIndex, Render::SpriteDef& def, std::vector<std::string>& notes);

// Doom-style 8-way rotation from the camera-relative angle. rotation 1 faces
// the camera. Independent of simulation ticks.
[[nodiscard]] int spriteRotationFromView(double viewAngle, double spriteYaw);

} // namespace Obsidian
