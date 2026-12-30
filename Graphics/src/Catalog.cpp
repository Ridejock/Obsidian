// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Graphics/Catalog.h>

#include "CheckedSize.h"
#include "Names.h"

#include <Resources/BinaryReader.h>
#include <Resources/Text.h>

#include <format>
#include <limits>
#include <optional>
#include <unordered_map>
#include <utility>

namespace Graphics {
namespace {

void addDiagnostic(std::vector<Diagnostic>& diagnostics, std::string resource, std::string reason)
{
    diagnostics.push_back(Diagnostic{std::move(resource), std::move(reason)});
}

[[nodiscard]] bool isDigits(std::string_view text)
{
    if (text.empty()) {
        return false;
    }
    for (char ch_ : text) {
        if (ch_ < '0' || ch_ > '9') {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool matchMarker(std::string_view name, char family, std::string_view suffix)
{
    const std::string upper_ = asciiUpperCopy(name);
    const std::string start_ = std::string(1, family) + "_" + std::string(suffix);
    const std::string doubled_ = std::string(2, family) + "_" + std::string(suffix);
    if (upper_ == start_ || upper_ == doubled_) {
        return true;
    }
    const std::string tail_ = std::string("_") + std::string(suffix);
    if (upper_.size() >= 2 + tail_.size() && upper_.front() == family && upper_.ends_with(tail_)) {
        return isDigits(std::string_view(upper_).substr(1, upper_.size() - 1 - tail_.size()));
    }
    return false;
}

[[nodiscard]] bool isFlatStart(std::string_view name)
{
    return matchMarker(name, 'F', "START");
}

[[nodiscard]] bool isFlatEnd(std::string_view name)
{
    return matchMarker(name, 'F', "END");
}

[[nodiscard]] bool isPatchStart(std::string_view name)
{
    return matchMarker(name, 'P', "START");
}

[[nodiscard]] bool isPatchEnd(std::string_view name)
{
    return matchMarker(name, 'P', "END");
}

[[nodiscard]] bool isSpriteStart(std::string_view name)
{
    return matchMarker(name, 'S', "START");
}

[[nodiscard]] bool isSpriteEnd(std::string_view name)
{
    return matchMarker(name, 'S', "END");
}

struct NamedBytes {
    std::string name;
    std::span<const std::byte> bytes;
};

void collectRange(const Resources::WadArchive& archive, bool (*isStart)(std::string_view),
                  bool (*isEnd)(std::string_view), std::vector<NamedBytes>& out,
                  std::vector<Diagnostic>& diagnostics, std::string_view kind)
{
    int depth_ = 0;
    bool sawStart_ = false;
    const auto& lumps_ = archive.lumps();
    for (std::size_t i_ = 0; i_ < lumps_.size(); ++i_) {
        const std::string_view name_ = lumps_[i_].name;
        if (isStart(name_)) {
            ++depth_;
            sawStart_ = true;
            continue;
        }
        if (isEnd(name_)) {
            if (depth_ > 0) {
                --depth_;
            }
            continue;
        }
        if (depth_ > 0) {
            out.push_back(NamedBytes{lumps_[i_].name, archive.lumpData(i_)});
        }
    }
    if (sawStart_ && depth_ > 0) {
        addDiagnostic(diagnostics, std::string(kind), "marker range is missing its end marker");
    }
}

[[nodiscard]] std::optional<std::span<const std::byte>>
findLastLump(const Resources::ResourceManager& resources, std::string_view name)
{
    Resources::ResourceView view_;
    if (resources.find(name, view_) != Resources::NameLookup::Found) {
        return std::nullopt;
    }
    return view_.bytes();
}

[[nodiscard]] std::optional<std::vector<std::string>>
decodePnames(std::span<const std::byte> data, GraphicsError& error, GraphicsLimits limits)
{
    error = GraphicsError{};
    if (data.size() < 4) {
        error.code = GraphicsErrorCode::Truncated;
        error.reason = "truncated PNAMES header";
        return std::nullopt;
    }
    Resources::BinaryReader reader_(data);
    std::int32_t count_ = 0;
    if (!reader_.readI32LE(count_)) {
        error.code = GraphicsErrorCode::Truncated;
        error.reason = "truncated PNAMES header";
        return std::nullopt;
    }
    if (count_ < 0) {
        error.code = GraphicsErrorCode::Malformed;
        error.offset = 0;
        error.reason = "negative PNAMES count";
        return std::nullopt;
    }
    const auto countSize_ = static_cast<std::size_t>(count_);
    if (countSize_ > limits.maxPnames) {
        error.code = GraphicsErrorCode::LimitExceeded;
        error.reason = "PNAMES count exceeds the configured limit";
        return std::nullopt;
    }
    if (mulWouldOverflow(countSize_, 8u) || addWouldOverflow(4u, countSize_ * 8u) ||
        4u + countSize_ * 8u > data.size()) {
        error.code = GraphicsErrorCode::Truncated;
        error.offset = 4;
        error.reason = "truncated PNAMES table";
        return std::nullopt;
    }

    std::vector<std::string> names_;
    names_.reserve(countSize_);
    for (std::size_t i_ = 0; i_ < countSize_; ++i_) {
        std::byte raw_[8] = {};
        if (!reader_.readBytes(raw_)) {
            error.code = GraphicsErrorCode::Truncated;
            error.reason = "truncated PNAMES entry";
            return std::nullopt;
        }
        names_.push_back(decodeName8(raw_));
    }
    return names_;
}

[[nodiscard]] std::size_t patchDecodedBytes(const Patch& patch)
{
    std::size_t bytes_ = 0;
    for (const PatchColumn& column_ : patch.columns()) {
        if (addWouldOverflow(bytes_, sizeof(PatchColumn))) {
            return std::numeric_limits<std::size_t>::max();
        }
        bytes_ += sizeof(PatchColumn);
        for (const PatchPost& post_ : column_.posts) {
            if (addWouldOverflow(bytes_, sizeof(PatchPost)) ||
                addWouldOverflow(bytes_ + sizeof(PatchPost), post_.pixels.size())) {
                return std::numeric_limits<std::size_t>::max();
            }
            bytes_ += sizeof(PatchPost) + post_.pixels.size();
        }
    }
    return bytes_;
}

[[nodiscard]] bool decodeTextureLump(std::span<const std::byte> data, std::string_view lumpName,
                                     std::vector<TextureDef>& out,
                                     std::vector<Diagnostic>& diagnostics, GraphicsError& error,
                                     GraphicsLimits limits)
{
    error = GraphicsError{};
    if (data.size() < 4) {
        error.code = GraphicsErrorCode::Truncated;
        error.reason = std::format("truncated {} header", lumpName);
        return false;
    }
    Resources::BinaryReader reader_(data);
    std::int32_t count_ = 0;
    if (!reader_.readI32LE(count_) || count_ < 0) {
        error.code = count_ < 0 ? GraphicsErrorCode::Malformed : GraphicsErrorCode::Truncated;
        error.reason = std::format("invalid {} texture count", lumpName);
        return false;
    }
    const auto countSize_ = static_cast<std::size_t>(count_);
    if (countSize_ > limits.maxTextures) {
        error.code = GraphicsErrorCode::LimitExceeded;
        error.reason = std::format("{} texture count exceeds the configured limit", lumpName);
        return false;
    }
    if (mulWouldOverflow(countSize_, 4u) || addWouldOverflow(4u, countSize_ * 4u) ||
        4u + countSize_ * 4u > data.size()) {
        error.code = GraphicsErrorCode::Truncated;
        error.reason = std::format("truncated {} offset table", lumpName);
        return false;
    }

    std::vector<std::int32_t> offsets_(countSize_);
    for (std::size_t i_ = 0; i_ < countSize_; ++i_) {
        if (!reader_.readI32LE(offsets_[i_])) {
            error.code = GraphicsErrorCode::Truncated;
            error.reason = std::format("truncated {} offset", lumpName);
            return false;
        }
    }

    for (std::size_t i_ = 0; i_ < countSize_; ++i_) {
        auto rejectEntry = [&](std::string_view name, std::string_view detail) {
            if (name.empty()) {
                addDiagnostic(diagnostics, std::string(lumpName),
                              std::format("{} entry {}: {}", lumpName, i_, detail));
            } else {
                addDiagnostic(diagnostics, std::string(lumpName),
                              std::format("{} entry {} \"{}\": {}", lumpName, i_,
                                          Resources::escapeLumpName(name), detail));
            }
        };

        if (offsets_[i_] < 0) {
            rejectEntry({}, "negative offset");
            continue;
        }
        const auto offset_ = static_cast<std::size_t>(offsets_[i_]);
        constexpr std::size_t kHeader = 22;
        std::string entryName_;
        if (offset_ <= data.size() && data.size() - offset_ >= 8) {
            entryName_ = decodeName8(data.data() + offset_);
        }
        if (offset_ > data.size() || addWouldOverflow(offset_, kHeader) ||
            offset_ + kHeader > data.size()) {
            rejectEntry(entryName_, "header is truncated");
            continue;
        }
        if (!reader_.seek(offset_)) {
            rejectEntry(entryName_, "offset is invalid");
            continue;
        }

        std::byte nameBytes_[8] = {};
        std::int32_t masked_ = 0;
        std::int16_t width_ = 0;
        std::int16_t height_ = 0;
        std::int32_t columnDirectory_ = 0;
        std::int16_t patchCount_ = 0;
        if (!reader_.readBytes(nameBytes_) || !reader_.readI32LE(masked_) ||
            !reader_.readI16LE(width_) || !reader_.readI16LE(height_) ||
            !reader_.readI32LE(columnDirectory_) || !reader_.readI16LE(patchCount_)) {
            rejectEntry(entryName_, "header is truncated");
            continue;
        }
        (void)masked_;
        (void)columnDirectory_;
        entryName_ = decodeName8(nameBytes_);
        if (width_ <= 0 || height_ <= 0) {
            rejectEntry(entryName_, "non-positive dimensions");
            continue;
        }
        if (width_ > limits.maxTextureWidth || height_ > limits.maxTextureHeight) {
            rejectEntry(entryName_, "exceeds dimension limits");
            continue;
        }
        if (patchCount_ < 0) {
            rejectEntry(entryName_, "negative patch count");
            continue;
        }
        const auto patchCountSize_ = static_cast<std::size_t>(patchCount_);
        if (patchCountSize_ > limits.maxPatchesPerTexture) {
            rejectEntry(entryName_, "exceeds the patch-count limit");
            continue;
        }
        if (mulWouldOverflow(patchCountSize_, 10u) ||
            addWouldOverflow(offset_ + kHeader, patchCountSize_ * 10u) ||
            offset_ + kHeader + patchCountSize_ * 10u > data.size()) {
            rejectEntry(entryName_, "patch list is truncated");
            continue;
        }

        TextureDef def_;
        def_.name = entryName_;
        def_.width = width_;
        def_.height = height_;
        def_.patches.reserve(patchCountSize_);
        bool truncatedPatch_ = false;
        for (std::size_t p_ = 0; p_ < patchCountSize_; ++p_) {
            TexturePatchRef ref_;
            std::int16_t stepdir_ = 0;
            std::int16_t colormap_ = 0;
            if (!reader_.readI16LE(ref_.originX) || !reader_.readI16LE(ref_.originY) ||
                !reader_.readI16LE(ref_.patchIndex) || !reader_.readI16LE(stepdir_) ||
                !reader_.readI16LE(colormap_)) {
                truncatedPatch_ = true;
                break;
            }
            (void)stepdir_;
            (void)colormap_;
            def_.patches.push_back(ref_);
        }
        if (truncatedPatch_) {
            rejectEntry(entryName_, "patch list is truncated");
            continue;
        }
        out.push_back(std::move(def_));
    }
    return true;
}

[[nodiscard]] const Patch*
resolvePatch(const Catalog& catalog, const Resources::ResourceManager& resources,
             std::string_view name,
             std::unordered_map<std::string, std::optional<Patch>>& fallbacks,
             std::size_t& decodedPatchBytes, GraphicsLimits limits, GraphicsError& error)
{
    if (const Patch* found_ = catalog.findPatch(name)) {
        return found_;
    }
    const std::string key_ = asciiUpperCopy(name);
    const auto cached_ = fallbacks.find(key_);
    if (cached_ != fallbacks.end()) {
        return cached_->second ? &*cached_->second : nullptr;
    }
    Resources::ResourceView view_;
    if (resources.find(name, view_) != Resources::NameLookup::Found) {
        fallbacks.emplace(key_, std::nullopt);
        return nullptr;
    }
    if (decodedPatchBytes >= limits.maxDecodedPatchBytes) {
        error.code = GraphicsErrorCode::LimitExceeded;
        error.reason = "decoded patch storage exceeds the configured aggregate limit";
        fallbacks.emplace(key_, std::nullopt);
        return nullptr;
    }
    GraphicsLimits local_ = limits;
    local_.maxDecodedPatchBytes = limits.maxDecodedPatchBytes - decodedPatchBytes;
    auto decoded_ = Patch::decode(view_.bytes(), error, local_, std::string(view_.name()));
    if (!decoded_) {
        fallbacks.emplace(key_, std::nullopt);
        return nullptr;
    }
    const std::size_t bytes_ = patchDecodedBytes(*decoded_);
    if (bytes_ == std::numeric_limits<std::size_t>::max() ||
        addWouldOverflow(decodedPatchBytes, bytes_) ||
        decodedPatchBytes + bytes_ > limits.maxDecodedPatchBytes) {
        error.code = GraphicsErrorCode::LimitExceeded;
        error.reason = "decoded patch storage exceeds the configured aggregate limit";
        fallbacks.emplace(key_, std::nullopt);
        return nullptr;
    }
    decodedPatchBytes += bytes_;
    auto inserted_ = fallbacks.emplace(key_, std::move(*decoded_));
    return &*inserted_.first->second;
}

WallTexture composeTexture(const TextureDef& def, const Catalog& catalog,
                           const Resources::ResourceManager& resources,
                           const std::vector<std::string>& pnames,
                           std::unordered_map<std::string, std::optional<Patch>>& fallbacks,
                           std::size_t& decodedPatchBytes, std::size_t& composedBytes,
                           GraphicsLimits limits)
{
    const std::size_t pixels_ =
        static_cast<std::size_t>(def.width) * static_cast<std::size_t>(def.height);
    if (pixels_ > limits.maxTexturePixels) {
        WallTexture texture_ = WallTexture::create(def.name, 0, 0);
        texture_.addDiagnostic("composed texture exceeds the pixel limit");
        return texture_;
    }
    if (mulWouldOverflow(pixels_, 2u) || pixels_ * 2u > limits.maxComposedTextureBytes ||
        composedBytes > limits.maxComposedTextureBytes ||
        pixels_ * 2u > limits.maxComposedTextureBytes - composedBytes) {
        WallTexture texture_ = WallTexture::create(def.name, 0, 0);
        texture_.addDiagnostic("composed texture storage exceeds the configured aggregate limit");
        return texture_;
    }

    WallTexture texture_ = WallTexture::create(def.name, def.width, def.height);
    composedBytes += pixels_ * 2u;

    for (const TexturePatchRef& ref_ : def.patches) {
        if (ref_.patchIndex < 0 || static_cast<std::size_t>(ref_.patchIndex) >= pnames.size()) {
            texture_.addDiagnostic(
                std::format("patch index {} is outside PNAMES", ref_.patchIndex));
            continue;
        }
        const std::string& patchName_ = pnames[static_cast<std::size_t>(ref_.patchIndex)];
        GraphicsError error_;
        const Patch* patch_ = resolvePatch(catalog, resources, patchName_, fallbacks,
                                           decodedPatchBytes, limits, error_);
        if (patch_ == nullptr) {
            texture_.addDiagnostic(std::format("missing or malformed patch \"{}\"",
                                               Resources::escapeLumpName(patchName_)));
            continue;
        }

        for (int px_ = 0; px_ < patch_->width(); ++px_) {
            const int destX_ = static_cast<int>(ref_.originX) + px_;
            if (destX_ < 0 || destX_ >= def.width) {
                continue;
            }
            const PatchColumn* column_ = patch_->column(px_);
            if (column_ == nullptr) {
                continue;
            }
            for (const PatchPost& post_ : column_->posts) {
                for (std::size_t i_ = 0; i_ < post_.pixels.size(); ++i_) {
                    const int destY_ = static_cast<int>(ref_.originY) +
                                       static_cast<int>(post_.topDelta) + static_cast<int>(i_);
                    if (destY_ < 0 || destY_ >= def.height) {
                        continue;
                    }
                    texture_.setCoveredPixel(destX_, destY_, post_.pixels[i_]);
                }
            }
        }
    }
    return texture_;
}

template <typename T> void replaceNamed(std::vector<T>& items, T decoded)
{
    for (T& item_ : items) {
        if (namesEqualIgnoreCase(item_.name(), decoded.name())) {
            item_ = std::move(decoded);
            return;
        }
    }
    items.push_back(std::move(decoded));
}

} // namespace

Catalog Catalog::load(const Resources::ResourceManager& resources, GraphicsLimits limits)
{
    Catalog catalog_;
    std::size_t decodedPatchBytes_ = 0;
    std::size_t composedBytes_ = 0;

    if (const auto playpal_ = findLastLump(resources, "PLAYPAL")) {
        GraphicsError error_;
        catalog_.m_palettes = PaletteSet::decode(*playpal_, error_, limits);
        if (!catalog_.m_palettes) {
            addDiagnostic(catalog_.m_diagnostics, "PLAYPAL", error_.reason);
        }
    } else {
        addDiagnostic(catalog_.m_diagnostics, "PLAYPAL", "lump not found");
    }

    if (const auto colormap_ = findLastLump(resources, "COLORMAP")) {
        GraphicsError error_;
        catalog_.m_colormaps = ColormapSet::decode(*colormap_, error_, limits);
        if (!catalog_.m_colormaps) {
            addDiagnostic(catalog_.m_diagnostics, "COLORMAP", error_.reason);
        }
    } else {
        addDiagnostic(catalog_.m_diagnostics, "COLORMAP", "lump not found");
    }

    for (std::size_t a_ = 0; a_ < resources.archiveCount(); ++a_) {
        const Resources::WadArchive* archive_ = resources.archive(a_);
        if (archive_ == nullptr) {
            continue;
        }
        std::vector<NamedBytes> flats_;
        collectRange(*archive_, isFlatStart, isFlatEnd, flats_, catalog_.m_diagnostics, "flats");
        for (const NamedBytes& entry_ : flats_) {
            if (catalog_.m_flats.size() >= limits.maxCatalogEntries) {
                addDiagnostic(catalog_.m_diagnostics, "flats", "catalog entry limit reached");
                break;
            }
            GraphicsError error_;
            auto flat_ = Flat::decode(entry_.bytes, error_, entry_.name);
            if (!flat_) {
                addDiagnostic(catalog_.m_diagnostics, Resources::escapeLumpName(entry_.name),
                              error_.reason);
                continue;
            }
            replaceNamed(catalog_.m_flats, std::move(*flat_));
        }

        std::vector<NamedBytes> patches_;
        collectRange(*archive_, isPatchStart, isPatchEnd, patches_, catalog_.m_diagnostics,
                     "patches");
        for (const NamedBytes& entry_ : patches_) {
            if (catalog_.m_patches.size() >= limits.maxCatalogEntries) {
                addDiagnostic(catalog_.m_diagnostics, "patches", "catalog entry limit reached");
                break;
            }
            if (decodedPatchBytes_ >= limits.maxDecodedPatchBytes) {
                addDiagnostic(catalog_.m_diagnostics, Resources::escapeLumpName(entry_.name),
                              "decoded patch storage exceeds the configured aggregate limit");
                continue;
            }
            GraphicsLimits local_ = limits;
            local_.maxDecodedPatchBytes = limits.maxDecodedPatchBytes - decodedPatchBytes_;
            GraphicsError error_;
            auto patch_ = Patch::decode(entry_.bytes, error_, local_, entry_.name);
            if (!patch_) {
                addDiagnostic(catalog_.m_diagnostics, Resources::escapeLumpName(entry_.name),
                              error_.reason);
                continue;
            }
            const std::size_t bytes_ = patchDecodedBytes(*patch_);
            if (bytes_ == std::numeric_limits<std::size_t>::max() ||
                addWouldOverflow(decodedPatchBytes_, bytes_) ||
                decodedPatchBytes_ + bytes_ > limits.maxDecodedPatchBytes) {
                addDiagnostic(catalog_.m_diagnostics, Resources::escapeLumpName(entry_.name),
                              "decoded patch storage exceeds the configured aggregate limit");
                continue;
            }
            if (const Patch* existing_ = catalog_.findPatch(entry_.name)) {
                const std::size_t oldBytes_ = patchDecodedBytes(*existing_);
                if (oldBytes_ <= decodedPatchBytes_) {
                    decodedPatchBytes_ -= oldBytes_;
                }
            }
            decodedPatchBytes_ += bytes_;
            replaceNamed(catalog_.m_patches, std::move(*patch_));
        }

        std::vector<NamedBytes> sprites_;
        collectRange(*archive_, isSpriteStart, isSpriteEnd, sprites_, catalog_.m_diagnostics,
                     "sprites");
        for (const NamedBytes& entry_ : sprites_) {
            if (catalog_.m_sprites.size() >= limits.maxCatalogEntries) {
                addDiagnostic(catalog_.m_diagnostics, "sprites", "catalog entry limit reached");
                break;
            }
            if (decodedPatchBytes_ >= limits.maxDecodedPatchBytes) {
                addDiagnostic(catalog_.m_diagnostics, Resources::escapeLumpName(entry_.name),
                              "decoded patch storage exceeds the configured aggregate limit");
                continue;
            }
            GraphicsLimits local_ = limits;
            local_.maxDecodedPatchBytes = limits.maxDecodedPatchBytes - decodedPatchBytes_;
            GraphicsError error_;
            auto patch_ = Patch::decode(entry_.bytes, error_, local_, entry_.name);
            if (!patch_) {
                addDiagnostic(catalog_.m_diagnostics, Resources::escapeLumpName(entry_.name),
                              error_.reason);
                continue;
            }
            const std::size_t bytes_ = patchDecodedBytes(*patch_);
            if (bytes_ == std::numeric_limits<std::size_t>::max() ||
                addWouldOverflow(decodedPatchBytes_, bytes_) ||
                decodedPatchBytes_ + bytes_ > limits.maxDecodedPatchBytes) {
                addDiagnostic(catalog_.m_diagnostics, Resources::escapeLumpName(entry_.name),
                              "decoded patch storage exceeds the configured aggregate limit");
                continue;
            }
            if (const Patch* existing_ = catalog_.findSprite(entry_.name)) {
                const std::size_t oldBytes_ = patchDecodedBytes(*existing_);
                if (oldBytes_ <= decodedPatchBytes_) {
                    decodedPatchBytes_ -= oldBytes_;
                }
            }
            decodedPatchBytes_ += bytes_;
            replaceNamed(catalog_.m_sprites, std::move(*patch_));
        }
    }

    std::vector<std::string> pnames_;
    if (const auto lump_ = findLastLump(resources, "PNAMES")) {
        GraphicsError error_;
        auto decoded_ = decodePnames(*lump_, error_, limits);
        if (!decoded_) {
            addDiagnostic(catalog_.m_diagnostics, "PNAMES", error_.reason);
        } else {
            pnames_ = std::move(*decoded_);
        }
    } else {
        addDiagnostic(catalog_.m_diagnostics, "PNAMES", "lump not found");
    }

    std::vector<TextureDef> defs_;
    if (const auto lump_ = findLastLump(resources, "TEXTURE1")) {
        GraphicsError error_;
        if (!decodeTextureLump(*lump_, "TEXTURE1", defs_, catalog_.m_diagnostics, error_, limits)) {
            addDiagnostic(catalog_.m_diagnostics, "TEXTURE1", error_.reason);
            defs_.clear();
        }
    } else {
        addDiagnostic(catalog_.m_diagnostics, "TEXTURE1", "lump not found");
    }
    if (const auto lump_ = findLastLump(resources, "TEXTURE2")) {
        GraphicsError error_;
        std::vector<TextureDef> extra_;
        if (!decodeTextureLump(*lump_, "TEXTURE2", extra_, catalog_.m_diagnostics, error_,
                               limits)) {
            addDiagnostic(catalog_.m_diagnostics, "TEXTURE2", error_.reason);
        } else {
            defs_.insert(defs_.end(), extra_.begin(), extra_.end());
        }
    }

    std::unordered_map<std::string, bool> seen_;
    std::unordered_map<std::string, std::optional<Patch>> fallbacks_;
    for (const TextureDef& def_ : defs_) {
        const std::string key_ = asciiUpperCopy(def_.name);
        if (seen_.contains(key_)) {
            addDiagnostic(catalog_.m_diagnostics, Resources::escapeLumpName(def_.name),
                          "duplicate texture name ignored; first successful declaration wins");
            continue;
        }
        WallTexture composed_ = composeTexture(def_, catalog_, resources, pnames_, fallbacks_,
                                               decodedPatchBytes_, composedBytes_, limits);
        for (const std::string& reason_ : composed_.diagnostics()) {
            addDiagnostic(catalog_.m_diagnostics, Resources::escapeLumpName(def_.name), reason_);
        }
        if (composed_.width() <= 0 || composed_.height() <= 0) {
            continue;
        }
        seen_.emplace(key_, true);
        catalog_.m_textures.push_back(std::move(composed_));
    }

    return catalog_;
}

const Flat* Catalog::findFlat(std::string_view name) const
{
    for (const Flat& flat_ : m_flats) {
        if (namesEqualIgnoreCase(flat_.name(), name)) {
            return &flat_;
        }
    }
    return nullptr;
}

const Patch* Catalog::findPatch(std::string_view name) const
{
    for (const Patch& patch_ : m_patches) {
        if (namesEqualIgnoreCase(patch_.name(), name)) {
            return &patch_;
        }
    }
    return nullptr;
}

const Patch* Catalog::findSprite(std::string_view name) const
{
    for (const Patch& patch_ : m_sprites) {
        if (namesEqualIgnoreCase(patch_.name(), name)) {
            return &patch_;
        }
    }
    return nullptr;
}

const WallTexture* Catalog::findTexture(std::string_view name) const
{
    for (const WallTexture& texture_ : m_textures) {
        if (namesEqualIgnoreCase(texture_.name(), name)) {
            return &texture_;
        }
    }
    return nullptr;
}

} // namespace Graphics
