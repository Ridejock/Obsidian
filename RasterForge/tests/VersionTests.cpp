// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <RasterForge/Version.h>

#include <cstring>

TEST(VersionHeaderMatchesMacros)
{
    CHECK_EQ(RasterForge::kVersionMajor, RASTERFORGE_VERSION_MAJOR);
    CHECK_EQ(RasterForge::kVersionMinor, RASTERFORGE_VERSION_MINOR);
    CHECK_EQ(RasterForge::kVersionPatch, RASTERFORGE_VERSION_PATCH);
    CHECK(std::strcmp(RasterForge::kVersionString, RASTERFORGE_VERSION_STRING) == 0);
    CHECK(RasterForge::kVersionMajor >= 0);
    CHECK(RasterForge::kVersionMinor >= 0);
    CHECK(RasterForge::kVersionPatch >= 0);
    CHECK(RasterForge::kVersionString[0] != '\0');
}
