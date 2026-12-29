// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Resources/WadArchive.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

void printUsage()
{
    std::fprintf(stderr, "usage: obsidian-wadinfo <file.wad>\n");
}

[[nodiscard]] std::string escapeName(std::string_view name)
{
    std::string out_;
    out_.reserve(name.size());
    for (const char raw_ : name) {
        const auto ch_ = static_cast<unsigned char>(raw_);
        if (ch_ == static_cast<unsigned char>('\\')) {
            out_ += "\\\\";
        } else if (ch_ >= 32 && ch_ <= 126) {
            out_.push_back(static_cast<char>(ch_));
        } else {
            char buf_[5];
            std::snprintf(buf_, sizeof(buf_), "\\x%02X", static_cast<unsigned>(ch_));
            out_ += buf_;
        }
    }
    return out_;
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
        const std::string name_ = escapeName(lumps_[i_].name);
        std::printf("%-7zu%-11s%-11u%u\n", i_, name_.c_str(), lumps_[i_].offset, lumps_[i_].size);
    }

    std::printf("\n");
    std::printf("Validation: OK\n");
    return 0;
}
