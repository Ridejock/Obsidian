// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WadBytes.h"

#include <Resources/WadArchive.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#ifndef OBSIDIAN_WADINFO_PATH
#error "OBSIDIAN_WADINFO_PATH must name the inspector executable"
#endif

namespace {

struct RunResult {
    int exitCode = 1;
    std::string out;
    std::string err;
};

std::string readAll(const std::filesystem::path& path)
{
    std::ifstream in_(path, std::ios::binary);
    std::ostringstream buffer_;
    buffer_ << in_.rdbuf();
    return buffer_.str();
}

// Windows text-mode stdout turns '\n' into "\r\n" when redirected.
std::string normalizeNewlines(std::string text)
{
    std::string out_;
    out_.reserve(text.size());
    for (std::size_t i_ = 0; i_ < text.size(); ++i_) {
        if (text[i_] == '\r' && i_ + 1 < text.size() && text[i_ + 1] == '\n') {
            continue;
        }
        out_.push_back(text[i_]);
    }
    return out_;
}

int decodeExit(int status)
{
#ifdef _WIN32
    return status;
#else
    if (status < 0) {
        return 1;
    }
    return (status >> 8) & 0xff;
#endif
}

RunResult runInspector(const std::string& arguments)
{
    const std::filesystem::path outPath_ = WadBytes::uniqueTempPath("wadinfo-out");
    const std::filesystem::path errPath_ = WadBytes::uniqueTempPath("wadinfo-err");
    std::string command_ = "\"";
    command_ += OBSIDIAN_WADINFO_PATH;
    command_ += "\" ";
    command_ += arguments;
    command_ += " > \"";
    command_ += outPath_.string();
    command_ += "\" 2> \"";
    command_ += errPath_.string();
    command_ += "\"";
#ifdef _WIN32
    // cmd.exe /C strips the first and last quote; wrap the whole command.
    command_ = "\"" + command_ + "\"";
#endif
    RunResult result_;
    result_.exitCode = decodeExit(std::system(command_.c_str()));
    result_.out = normalizeNewlines(readAll(outPath_));
    result_.err = normalizeNewlines(readAll(errPath_));
    std::filesystem::remove(outPath_);
    std::filesystem::remove(errPath_);
    return result_;
}

} // namespace

TEST(InspectorExactOutputForSyntheticExample)
{
    const auto bytes_ = WadBytes::inspectorExample();
    CHECK_EQ(bytes_.size(), static_cast<std::size_t>(128));
    const auto path_ = WadBytes::uniqueTempPath("wadinfo-ok");
    CHECK(WadBytes::writeFile(path_, bytes_));

    const RunResult result_ = runInspector("\"" + path_.string() + "\"");
    CHECK_EQ(result_.exitCode, 0);
    const std::string expected_ =
        "Obsidian WAD Inspector\n"
        "\n"
        "Type:       PWAD\n"
        "File size:  128 bytes\n"
        "Lumps:      3\n"
        "\n"
        "Index  Name       Offset     Size\n"
        "-----------------------------------\n"
        "0      SAMPLE     12         64\n"
        "1      MARKER     0          0\n"
        "2      CONFIG     76         4\n"
        "\n"
        "Validation: OK\n";
    if (result_.out != expected_) {
        std::printf("    inspector stdout mismatch\n--- actual ---\n%s--- end ---\n",
                    result_.out.c_str());
        CHECK(result_.out == expected_);
    }
    CHECK(result_.err.empty());
    std::filesystem::remove(path_);
}

TEST(InspectorMalformedMissingAndNoArgument)
{
    const RunResult missingArg_ = runInspector("");
    CHECK(missingArg_.exitCode != 0);
    CHECK(missingArg_.out.empty());
    CHECK(missingArg_.err.find("usage:") != std::string::npos);

    const RunResult missingFile_ = runInspector("\"no-such-obsidian-wadinfo.wad\"");
    CHECK(missingFile_.exitCode != 0);
    CHECK(missingFile_.err.find("offset") != std::string::npos);
    CHECK(missingFile_.err.find("file not found") != std::string::npos);

    auto bad_ = WadBytes::inspectorExample();
    bad_[0] = std::byte{'Z'};
    const auto path_ = WadBytes::uniqueTempPath("wadinfo-bad");
    CHECK(WadBytes::writeFile(path_, bad_));
    const RunResult malformed_ = runInspector("\"" + path_.string() + "\"");
    CHECK(malformed_.exitCode != 0);
    CHECK(malformed_.out.find("Validation: OK") == std::string::npos);
    CHECK(malformed_.err.find("offset 0") != std::string::npos);
    CHECK(malformed_.err.find("invalid signature") != std::string::npos);
    std::filesystem::remove(path_);
}

TEST(InspectorEscapesNonPrintableLumpNames)
{
    WadBytes::LumpSpec lump_;
    lump_.rawName = true;
    const char raw_[8] = {'A', '\x01', 'B', '\\', 'C', '\0', '\0', '\0'};
    for (int i_ = 0; i_ < 8; ++i_) {
        lump_.rawNameBytes[i_] = raw_[i_];
    }
    lump_.size = 1;
    lump_.payload = WadBytes::filled(1, 1);
    const auto bytes_ = WadBytes::build("PWAD", {lump_});
    const auto path_ = WadBytes::uniqueTempPath("wadinfo-esc");
    CHECK(WadBytes::writeFile(path_, bytes_));
    const RunResult result_ = runInspector("\"" + path_.string() + "\"");
    CHECK_EQ(result_.exitCode, 0);
    CHECK(result_.out.find("A\\x01B\\\\C") != std::string::npos);
    std::filesystem::remove(path_);
}

TEST(InspectorReportsRejectedLumpWithEscapedName)
{
    std::vector<std::byte> data_;
    WadBytes::appendU8(data_, 'P');
    WadBytes::appendU8(data_, 'W');
    WadBytes::appendU8(data_, 'A');
    WadBytes::appendU8(data_, 'D');
    WadBytes::appendI32LE(data_, 1);
    WadBytes::appendI32LE(data_, 12);
    WadBytes::appendI32LE(data_, 12);
    WadBytes::appendI32LE(data_, 400);
    const char raw_[8] = {'A', '\x01', 'B', '\0', '\0', '\0', '\0', '\0'};
    WadBytes::appendRawName(data_, raw_);
    const auto path_ = WadBytes::uniqueTempPath("wadinfo-lump");
    CHECK(WadBytes::writeFile(path_, data_));
    const RunResult result_ = runInspector("\"" + path_.string() + "\"");
    CHECK(result_.exitCode != 0);
    CHECK(result_.err.find("lump 0") != std::string::npos);
    CHECK(result_.err.find("\"A\\x01B\"") != std::string::npos);
    CHECK(result_.err.find('\x01') == std::string::npos);
    CHECK(result_.err.find("offset 12") != std::string::npos);
    CHECK(result_.err.find("size 400") != std::string::npos);
    CHECK(result_.err.find("archive size 28") != std::string::npos);
    CHECK(result_.err.find("lump out of bounds") != std::string::npos);
    std::filesystem::remove(path_);
}
