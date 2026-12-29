// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Resources/WadArchive.h>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace Resources {

// Read-only view of one lump. The view does not own the bytes.
//
// Lifetime:
// - bytes() and name() stay valid until the ResourceManager that produced the
//   view is destroyed or assigned a new value.
// - Adding another archive does not invalidate existing views.
// - Moving the manager transfers archive storage; views obtained before the
//   move remain valid and refer to the destination manager.
// - A failed load does not invalidate existing views.
// - A moved-from manager is empty. Views must not be taken from it.
class ResourceView {
public:
    ResourceView() = default;

    [[nodiscard]] bool valid() const { return m_archive != nullptr; }
    [[nodiscard]] std::string_view name() const;
    [[nodiscard]] std::span<const std::byte> bytes() const;
    [[nodiscard]] std::size_t archiveIndex() const { return m_archiveIndex; }
    [[nodiscard]] std::size_t lumpIndex() const { return m_lumpIndex; }
    [[nodiscard]] std::uint32_t offset() const;
    [[nodiscard]] std::uint32_t size() const;

private:
    friend class ResourceManager;

    ResourceView(const WadArchive* archive, std::size_t archiveIndex, std::size_t lumpIndex);

    const WadArchive* m_archive = nullptr;
    std::size_t m_archiveIndex = 0;
    std::size_t m_lumpIndex = 0;
};

// Ordered collection of immutable WAD archives. Later archives override earlier
// ones. Lookup is ASCII case-insensitive. The last matching lump wins, both
// across archives and among duplicates inside one archive. Every duplicate
// remains reachable by archive index and lump index.
class ResourceManager {
public:
    ResourceManager() = default;
    ResourceManager(ResourceManager&& other) noexcept;
    ResourceManager& operator=(ResourceManager&& other) noexcept;
    ResourceManager(const ResourceManager&) = delete;
    ResourceManager& operator=(const ResourceManager&) = delete;
    ~ResourceManager() = default;

    // On failure the manager is unchanged: count, order, lookups, and views.
    [[nodiscard]] bool loadFile(const std::filesystem::path& path, WadError& error,
                                WadLimits limits = {});
    [[nodiscard]] bool loadMemory(std::vector<std::byte> data, WadError& error,
                                  WadLimits limits = {});
    [[nodiscard]] bool addArchive(WadArchive archive);

    [[nodiscard]] std::size_t archiveCount() const { return m_archives.size(); }
    [[nodiscard]] const WadArchive* archive(std::size_t index) const;

    [[nodiscard]] NameLookup find(std::string_view name, ResourceView& view) const;
    [[nodiscard]] std::optional<ResourceView> lump(std::size_t archiveIndex,
                                                   std::size_t lumpIndex) const;

private:
    void resetEmpty() noexcept;

    std::vector<std::unique_ptr<WadArchive>> m_archives;
};

} // namespace Resources
