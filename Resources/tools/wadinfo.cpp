// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Resources/Text.h>
#include <Resources/WadArchive.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace {

void printUsage()
{
    std::fprintf(stderr, "usage: obsidian-wadinfo <file.wad>\n");
}

void printDiagnostic(const std::filesystem::path& path, const Resources::WadError& error)
{
    std::fprintf(stderr, "obsidian-wadinfo: %s: %s at offset %zu (%s)\n", path.string().c_str(),
                 error.reason.c_str(), error.offset, Resources::wadErrorCodeName(error.code));
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        printUsage();
        return 1;
    }

    const std::filesystem::path path_(argv[1]);
    Resources::WadError error_;
    const std::optional<Resources::WadArchive> archive_ =
        Resources::WadArchive::loadFromFile(path_, error_);
    if (!archive_) {
        printDiagnostic(path_, error_);
        return 1;
    }

    const char* typeName_ = archive_->type() == Resources::WadType::IWAD ? "IWAD" : "PWAD";
    std::printf("Obsidian WAD Inspector\n");
    std::printf("\n");
    std::printf("Type:       %s\n", typeName_);
    std::printf("File size:  %zu bytes\n", archive_->fileSize());
    std::printf("Lumps:      %zu\n", archive_->lumpCount());
    std::printf("\n");
    std::printf("Index  Name       Offset     Size\n");
    std::printf("-----------------------------------\n");

    const std::vector<Resources::LumpInfo>& lumps_ = archive_->lumps();
    for (std::size_t i_ = 0; i_ < lumps_.size(); ++i_) {
        const std::string name_ = Resources::escapeLumpName(lumps_[i_].name);
        std::printf("%-7zu%-11s%-11u%u\n", i_, name_.c_str(), lumps_[i_].offset, lumps_[i_].size);
    }

    std::printf("\n");
    std::printf("Validation: OK\n");
    return 0;
}
