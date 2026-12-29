// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Resources/ResourceManager.h>

#include <utility>

namespace Resources {

ResourceView::ResourceView(const WadArchive* archive, std::size_t archiveIndex, std::size_t lumpIndex)
    : m_archive(archive)
    , m_archiveIndex(archiveIndex)
    , m_lumpIndex(lumpIndex)
{
}

std::string_view ResourceView::name() const
{
    if (m_archive == nullptr) {
        return {};
    }
    const std::optional<LumpInfo> info_ = m_archive->lumpInfo(m_lumpIndex);
    if (!info_) {
        return {};
    }
    return m_archive->lumps()[m_lumpIndex].name;
}

std::span<const std::byte> ResourceView::bytes() const
{
    if (m_archive == nullptr) {
        return {};
    }
    return m_archive->lumpData(m_lumpIndex);
}

std::uint32_t ResourceView::offset() const
{
    if (m_archive == nullptr) {
        return 0;
    }
    const std::optional<LumpInfo> info_ = m_archive->lumpInfo(m_lumpIndex);
    return info_ ? info_->offset : 0;
}

std::uint32_t ResourceView::size() const
{
    if (m_archive == nullptr) {
        return 0;
    }
    const std::optional<LumpInfo> info_ = m_archive->lumpInfo(m_lumpIndex);
    return info_ ? info_->size : 0;
}

ResourceManager::ResourceManager(ResourceManager&& other) noexcept
    : m_archives(std::move(other.m_archives))
{
    other.resetEmpty();
}

ResourceManager& ResourceManager::operator=(ResourceManager&& other) noexcept
{
    if (this != &other) {
        m_archives = std::move(other.m_archives);
        other.resetEmpty();
    }
    return *this;
}

void ResourceManager::resetEmpty() noexcept
{
    m_archives.clear();
}

bool ResourceManager::loadFile(const std::filesystem::path& path, WadError& error, WadLimits limits)
{
    std::optional<WadArchive> loaded_ = WadArchive::loadFromFile(path, error, limits);
    if (!loaded_) {
        return false;
    }
    return addArchive(std::move(*loaded_));
}

bool ResourceManager::loadMemory(std::vector<std::byte> data, WadError& error, WadLimits limits)
{
    std::optional<WadArchive> loaded_ = WadArchive::loadFromMemory(std::move(data), error, limits);
    if (!loaded_) {
        return false;
    }
    return addArchive(std::move(*loaded_));
}

bool ResourceManager::addArchive(WadArchive archive)
{
    m_archives.push_back(std::make_unique<WadArchive>(std::move(archive)));
    return true;
}

const WadArchive* ResourceManager::archive(std::size_t index) const
{
    if (index >= m_archives.size()) {
        return nullptr;
    }
    return m_archives[index].get();
}

NameLookup ResourceManager::find(std::string_view name, ResourceView& view) const
{
    if (name.size() > 8) {
        return NameLookup::NameTooLong;
    }
    for (std::size_t archiveIndex_ = m_archives.size(); archiveIndex_ > 0; --archiveIndex_) {
        const std::size_t index_ = archiveIndex_ - 1;
        std::size_t lumpIndex_ = 0;
        const NameLookup found_ = m_archives[index_]->findLump(name, lumpIndex_);
        if (found_ == NameLookup::Found) {
            view = ResourceView(m_archives[index_].get(), index_, lumpIndex_);
            return NameLookup::Found;
        }
    }
    return NameLookup::NotFound;
}

std::optional<ResourceView> ResourceManager::lump(std::size_t archiveIndex,
                                                  std::size_t lumpIndex) const
{
    const WadArchive* archive_ = archive(archiveIndex);
    if (archive_ == nullptr || lumpIndex >= archive_->lumpCount()) {
        return std::nullopt;
    }
    return ResourceView(archive_, archiveIndex, lumpIndex);
}

} // namespace Resources
