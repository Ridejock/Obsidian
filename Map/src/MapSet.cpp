// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Map/MapSet.h>

#include "Decode.h"
#include "Names.h"

#include <optional>
#include <span>
#include <unordered_map>
#include <utility>

namespace Map {
namespace {

void addDiagnostic(std::vector<Diagnostic>& diagnostics, std::string map, std::string lump,
                   std::optional<std::size_t> index, Severity severity, std::string reason)
{
    Diagnostic diagnostic_;
    diagnostic_.map = std::move(map);
    diagnostic_.lump = std::move(lump);
    if (index) {
        diagnostic_.index = *index;
        diagnostic_.hasIndex = true;
    }
    diagnostic_.severity = severity;
    diagnostic_.reason = std::move(reason);
    diagnostics.push_back(std::move(diagnostic_));
}

[[nodiscard]] bool isMapDataName(std::string_view name)
{
    static constexpr std::string_view kNames[] = {
        "THINGS",  "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS",     "SSECTORS", "NODES",
        "SECTORS", "REJECT",   "BLOCKMAP", "BEHAVIOR", "SCRIPTS",  "TEXTMAP",  "ENDMAP",
        "DIALOGUE", "ZNODES",
    };
    for (std::string_view candidate_ : kNames) {
        if (namesEqualIgnoreCase(name, candidate_)) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool isClassicMarkerName(std::string_view name)
{
    const std::string upper_ = asciiUpperCopy(name);
    if (upper_.size() >= 4 && upper_.starts_with("MAP") && isDigits(upper_.substr(3))) {
        return true;
    }
    if (upper_.size() >= 4 && upper_.front() == 'E') {
        const auto mPos_ = upper_.find('M');
        if (mPos_ != std::string::npos && mPos_ > 1 && mPos_ + 1 < upper_.size() &&
            isDigits(upper_.substr(1, mPos_ - 1)) && isDigits(upper_.substr(mPos_ + 1))) {
            return true;
        }
    }
    return false;
}

struct GroupLump {
    std::string name;
    std::span<const std::byte> bytes;
    std::size_t lumpIndex = 0;
};

} // namespace

struct MapGroup {
    std::string name;
    std::size_t archiveIndex = 0;
    std::size_t markerIndex = 0;
    std::vector<GroupLump> lumps;
};

namespace {

[[nodiscard]] bool looksLikeMapStart(const Resources::WadArchive& archive, std::size_t markerIndex)
{
    if (markerIndex + 1 >= archive.lumpCount()) {
        return false;
    }
    return isMapDataName(archive.lumps()[markerIndex + 1].name);
}

void collectGroup(const Resources::WadArchive& archive, std::size_t markerIndex, MapGroup& group)
{
    const auto& lumps_ = archive.lumps();
    bool udmf_ = false;
    for (std::size_t i_ = markerIndex + 1; i_ < lumps_.size(); ++i_) {
        const std::string_view name_ = lumps_[i_].name;
        if (!isMapDataName(name_)) {
            break;
        }
        group.lumps.push_back(GroupLump{std::string(name_), archive.lumpData(i_), i_});
        if (namesEqualIgnoreCase(name_, "TEXTMAP")) {
            udmf_ = true;
        }
        if (udmf_ && namesEqualIgnoreCase(name_, "ENDMAP")) {
            break;
        }
        if (!udmf_ && namesEqualIgnoreCase(name_, "BLOCKMAP")) {
            // Classic groups end at BLOCKMAP. Hexen may add BEHAVIOR or SCRIPTS
            // immediately after it; those stay in the same group.
            while (i_ + 1 < lumps_.size() &&
                   (namesEqualIgnoreCase(lumps_[i_ + 1].name, "BEHAVIOR") ||
                    namesEqualIgnoreCase(lumps_[i_ + 1].name, "SCRIPTS"))) {
                ++i_;
                group.lumps.push_back(
                    GroupLump{std::string(lumps_[i_].name), archive.lumpData(i_), i_});
            }
            break;
        }
    }
}

[[nodiscard]] const GroupLump* findGroupLump(const MapGroup& group, std::string_view name,
                                             std::size_t& count)
{
    const GroupLump* found_ = nullptr;
    count = 0;
    for (const GroupLump& lump_ : group.lumps) {
        if (namesEqualIgnoreCase(lump_.name, name)) {
            found_ = &lump_;
            ++count;
        }
    }
    return found_;
}

[[nodiscard]] bool groupHas(const MapGroup& group, std::string_view name)
{
    std::size_t count_ = 0;
    return findGroupLump(group, name, count_) != nullptr;
}

} // namespace

void validateBsp(Level& level, std::vector<Diagnostic>& diagnostics);

void validateGeometry(Level& level, std::vector<Diagnostic>& diagnostics)
{
    level.m_linedefDrawable.assign(level.m_linedefs.size(), 1);
    for (std::size_t i_ = 0; i_ < level.m_linedefs.size(); ++i_) {
        const Linedef& line_ = level.m_linedefs[i_];
        bool drawable_ = true;
        if (line_.startVertex >= level.m_vertices.size() ||
            line_.endVertex >= level.m_vertices.size()) {
            addDiagnostic(diagnostics, level.m_name, "LINEDEFS", i_, Severity::Warning,
                          "vertex index is out of range");
            drawable_ = false;
        } else {
            const Vertex& a_ = level.m_vertices[line_.startVertex];
            const Vertex& b_ = level.m_vertices[line_.endVertex];
            if (line_.startVertex == line_.endVertex || (a_.x == b_.x && a_.y == b_.y)) {
                addDiagnostic(diagnostics, level.m_name, "LINEDEFS", i_, Severity::Warning,
                              "zero-length linedef");
            }
        }

        if (line_.frontSidedef == kNoSidedef) {
            addDiagnostic(diagnostics, level.m_name, "LINEDEFS", i_, Severity::Warning,
                          "missing front sidedef");
        } else if (line_.frontSidedef >= level.m_sidedefs.size()) {
            addDiagnostic(diagnostics, level.m_name, "LINEDEFS", i_, Severity::Warning,
                          "front sidedef index is out of range");
        }

        const bool hasBack_ = line_.backSidedef != kNoSidedef;
        if (hasBack_ && line_.backSidedef >= level.m_sidedefs.size()) {
            addDiagnostic(diagnostics, level.m_name, "LINEDEFS", i_, Severity::Warning,
                          "back sidedef index is out of range");
        }
        const bool twoSidedFlag_ = (line_.flags & kLinedefTwoSided) != 0;
        if (twoSidedFlag_ != hasBack_) {
            addDiagnostic(diagnostics, level.m_name, "LINEDEFS", i_, Severity::Warning,
                          "two-sided flag disagrees with the sides present");
        }
        level.m_linedefDrawable[i_] = drawable_ ? 1 : 0;
    }

    for (std::size_t i_ = 0; i_ < level.m_sidedefs.size(); ++i_) {
        if (level.m_sidedefs[i_].sector >= level.m_sectors.size()) {
            addDiagnostic(diagnostics, level.m_name, "SIDEDEFS", i_, Severity::Warning,
                          "sector index is out of range");
        }
    }
}

[[nodiscard]] bool decodeRequired(const MapGroup& group, std::string_view lumpName,
                                  const GroupLump*& lump, std::vector<Diagnostic>& diagnostics)
{
    std::size_t count_ = 0;
    lump = findGroupLump(group, lumpName, count_);
    if (count_ == 0) {
        addDiagnostic(diagnostics, group.name, std::string(lumpName), std::nullopt, Severity::Error,
                      "required lump is missing");
        return false;
    }
    if (count_ > 1) {
        addDiagnostic(diagnostics, group.name, std::string(lumpName), std::nullopt, Severity::Error,
                      "required lump is duplicated");
        return false;
    }
    return true;
}

Level decodeGroup(const MapGroup& group, MapLimits limits, std::vector<Diagnostic>& diagnostics)
{
    Level level_;
    level_.m_name = group.name;
    level_.m_archiveIndex = group.archiveIndex;
    level_.m_usable = false;

    if (groupHas(group, "TEXTMAP")) {
        addDiagnostic(diagnostics, group.name, "TEXTMAP", std::nullopt, Severity::Error,
                      "UDMF maps are unsupported");
        return level_;
    }

    std::size_t linedefCount_ = 0;
    const GroupLump* linedefLump_ = findGroupLump(group, "LINEDEFS", linedefCount_);
    const bool hexenBehavior_ = groupHas(group, "BEHAVIOR");
    const bool hexenLinedefs_ =
        linedefLump_ != nullptr && linedefLump_->bytes.size() % kHexenLinedefBytes == 0 &&
        linedefLump_->bytes.size() % kLinedefBytes != 0;
    if (hexenBehavior_ || hexenLinedefs_) {
        addDiagnostic(diagnostics, group.name, hexenBehavior_ ? "BEHAVIOR" : "LINEDEFS", std::nullopt,
                      Severity::Error, "Hexen-format maps are unsupported");
        return level_;
    }

    const GroupLump* vertexLump_ = nullptr;
    const GroupLump* sideLump_ = nullptr;
    const GroupLump* sectorLump_ = nullptr;
    bool ok_ = true;
    ok_ = decodeRequired(group, "VERTEXES", vertexLump_, diagnostics) && ok_;
    ok_ = decodeRequired(group, "LINEDEFS", linedefLump_, diagnostics) && ok_;
    ok_ = decodeRequired(group, "SIDEDEFS", sideLump_, diagnostics) && ok_;
    ok_ = decodeRequired(group, "SECTORS", sectorLump_, diagnostics) && ok_;
    if (!ok_) {
        return level_;
    }

    MapError error_;
    if (!decodeVertices(vertexLump_->bytes, level_.m_vertices, error_, limits)) {
        addDiagnostic(diagnostics, group.name, "VERTEXES", std::nullopt, Severity::Error,
                      error_.reason);
        return level_;
    }
    if (!decodeLinedefs(linedefLump_->bytes, level_.m_linedefs, error_, limits)) {
        addDiagnostic(diagnostics, group.name, "LINEDEFS", std::nullopt, Severity::Error,
                      error_.reason);
        return level_;
    }
    if (!decodeSidedefs(sideLump_->bytes, level_.m_sidedefs, error_, limits)) {
        addDiagnostic(diagnostics, group.name, "SIDEDEFS", std::nullopt, Severity::Error,
                      error_.reason);
        return level_;
    }
    if (!decodeSectors(sectorLump_->bytes, level_.m_sectors, error_, limits)) {
        addDiagnostic(diagnostics, group.name, "SECTORS", std::nullopt, Severity::Error,
                      error_.reason);
        return level_;
    }

    validateGeometry(level_, diagnostics);
    level_.m_usable = true;

    auto decodeOptional = [&](std::string_view name, const GroupLump*& lump, bool requiredForBsp) {
        std::size_t count_ = 0;
        lump = findGroupLump(group, name, count_);
        if (count_ == 0) {
            addDiagnostic(diagnostics, group.name, std::string(name), std::nullopt,
                          requiredForBsp ? Severity::Error : Severity::Warning,
                          requiredForBsp ? "BSP lump is missing" : "lump is missing");
            return false;
        }
        if (count_ > 1) {
            addDiagnostic(diagnostics, group.name, std::string(name), std::nullopt,
                          requiredForBsp ? Severity::Error : Severity::Warning,
                          requiredForBsp ? "BSP lump is duplicated" : "lump is duplicated");
            return false;
        }
        return true;
    };

    const GroupLump* thingsLump_ = nullptr;
    if (decodeOptional("THINGS", thingsLump_, false) && thingsLump_ != nullptr) {
        MapError thingsError_;
        if (decodeThings(thingsLump_->bytes, level_.m_things, thingsError_, limits)) {
            level_.m_thingsLoaded = true;
        } else {
            addDiagnostic(diagnostics, group.name, "THINGS", std::nullopt, Severity::Warning,
                          thingsError_.reason);
            level_.m_things.clear();
        }
    }

    if (groupHas(group, "ZNODES")) {
        addDiagnostic(diagnostics, group.name, "ZNODES", std::nullopt, Severity::Error,
                      "extended node formats are unsupported");
        return level_;
    }

    const GroupLump* segsLump_ = nullptr;
    const GroupLump* subLump_ = nullptr;
    const GroupLump* nodesLump_ = nullptr;
    bool bspOk_ = true;
    bspOk_ = decodeOptional("SEGS", segsLump_, true) && bspOk_;
    bspOk_ = decodeOptional("SSECTORS", subLump_, true) && bspOk_;
    bspOk_ = decodeOptional("NODES", nodesLump_, true) && bspOk_;
    if (!bspOk_ || segsLump_ == nullptr || subLump_ == nullptr || nodesLump_ == nullptr) {
        return level_;
    }

    if (!decodeSegs(segsLump_->bytes, level_.m_segs, error_, limits)) {
        addDiagnostic(diagnostics, group.name, "SEGS", std::nullopt, Severity::Error, error_.reason);
        level_.m_segs.clear();
        return level_;
    }
    if (!decodeSubsectors(subLump_->bytes, level_.m_subsectors, error_, limits)) {
        addDiagnostic(diagnostics, group.name, "SSECTORS", std::nullopt, Severity::Error,
                      error_.reason);
        level_.m_segs.clear();
        level_.m_subsectors.clear();
        return level_;
    }
    if (!decodeNodes(nodesLump_->bytes, level_.m_nodes, error_, limits)) {
        addDiagnostic(diagnostics, group.name, "NODES", std::nullopt, Severity::Error, error_.reason);
        level_.m_segs.clear();
        level_.m_subsectors.clear();
        level_.m_nodes.clear();
        return level_;
    }

    validateBsp(level_, diagnostics);
    return level_;
}

bool Level::linedefDrawable(std::size_t index) const
{
    return index < m_linedefDrawable.size() && m_linedefDrawable[index] != 0;
}

bool Level::segDrawable(std::size_t index) const
{
    return index < m_segDrawable.size() && m_segDrawable[index] != 0;
}

std::optional<std::size_t> Level::subsectorSector(std::size_t index) const
{
    if (index >= m_subsectorSector.size() || m_subsectorSector[index] < 0) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(m_subsectorSector[index]);
}

MapSet MapSet::load(const Resources::ResourceManager& resources, MapLimits limits)
{
    MapSet set_;
    std::unordered_map<std::string, std::size_t> indexByName_;

    for (std::size_t archiveIndex_ = 0; archiveIndex_ < resources.archiveCount(); ++archiveIndex_) {
        const Resources::WadArchive* archive_ = resources.archive(archiveIndex_);
        if (archive_ == nullptr) {
            continue;
        }
        const auto& lumps_ = archive_->lumps();
        for (std::size_t i_ = 0; i_ < lumps_.size(); ++i_) {
            const std::string_view name_ = lumps_[i_].name;
            const bool classic_ = isClassicMarkerName(name_);
            const bool structured_ = !isMapDataName(name_) && looksLikeMapStart(*archive_, i_);
            if (!classic_ && !structured_) {
                continue;
            }

            MapGroup group_;
            group_.name = asciiUpperCopy(name_);
            group_.archiveIndex = archiveIndex_;
            group_.markerIndex = i_;
            collectGroup(*archive_, i_, group_);

            if (set_.m_maps.size() >= limits.maxMaps &&
                indexByName_.find(group_.name) == indexByName_.end()) {
                addDiagnostic(set_.m_diagnostics, group_.name, {}, std::nullopt, Severity::Error,
                              "map count exceeds the configured limit");
                i_ += group_.lumps.size();
                continue;
            }

            Level level_ = decodeGroup(group_, limits, set_.m_diagnostics);
            const auto existing_ = indexByName_.find(group_.name);
            if (existing_ != indexByName_.end()) {
                set_.m_maps[existing_->second] = std::move(level_);
            } else {
                indexByName_[group_.name] = set_.m_maps.size();
                set_.m_maps.push_back(std::move(level_));
            }
            i_ += group_.lumps.size();
        }
    }
    return set_;
}

const Level* MapSet::find(std::string_view name) const
{
    for (const Level& level_ : m_maps) {
        if (namesEqualIgnoreCase(level_.name(), name)) {
            return &level_;
        }
    }
    return nullptr;
}

} // namespace Map
