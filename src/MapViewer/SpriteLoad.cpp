// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "SpriteLoad.h"

#include <Map/Bsp.h>

#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>

namespace Obsidian {
namespace {

[[nodiscard]] std::string upperCopy(std::string_view text)
{
    std::string out_(text);
    for (char& ch_ : out_) {
        ch_ = static_cast<char>(std::toupper(static_cast<unsigned char>(ch_)));
    }
    return out_;
}

[[nodiscard]] bool spriteExists(const Graphics::Catalog& catalog, std::string_view name)
{
    return catalog.findSprite(name) != nullptr || catalog.findPatch(name) != nullptr;
}

void addFrame(Render::SpriteDef& def, std::string patch, int frameIndex, int rotation, bool mirror)
{
    Render::SpriteFrameDef frame_;
    frame_.patch = std::move(patch);
    frame_.frame = frameIndex;
    frame_.rotation = rotation;
    frame_.mirror = mirror;
    def.frames.push_back(std::move(frame_));
}

void discoverSpriteLetter(const Graphics::Catalog& catalog, std::string_view spriteName, char frame,
                          int frameIndex, Render::SpriteDef& def, std::vector<std::string>& notes)
{
    def.name = std::string(spriteName);
    const std::string prefix_ = upperCopy(spriteName) + frame;
    const std::string any_ = prefix_ + "0";
    if (spriteExists(catalog, any_)) {
        addFrame(def, any_, frameIndex, 0, false);
        return;
    }
    bool found_ = false;
    for (int rot_ = 1; rot_ <= 8; ++rot_) {
        const std::string direct_ = prefix_ + static_cast<char>('0' + rot_);
        if (spriteExists(catalog, direct_)) {
            addFrame(def, direct_, frameIndex, rot_, false);
            found_ = true;
            continue;
        }
        bool paired_ = false;
        for (int other_ = 1; other_ <= 8; ++other_) {
            const std::string pair_ = prefix_ + static_cast<char>('0' + rot_) + frame +
                                      static_cast<char>('0' + other_);
            const std::string swapped_ = prefix_ + static_cast<char>('0' + other_) + frame +
                                         static_cast<char>('0' + rot_);
            if (spriteExists(catalog, pair_)) {
                addFrame(def, pair_, frameIndex, rot_, false);
                paired_ = true;
                found_ = true;
                break;
            }
            if (spriteExists(catalog, swapped_)) {
                addFrame(def, swapped_, frameIndex, rot_, true);
                paired_ = true;
                found_ = true;
                break;
            }
        }
        (void)paired_;
    }
    if (!found_ && frameIndex == 0) {
        notes.push_back(std::string("missing sprite ") + std::string(spriteName));
    }
}

void discoverSprite(const Graphics::Catalog& catalog, std::string_view spriteName,
                    Render::SpriteDef& def, std::vector<std::string>& notes)
{
    discoverSpriteLetter(catalog, spriteName, 'A', 0, def, notes);
}

} // namespace

bool loadViewerSpriteData(const std::filesystem::path& thingsPath,
                          const std::filesystem::path& animsPath, ViewerSpriteData& data,
                          std::string& error)
{
    data = ViewerSpriteData{};
    error.clear();
    if (!thingsPath.empty()) {
        std::ifstream in_(thingsPath);
        if (!in_) {
            error = "could not open " + thingsPath.string();
            return false;
        }
        std::string line_;
        while (std::getline(in_, line_)) {
            if (line_.empty() || line_[0] == '#') {
                continue;
            }
            std::istringstream row_(line_);
            int type_ = 0;
            std::string sprite_;
            if (!(row_ >> type_ >> sprite_)) {
                continue;
            }
            data.things[type_] = upperCopy(sprite_);
        }
    }
    if (!animsPath.empty()) {
        std::ifstream in_(animsPath);
        if (!in_) {
            error = "could not open " + animsPath.string();
            return false;
        }
        std::string line_;
        while (std::getline(in_, line_)) {
            if (line_.empty() || line_[0] == '#') {
                continue;
            }
            std::istringstream row_(line_);
            std::string kind_;
            int ticks_ = 8;
            if (!(row_ >> kind_ >> ticks_)) {
                continue;
            }
            Render::AnimSequence sequence_;
            sequence_.kind = kind_ == "flat" ? Render::AnimKind::Flat : Render::AnimKind::Wall;
            sequence_.ticksPerFrame = ticks_ > 0 ? ticks_ : 8;
            std::string frame_;
            while (row_ >> frame_) {
                sequence_.frames.push_back(upperCopy(frame_));
            }
            if (sequence_.frames.size() < 2) {
                continue;
            }
            auto sequenceName_ = [](const Render::AnimSequence& sequence) {
                std::string name_ = sequence.kind == Render::AnimKind::Flat ? "flat " : "wall ";
                name_ += sequence.frames.front();
                name_ += "..";
                name_ += sequence.frames.back();
                return name_;
            };
            for (const Render::AnimSequence& existing_ : data.animations) {
                if (existing_.kind != sequence_.kind) {
                    continue;
                }
                bool overlap_ = false;
                for (const std::string& candidate_ : sequence_.frames) {
                    for (const std::string& seen_ : existing_.frames) {
                        if (candidate_ == seen_) {
                            overlap_ = true;
                        }
                    }
                }
                if (!overlap_) {
                    continue;
                }
                const std::string note_ = "overlapping animation " + sequenceName_(existing_) +
                                          " and " + sequenceName_(sequence_);
                bool known_ = false;
                for (const std::string& existingNote_ : data.notes) {
                    if (existingNote_ == note_) {
                        known_ = true;
                    }
                }
                if (!known_) {
                    data.notes.push_back(note_);
                }
            }
            data.animations.push_back(std::move(sequence_));
        }
    }
    return true;
}

void discoverSpriteFrames(const Graphics::Catalog& catalog, std::string_view spriteName, char frame,
                          int frameIndex, Render::SpriteDef& def, std::vector<std::string>& notes)
{
    discoverSpriteLetter(catalog, spriteName, frame, frameIndex, def, notes);
}

int spriteRotationFromView(double viewAngle, double spriteYaw)
{
    double relative_ = viewAngle - spriteYaw;
    if (!std::isfinite(relative_)) {
        relative_ = 0.0;
    }
    relative_ += 22.5;
    relative_ = std::fmod(relative_, 360.0);
    if (!std::isfinite(relative_)) {
        relative_ = 0.0;
    }
    if (relative_ < 0.0) {
        relative_ += 360.0;
    }
    if (relative_ >= 360.0) {
        relative_ = 0.0;
    }
    int rotation_ = 1 + static_cast<int>(relative_ / 45.0);
    if (rotation_ < 1) {
        rotation_ = 1;
    }
    if (rotation_ > 8) {
        rotation_ = 8;
    }
    return rotation_;
}

void buildMapSprites(const Map::Level& level, const Graphics::Catalog& catalog,
                     const ViewerSpriteData& data, std::vector<Render::SpriteDef>& defs,
                     std::vector<Render::SpriteInstance>& sprites, std::vector<std::string>& notes,
                     std::vector<int>* thingTypes)
{
    defs.clear();
    sprites.clear();
    if (thingTypes != nullptr) {
        thingTypes->clear();
    }
    std::unordered_map<std::string, int> index_;
    for (const Map::Thing& thing_ : level.things()) {
        const auto found_ = data.things.find(static_cast<int>(thing_.type));
        if (found_ == data.things.end()) {
            continue;
        }
        const std::string& name_ = found_->second;
        int defIndex_ = -1;
        const auto existing_ = index_.find(name_);
        if (existing_ != index_.end()) {
            defIndex_ = existing_->second;
        } else {
            Render::SpriteDef def_;
            discoverSprite(catalog, name_, def_, notes);
            if (def_.frames.empty()) {
                index_[name_] = -1;
                continue;
            }
            defIndex_ = static_cast<int>(defs.size());
            index_[name_] = defIndex_;
            defs.push_back(std::move(def_));
        }
        if (defIndex_ < 0) {
            continue;
        }
        Render::SpriteInstance sprite_;
        sprite_.x = static_cast<double>(thing_.x);
        sprite_.y = static_cast<double>(thing_.y);
        sprite_.angle = static_cast<double>(thing_.angle);
        sprite_.def = defIndex_;
        sprite_.z = 0.0;
        if (const auto sector_ = Map::findSector(level, sprite_.x, sprite_.y)) {
            if (*sector_ < level.sectors().size()) {
                sprite_.z = static_cast<double>(level.sectors()[*sector_].floorHeight);
            }
        }
        sprites.push_back(sprite_);
        if (thingTypes != nullptr) {
            thingTypes->push_back(static_cast<int>(thing_.type));
        }
    }
}

} // namespace Obsidian
