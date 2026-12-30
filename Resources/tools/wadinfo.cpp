// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Resources/Text.h>
#include <Resources/WadArchive.h>

#include <cstdio>
#include <filesystem>
#include <format>
#include <iostream>
#include <optional>
#include <string>

namespace {

void printUsage()
{
    std::fprintf(stderr, "usage: obsidian-wadinfo [--version] <file.wad>\n");
}

#ifndef OBSIDIAN_VERSION
#error "OBSIDIAN_VERSION must be set from the CMake project version"
#endif

void printDiagnostic(const std::filesystem::path& path, const Resources::WadError& error)
{
    std::cerr << std::format("obsidian-wadinfo: {}: {} at offset {} ({})\n", path.string(),
                             error.reason, error.offset, Resources::wadErrorCodeName(error.code));
}

} // namespace

int main(int argc, char** argv)
{
    if (argc == 2 && std::string(argv[1]) == "--version") {
        std::printf("obsidian-wadinfo %s\n", OBSIDIAN_VERSION);
        return 0;
    }
    if (argc == 2 && std::string(argv[1]) == "--help") {
        printUsage();
        return 0;
    }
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
